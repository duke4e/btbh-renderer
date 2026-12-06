# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### 0.34.0: the lean surface detail baked when the host says (RFC 0031, phase 1)

On `feature/0.34.0-detail-bake` (from `release/0.33.0` at `1a8a2098a` and RFC 0031's draft, `525f607fa`), asked for by
Be The Bullet Hell v2: its note on 0.25.0 asked for the bake's 0.25-0.34 s at every launch to come off the start. Built
with v2's answers of 2026-12-06: every default of the RFC's questions but question 3, where a release build catches
a refusal, bakes and retries the call once (Decisions, below). Phase 1 only (B, the host-timed bake); phase 2 (A, the
disk cache) waits for the phone's measurement (M1). Additive and opt-in: one device flag (in the device options'
first reserved word), two functions, two structs, two enums, one `HAS_` macro, and the Swift layer's mirror. No
shader changes: the 465 shader outputs are `1a8a2098a`'s build's to the byte. A device without the flag that never
makes the call (CHIMERA, Tyrian3D, Be The Bullet Hell v1, and v2 until it adopts) runs 0.33.0's code path.

#### Added

- **`btbh_gpu_device_bake_lean_detail(device, bake, status)`** with **`BTBHGPULeanDetailBake`** (the bake shader's
  path, `production_detail_bake.frag`; the post vertex shader's, `production_post.vert`; the format; `cache_path`,
  phase 2's, refused when not NULL or ""; reserved words, refused when not zero). It runs 0.25.0's bake now (the same
  function the first lean pipeline runs: 30 draws into 3 layers of 512 x 512 RGBA8 with 10 mips, 4,194,300 bytes,
  waited for) and makes the device hold the array until `btbh_gpu_device_shutdown`: no window's release releases it,
  so no lean frame or prewarm of the session bakes again (a released scene's or a new window's included). It needs
  no window. On a device that holds the array already: `BTBH_GPU_OK` and `HELD`, nothing done (0 ms), the device
  holding it from then on. `BTBH_GPU_INVALID_ARGUMENT`, nothing made, for a NULL or shut-down device, a NULL bake, a
  non-zero reserved word, a format other than SPIR-V or metallib or one the device's backend doesn't take (review 1),
  a `cache_path`, a path NULL, empty or longer than 1023 bytes, a bake shader whose file isn't
  `production_detail_bake.frag` in that format (review 1; any folder; the post vertex shader's name is the host's, as
  the frames take it), or a shader file missing or empty (named first, then its path); `BTBH_GPU_DEVICE_FAILURE` when
  SDL fails. A failure holds nothing new, an explicit device keeps refusing, and the call may be made again.
- **`btbh_gpu_device_lean_detail_status(device, status)`** with **`BTBHGPULeanDetailStatus`**: how the array was made
  (`BTBHGPULeanDetailSource`: `NONE`, `BAKED`, `HELD` as a call's outcome only, `LOADED` for phase 2), whether the
  device holds it and holds it until its shutdown, the explicit mode and `refused_calls`, the bytes, and the last
  bake's milliseconds with its parts (the shaders, pipeline, array and sampler made; the draws, waited for), whoever
  baked: the call or a lean pipeline. Phase 2's cache fields are 0, and so is `reserved0` (review 1: in place of the
  padding after `refused_calls`). The message is the device's last word: a bake, a call's outcome or error, a
  refusal.
- **`BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT`** (`BTBHGPUDeviceFlags`, in **`BTBHGPUDeviceOptions.flags`**): the bake
  only by the call. Until it succeeds, each lean call of the device's windows returns `BTBH_GPU_INVALID_ARGUMENT` as
  its first step: `btbh_gpu_window_scene_present_instances`, `_present_instances_with_visibility`, `_present_views`,
  `_render_to_target`, `_render_to_target_view`, `_prewarm`, `_prewarm_views`, `_prewarm_render_to_target` and
  `_prewarm_render_to_target_view`, lean by the post bit or by `BTBH_GPU_SCENE_LEAN=1`. The report says
  "BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: the lean surface detail isn't baked: the device is
  BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT; call btbh_gpu_device_bake_lean_detail before any lean call (refused: <the
  call>)"; the device logs it once (`SDL_Log`, logcat on Android) and counts every refusal. The refusal is the call's
  first statement, so it leaves nothing behind: no runtime, target, pipeline or shader made, no swapchain texture
  acquired, no command buffer, no frame begun, no HDR frame start, no prewarm count, no pipeline cache save, no frame
  counted (the smoke checks the window's, its targets' and the device's structs, the runtimes and the lazy log; the
  HDR frame start and the pipeline cache's save hold by construction). A refused present of views zeroes its view
  reports, as the views' checks do (review 1). **Refused, then the call, then the same call again is supported**
  (v2's release builds do it once, after a warning). Full calls are unaffected (their frames the implicit device's, 0
  px); a lean call with the radiance cascades on gets the lean tier's cascades error (RFC 0022), uncounted.
- **`BTBH_GPU_HAS_LEAN_DETAIL_BAKE`.**
- **The Swift layer:** `GPUDeviceProbe(..., leanDetailExplicit:)`, `.leanDetailStatus` and
  `.bakeLeanDetail(bakeFragmentShaderPath:postVertexShaderPath:)` (the device's format), the same on
  `GPUWindowProbe`; `GPUPlatform.leanDetailExplicit` (for the next `openWindow`'s device), `.leanDetailStatus` and
  `.bakeLeanDetail()` (from its shader folder); `GPULeanDetailSource` (`.notHeld`, `.baked`, `.held`, `.loaded`),
  `GPULeanDetailStatus` and `GPULeanDetailBakeError`.
- **`btbh_gpu_lean_detail_bake_smoke`** (Checks).

#### Changed

- **`BTBHGPUDeviceOptions.reserved[7]` is `flags` and `reserved[6]`:** the same 64 bytes, every field in its place. An
  unknown bit is refused (`BTBH_GPU_INVALID_ARGUMENT`, `BTBH_GPU_ERROR_STAGE_DEVICE_PROPERTIES`), as any non-zero
  reserved word was. Bindings that name the array rename it.
- **The bake is the device's** (`btbh_gpu_scene_lean_detail_bake`, the same body): the runtime path and the call both
  run it, and it records the status. The stdout line is said once a process, as before.

#### Identity

- **Shaders:** none changed. The 465 outputs (154 shaders' SPIR-V, MSL and reflection, and the assets) are the
  `1a8a2098a` build's (`btbh-wt-0330-release`) byte for byte, and this branch's own build's before and after.
- **A device without the flag and the call** (CHIMERA, Tyrian3D, v1): the lean look smoke built at `1a8a2098a` and at
  this branch, each from its own build, writes 124 of 124 pictures equal to the byte
  (`BTBH_LEAN_LOOK_SMOKE_DUMP`), and the two runs' logs differ only in times and paths. In the code, the refusal returns
  at its first test on such a device, and the first lean pipeline bakes, holds and releases as before.
- **An explicit device after the call:** its lean frames are the implicit device's to the byte (0 px), all five kinds;
  its array is the implicit bake's (0 of 4,194,300 bytes). After a refusal and the call, each retry is a device
  without the flag's to the byte, and its lazy creation log the same entry for entry.
- **`check.ps1` 91/91,** with the GPU smokes: every other smoke's pictures and checks as before.

#### Checks

On this PC (Windows 10, Vulkan, RTX 3070 Ti):
- **`check.ps1` 91/91** (0.33.0's 90 and the new smoke), **154 shaders** with SPIR-V and MSL, the public headers C11
  and C++17 with `/W4 /WX`.
- **`swift build`** complete, no warnings; **`swift test` with the GPU tests** (`BTBH_ENABLE_GPU_TESTS=1`, linked
  against this build's SDL and assimp with `-Xlinker /LIBPATH:`): 310 tests, 0 failures, 2 skipped (the interactive
  file dialog; no high-density display), the new `testLeanDetailBakeThroughSwift` among them with the shader folder
  (it bakes: 4,194,300 bytes, `.baked`, then `.held`; a missing shader and a device shut down throw the renderer's
  words).
- **`btbh_gpu_lean_detail_bake_smoke`** (160 x 90, 7 s in `check.ps1`, every check with its control):
  - **The flag:** unknown bits (`0x2`, `0x8000000000000000`) refuse the device's creation at the properties stage;
    the flag alone makes a device with `explicit_mode` 1.
  - **The nine refused in a row**, each with its own message, `refused_calls` 1 to 9, the window struct, its target's
    and copy's texture structs and the device struct unchanged but the count, no runtime, an empty lazy creation log,
    no prewarm count, the present of views' view report zeroed (the garbage it was filled with gone; a drawn one has
    its draws); one log line for the nine. Then the nine full calls draw (128 lazy entries, none of the bake's, still
    no array), each frame the implicit device's full frame to the byte (0 texels, the five kinds; a full frame is
    8,394 texels from a lean one); `BTBH_GPU_SCENE_LEAN=1` on a full present is refused; `BTBH_GPU_SCENE_LEAN=0` on a
    lean present draws full, bakes nothing; the cascades' frame gets their error, uncounted.
  - **The call:** `BAKED`, held by the device, 4,194,300 bytes, the stdout line (the process's first bake; it is said
    once a process, so no later check reads it) (68.9 ms: 64.4 made, 4.6 the draws; a debug device, not a
    measurement); again `HELD`, 0 ms, the same array and the bake's record, the device one user.
  - **Against an implicit device** (the reference: its first lean frame makes 4 of the bake's objects, all five frame
    kinds' lean pictures are equal, a lean picture is 8,394 of 14,400 texels from the full one and 10,110 from the
    scene without its patterns): the call's array 0 bytes apart (its three layers differ from one another); after
    the call, the five frames 0 texels apart, the four prewarms draw (8, 0, 0 and 0 made, after the frames), and the
    array and the bake's record are unchanged after all nine.
  - **The hold:** the window closed, the device keeps the array (one user); a new window's lean frame makes nothing of
    the bake's among 68 entries, 0 texels, the same array and the bake's record. The control without the call: its
    first window's close releases the array, the next window's lean frame bakes again (4 objects), and so does a
    prewarm then. (Lean, full, lean on a live window makes nothing of the bake's, 0 texels, but so it does without the
    call: the control's lean after full is 0 too. The hold is what the new window shows.)
  - **Refused, baked, retried** (v2's question 3), each of the nine on an explicit device of its own beside a twin
    without the flag that bakes by the call and makes the same calls but the refused one: the refusal as above, one
    log line; the call changes nothing of the window; the retry draws, 0 texels from the implicit device's frame and
    from the twin's, its lazy log the twin's (68 entries: kind, call, coverage, frame index, name); a prewarm makes the
    twin's count (54, 54, 46, 46) and the frame it warms is the implicit device's and the twin's (3 entries, the
    twin's, nothing of the bake's); `refused_calls` 1; no bake by the retry.
  - **The call's errors:** 15 refusals (above; review 1 added the other backend's format, and a file that is there
    with another shader's name as the bake shader), each `BTBH_GPU_INVALID_ARGUMENT` with its words, nothing held, the
    status's message the same, its reserved words 0; a missing file's path checked with `smoke_message_names` (whole,
    or as much as the 255 characters kept). And a control: `production_post.vert` copied under another name bakes, on
    an explicit device of its own, its array the implicit device's (0 bytes apart). Then the device still refuses
    (logged once); then the right paths (`cache_path` "") bake and a lean render draws. The status call refuses a NULL
    device or status; a device shut down refuses both calls and holds nothing.
  - **Without the flag:** the call first bakes and holds, and the first lean frame makes nothing of the bake's (0
    texels from the implicit device's); the call after a lean frame's bake is `HELD`, and the array outlives the window.
- **The lean look smoke** (no flag, no call) passes unchanged: the first lean pipeline bakes, the last runtime
  releases, the stdout line once.

#### Decisions (v2, 2026-12-06)

- **Every default but question 3:** the call once a process at the top of the present path, ahead of every path to a
  lean pipeline, on every platform and whatever the preset (4,194,300 bytes on a desktop that may never draw lean is
  fine); the draws waited for; the disk cache phase 2, gated by M1; nothing shipped.
- **Question 3:** a refusal is fatal in debug, dev and scripted runs, tours, captures and v2's gate; a release build
  logs one warning, calls `btbh_gpu_device_bake_lean_detail` and retries the call once. So a refusal leaves nothing
  behind (Added), and the smoke retries each refused path.
- **The title's 1.6 s fade from black holds the bake's frame.**

#### ADOPT (Be The Bullet Hell v2)

1. **The bindings** (`btbh-gpu-sys`, bindgen from the header): `BTBHGPUDeviceOptions` gets `flags` where
   `reserved[0]` was (`..Default::default()` keeps it 0), and the allowlists bring `BTBHGPUDeviceFlags`,
   `BTBHGPULeanDetailBake`, `BTBHGPULeanDetailSource`, `BTBHGPULeanDetailStatus`, the two functions and
   `BTBH_GPU_HAS_LEAN_DETAIL_BAKE`.
2. **The flag at `Gpu::open`** (`gpu.rs`, `btbh_gpu_device_create_ex`), on every platform: bindgen prefixes a named
   enum's constants with its type, so `flags: ffi::BTBHGPUDeviceFlags_BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT as u64`
   (the type `BTBHGPUDeviceFlags`) beside `pipeline_cache_path`.
3. **The call, once a process, at the top of the present path** (`present.rs`), before any prewarm or scene frame,
   with the bake's and the post vertex shader's paths from `Gpu`'s shader list (`production_detail_bake.frag`,
   `production_post.vert`) and `cache_path` NULL; anything that calls the renderer outside that path calls the same
   `Gpu` method first. Log the status's message through your logger.
4. **The title** (`screens.rs`): hold the fade at black for the frame that bakes (`m.intro` at 0).
5. **A refusal:** tell it by `refused_calls` rising in `btbh_gpu_device_lean_detail_status` across the failed call
   (read it before and after; `BTBH_GPU_INVALID_ARGUMENT` alone is any refusal), not by the message's words. Fatal in
   debug, dev and scripted runs, tours, captures and your gate (your `?` path); in a release build, one warning, the
   call, and the refused call once more. Read `refused_calls` at exit; it should be 0.
   - **Two sites swallow a prewarm's error and mark the work done** (v2 `0f4f86d0a`,
     `v2-game/src/game/present.rs`): the graphics measure's step (111-117: `prewarm_part`'s `Some(Err(e))` warns and
     calls `b.warm_report(1, 1)`, so a refusal would end the measure's warm instead of baking and retrying), and the
     split's prewarm (169-178: `Err(e)` warns, then `self.split_warmed = Some(split_key)`). With the call at the top
     of the present path neither is reached before the bake, but each needs the same refusal check (bake, then the
     part or the views again) if one ever is.
6. **Check:** a desktop start with `BTBH_PHONE_LOW=1` logs the bake once and `refused_calls` 0; each path first in a
   fresh process (a tour, a capture, the measure with its progress cleared, `BTBH_PREWARM=0`) with no refusal; one run
   with the call removed ends with the renderer's message (debug) or warns and draws (release); Low, Medium, Low in
   Options with `BTBH_GPU_LOG_LAZY_CREATION=1` and no bake pipeline after the start. On the phone, M3.

#### Review 1 (an independent review of `d1e0c81fd`)

No blockers; one important finding and eight nits, all taken:
- **The Mac's long build folder** (important): a missing file's path was found with `strstr` in a message cut at 255
  characters (Metal's text 185 characters, `check.sh`'s `${TMPDIR}/btbh-renderer-check` about 96). The smoke uses
  `smoke_message_names` (0.27.1's helper) now; it had no other full-path `strstr` on a capped message.
- **The format against the backend:** a metallib on Vulkan (SPIR-V on Metal) is refused before SDL sees it (it
  asserts on one in a debug device); the header's `DEVICE_FAILURE` claim is SDL's errors only.
- **Honest checks:** the live window's lean, full, lean is labelled as what it is (its control is 0 too); the hold is
  the new window's check. The second call's "no stdout line" is gone (the line is said once a process); the record
  and the array show it.
- **Full calls unaffected** is a check now: each full frame kind of the explicit device before its bake is the
  implicit device's, 0 px.
- **A refused present of views zeroes its view reports,** as the views' checks do.
- **`BTBHGPULeanDetailStatus.reserved0`** in place of 4 bytes of padding (the smoke asserts the offsets; the size is
  the same).
- **The bake shader's file name:** the call refuses a bake shader not named `production_detail_bake.frag` in the
  format given (the folder free).
- **ADOPT:** bindgen's spelling of the flag, a refusal told by `refused_calls`, and v2's two sites that swallow a
  prewarm's error.

The delta review (of `73cc98083`), two nits, both taken:
- **The view reports' words** match the code: zeroed as the views' checks zero them. The two refusals before those
  checks, a NULL report and a frame Canvas2D hasn't finalized, leave them as they were, on any device (the zeroing
  isn't moved: that would change those errors for implicit devices too).
- **The post vertex shader's name is free,** as the frames take it: review 1's name check on it is gone (the format
  and the backend are still checked for both shaders). Its smoke case is a control: a copy under another name bakes.

After both: the smoke has 15 error cases (13 before review 1) and the control (it fails on `73cc98083`'s library),
and the five full-frame checks; `check.ps1` 91 of 91; `swift test` 310 tests, 0 failures (the 2 skipped as before);
the shaders still 465 of 465 as 0.33.0's.

#### Known

- **It saves no time:** the bake moves to a moment the host picks and never recurs. Phase 2 (the disk cache) is
  what would save it, if M1 shows it worth it.
- **`BTBH_GPU_DEVICE_FAILURE` from the call isn't tested:** nothing makes SDL fail on demand (a shader of the other
  backend's format trips SDL's own `SDL_assert_release` in a debug device).
- **Run only on Windows (Vulkan, RTX 3070 Ti).**

#### For the Mac (only it can check)

- **`btbh_gpu_lean_detail_bake_smoke` on Metal** (`check.sh` runs it): the bake from metallibs, its 0-byte and
  0-texel identities against the implicit device, the refusals and the retries.
- **The Swift layer on macOS** (`swift build`, and the new test with the GPU tests).
- **The phone:** M3 (the call's status on warm and cold starts, tap-to-menu, `refused_calls` 0 after a tour and the
  measure), after v2 adopts.

### 0.34.0: one prewarm for the fog's frames with the shares and without (RFC 0030, phase 1b)

On `feature/0.34.0-prewarm-shares` (from `release/0.33.0` at `1a8a2098a`), asked for by Be The Bullet Hell v2 for its
day ground-fog stages, where a wake's `CLEARS_SHARE` clearing runs the froxel pass's shares variant on the frames it
fades and not on the others. Until now a host prewarmed the setting without the shares and a "shares twin" by hand
(0.33.0's ADOPT, step 5; v2's adoption at BTBH `0f4f86d0a` runs a second prewarm with the other setting). Additive and
opt-in: one volumes flag bit and one `HAS_` macro. No struct grows and no shader changes: the 465 shader outputs are
`1a8a2098a`'s build's to the byte. A setting without the bit prewarms what 0.33.0 prewarmed, and presents ignore the
bit, so every frame is 0.33.0's.

#### Added

- **`BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES`** (volumes flags bit 6, 64; taken at every quality; presents ignore it): a
  prewarm (`btbh_gpu_window_scene_prewarm`, `_prewarm_views`) with the volumes set also makes the froxel pass's variant
  the setting runs the other way round with the shares (a field's share of the lamps, or a clearing's share):
  - a setting that runs without them gets its shares variant too: `production_volume_froxel_shares.comp` beside the
    base pass, `production_volume_froxel_anchor_churn_shares.comp` beside the anchor or the churn variant, their
    `_global_cap` twins with the global medium's own cap;
  - a setting that runs them gets the pass it runs without them (the base, anchor or churn variant).

  The churn, the anchor and the cap are the setting's, so prewarm with those the frames will run set, as before; only
  the shares change from frame to frame. At most one compute pipeline more a prewarm (0 where it exists;
  `prewarm_created_count` counts it). At `QUALITY_ANALYTIC`, asked or on the `DEVICE` fallback, the shares never run
  and the bit makes nothing. The twin is the prewarm's last step, after the canvas's pipelines; its file is needed
  beside the post fragment shader, and a prewarm that can't load it fails with `BTBH_GPU_INVALID_ARGUMENT`, naming
  it, having made everything a prewarm without the bit makes: the canvas's pipelines too, and its report keeps
  `drawable_width`/`height`, `batch_count`, `prepared_geometry_count` and `upscale_mode`, which every other failure
  leaves at 0 (the header's prewarm says so).
- **`BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES`.**
- Internal: `btbh_gpu_scene_ensure_volume_froxel` (the froxel pass's pipeline with the shares or without, out of
  `btbh_gpu_scene_ensure_volumes`, which makes the frame's as before) and `btbh_gpu_scene_ensure_volume_twin`;
  `btbh_gpu_scene_prewarm_batches` says, after its settle wait, whether a twin is due and at which quality, and the two
  prewarms make it after the canvas's pipelines. The renders to a target don't ask (their volumes never run).

#### Changed

- `btbh_volume_check` takes volumes flags bit 6; bit 7 stays refused. The volumes test's and the shares smoke's
  refusals of bit 6 moved to bit 7 (alone and with the known bits).
- **A look-alike:** bit 6's value, 64, is also `BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE`'s, a volume's flag. On the
  setting's flags that value was refused through 0.33.0 and is the prewarm bit now, taken without a word. The header
  says so at both; the volumes test asserts they are equal.

#### Identity

- **Shaders:** no shader source or shader rule changed. This branch's build's 465 outputs (the 154 shaders' SPIR-V, MSL
  and reflection, and the three assets) are the 0.33.0 candidate's (`1a8a2098a`, its own build tree), byte for byte,
  and this build's before the change's.
- **Frames:** presents never read the bit, and a prewarm without it makes what 0.33.0's made (the frame's froxel
  variant alone, by the same choice). In the smoke, on seven settings each way round, every frame after a prewarm with
  the bit is the frame after a prewarm without it to the byte: 0 px, 0 HDR px, 0 grid texels and the froxel block
  equal, the frames of the two states differing by 274 to 7,503 texels (so the comparison sees the shares). With the
  bit and no prewarm, the 14 settings' first frames are the frames without it to the byte; at `ANALYTIC` asked and on
  the `DEVICE` fallback, 0 px and 0 HDR px.
- **On Metal unverified** (the smoke runs there only on the Mac).

#### Cost

At most one compute pipeline more a prewarm, 0 where it exists, for a host that sets the bit (58 objects against 57 in
the smoke): what the first frame with the shares would have made on screen. Nothing at a frame. Not timed (the lazy
creation log's `ms` gives it per device).

#### Checks

On this PC (Windows 10, Vulkan, RTX 3070 Ti):
- **`check.ps1` 90/90** (no new target: the new checks are in `btbh_gpu_volume_shares_smoke`), **154 shaders** with
  SPIR-V and MSL, the public headers C11 and C++17 with `/W4 /WX`; `swift build` complete. clang 19 (Swift 6.2.3's)
  with `-Wall -Wextra -Wpedantic -Werror`: the volumes test natively and with `__APPLE__`, the shares smoke natively
  (with `_CRT_SECURE_NO_WARNINGS`) and `btbh_gpu_scene.c` natively (with `-Wno-language-extension-token`) clean.
- **`btbh_gpu_volume_shares_smoke`, the shares twin** (`check_prewarm_shares`): seven settings (plain at `LOW` with a
  clearing's share; at `MEDIUM` the global cap with a field's share, churned with a clearing's share, anchored with a
  clearing's share, an anchored field's share at 3, the global cap churned and the global cap anchored with a
  clearing's share), each way round (the ordinary setting prewarmed, then frames with the shares; the shares' setting
  prewarmed, then frames without), a window with the bit against one without:
  - with the bit the other state's frames (one view, then two) make 0 things of the volumes'; without it 1, naming the
    twin's file (`_shares`, `_global_cap_shares`, `_anchor_churn_shares`, `_global_cap_anchor_churn_shares` with the
    churn and with the anchor; the other way round the base, global-cap, churn, anchor, `_global_cap_anchor_churn` and
    `_global_cap_anchor` files): the control;
  - the bit's prewarms make exactly one object more, 58 against 57, in all fourteen;
  - the prewarmed state's own frame makes 0 either way; the variants run are the expected ones (0/3, 0/3, 2/4, 1/4,
    1/4, 2/4, 1/4);
  - the identity above.
- **`_prewarm_views` alone** (`check_prewarm_shares_views_only`, two views and no prewarm of one; plain and the global
  cap anchored): the frames of two views without the shares and with them make 0 pipelines with the bit; without it
  1, naming the twin (57 objects against 56).
- **The bit set late** (`check_prewarm_shares_late`, plain, each way round): after the prewarms without the bit (57
  objects) the prewarms with it make 1, then 0; the other state's frames then make no pipeline and nothing of the
  volumes'.
- **Presents never make the twin** (`check_prewarm_shares_presents`): with the bit and no prewarm, each of the seven
  settings in each of its states (14) draws its first frames (one view, two) making what the same frames make without
  the bit, entry for entry by name (994 entries, at most 71 a window, every one compared, none dropped; slow calls
  aside), none naming the twin, 0 px and 0 HDR px.
- **Where the shares can't run** (`check_prewarm_shares_quiet`, plain's setting with `ANALYTIC_SLABS`): at `ANALYTIC`
  asked and on the `DEVICE` fallback (the setting asking for `LOW`, whose shares would run there) the prewarms make 41
  objects with the bit and without, the frames with a clearing's and a field's share make 0 either way, 0 px and 0 HDR
  px; the control, the same setting at `LOW`: 58 against 57, and the frames with the shares make 0 with the bit and 1
  without.
- **A missing file** (`check_missing`): in a shader directory without `production_volume_froxel_shares.comp` (or
  `_anchor_churn_shares.comp`, churned), the ordinary setting's prewarm with the bit fails naming it; without the bit
  it succeeds, and so it does with the bit at `ANALYTIC`, asked and on the `DEVICE` fallback. The twin last: in
  windows of their own both prewarms with the bit (one view, two) fail naming it having made 57 objects, as many as
  the prewarms without the bit, and the first frames without a share after them make no pipeline and nothing of the
  volumes', entry for entry what they make after the prewarms without the bit; a window not prewarmed makes 9
  pipelines and 29 things of the volumes' there (the control).
- **Refusals:** the shares smoke's 26 kept (volumes bit 7 on the setting's `NO_TEMPORAL`, and with bits 5 and 6, in
  place of bit 6); bit 6 taken at every quality, alone and with bit 5. The volumes test: bit 6 at every quality alone
  and with every other known bit (`0x7b`); bit 7 refused alone and with bits 4, 5 and 6.
- **Not run on this branch** (they run at release time): the release's 20-run identity check against 0.33.0's images,
  the Swift suite with the GPU tests (`swift build` only, here) and the bench.

#### ADOPT (Be The Bullet Hell v2)

1. Under `BTBH_GPU_SCENE_HAS_VOLUME_PREWARM_SHARES`, set `BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES` on every setting, beside
   `PREWARM_IN_VOLUMES` (`gpu.rs` `Gpu::set_volumes`). A renderer before 0.34.0 refuses the bit, and the whole
   setting with it: keep it under the macro.
2. **It replaces 0.33.0's ADOPT step 5:** the prewarm's second pass under `VolumeFeed::warms_both` (`present.rs`
   128-143 and `volumes.rs` `apply_other` at BTBH `0f4f86d0a`) goes. The one prewarm in the frame's state makes the
   other state's froxel variant too, whichever way round: the day frame without a wake makes the shares variant a
   thinning wake runs, and a frame with a wake thinning makes the pass without it. One behaviour changes: the second
   prewarm only warned when it failed (`present.rs` 138), but the main prewarm returns its error (`?`, 125), so with
   the bit a twin that fails fails that prewarm and `Game::frame` returns the error. The risk is low: v2 lists all four
   shares files (`gpu.rs` 1768-1771, `VOLUME_SHARES_SHADERS`), so a folder without them is refused at the start.
3. Set the churn and the anchor before the prewarm, as since 0.32.0: the twin takes the setting's churn, anchor and
   cap. The shares part of the prewarm key (`warm().1`) no longer changes what a prewarm makes.

#### Known

- **The twin is the setting's:** a frame that turns a churn or an anchor on that the prewarmed setting didn't have
  still makes its variants (prewarm with them set, as since 0.32.0). One such case is easy to miss: a `CLEARS_SHARE`
  clearing with `BTBH_GPU_SCENE_VOLUME_CHURN` (a churn set, a noise) that is in the setting only while it thins, or at
  density 0 otherwise (where it doesn't count). The setting without it runs no churn, so its twin is `_shares` while
  the thinning frame runs `_anchor_churn_shares`, and the other way round. v2 never sets `CHURN` on a volume (`gpu.rs`
  `Volume::raw`), so v2 is unaffected.
- **Run only on Windows (Vulkan, RTX 3070 Ti).**

#### For the Mac (only it can check)

- **`btbh_gpu_volume_shares_smoke` on Metal,** its new checks included (the twin's metallib is loaded by the prewarm).

### 0.33.0: fog asks, phase 1 (RFC 0030): textureless slabs at ANALYTIC, a lamp share per field, a clearing's strength

On `feature/0.33.0-fog-asks` (from `release/0.32.0` at `cd6c9da6` and RFC 0030's draft, `ccc350ac`), asked for by Be
The Bullet Hell v2 for its ground fog (its `docs/volumes.md`, "For the renderer", items 5, 3 and 2). Built with every
default of the RFC's "Questions for v2", and v2's answers of 2026-12-06: phase 2 (item 1, the cascades' light in the
fog) is parked until a host ships cascades; item 5 is the lowest of the three, kept as a fallback; a frame that uses
only a share or only a clearing's share doesn't run 0.32.0's anchor and churn code. Additive: one function and its
32-byte struct, a volumes flag bit, a volume flag bit, three `HAS_` macros and four shaders (150 to 154, with
metallibs). No struct grows. The 150 existing shaders' SPIR-V and reflection are the parent build's bytes, and a frame
that uses none of the new things runs the passes it ran, to the byte.

#### Added

- **`BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS`** (volumes flags bit 5, 32; opt-in, at every quality): at
  `QUALITY_ANALYTIC` (asked, or on the `DEVICE` fallback) a field with a density, no texture and no `ALONG_VIEW` (a
  slab: mist, a storm, a ground fog) is drawn as an `ALONG_VIEW` field read at its middle, `(bottom + top) / 2`: its
  noise and `world_rect` once a ray where the eye's ray meets that height, its profile integrated along the ray in
  closed form (exact for a slab everywhere). The packing does it, no shader: such a field's analytic block gets
  `ALONG_VIEW` and the middle, and with `ANCHOR_SLAB` and the window's volume anchor set an internal `ANCHOR_LIFT`, so
  the churn variant searches where the ray meets the anchor's surface lifted by the middle and tilts the slab there.
  The block is the same field's with `ALONG_VIEW` (and `ANCHOR_LIFT`) and `anchor_height` its middle, so the frame is
  that twin's. The `IN_VOLUMES` variants take it level (they read the same block, on the middle plane). A field with a
  texture and without `ALONG_VIEW` stays out. With the bit a frame of only such a slab at `ANALYTIC` draws instead of
  being empty (`btbh_volume_media_show`), and an anchored or churning slab runs the analytic churn variant
  (`btbh_volume_churn_runs`). From `LOW` up the bit changes nothing.
- **`btbh_gpu_window_scene_set_volume_lights(window, const BTBHGPUSceneVolumeLights *lights, report)`** and
  **`BTBHGPUSceneVolumeLights`** (32 bytes: `field_local_light_scale[2]` 0, `reserved[6]` 8): each field's share of
  the lamps and point lights, times `local_light_scale` (0: 1, as without the call). Copied; it stays across
  `set_volumes` calls, for every present and prewarm; `NULL` clears it. The global medium (the haze) and the local
  volumes keep `local_light_scale` alone; a field that takes no local light (`UNLIT`, `NO_LOCAL_LIGHTS`) takes none
  whatever its share. The point lights are still eased under `point_light_ceiling`; the sun, the sky, the emission and
  the mixture's phase don't change. `ANALYTIC` draws no lamps, so the shares change nothing there. Refused, keeping
  the shares it had: a `NULL` window, a share that isn't finite, is below 0 or is above 65504 (a half float's
  largest: a larger one could overflow the scattering), a reserved word not 0.
- **`BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE`** (volume flags bit 6, 64; with `CLEARS` only): `density`, 0..1, is the share
  the clearing thins: inside its shape the global medium and the fields thin by `1 - density * saturate(w)`. 1 is
  `CLEARS` alone, to the byte; 0 thins nothing (the volume is skipped and counted in `volumes_culled`; its half-axes
  are still checked), so a clearing fades in place. It combines with `CHURN`, every shape and other clearings (their
  factors multiply). Refused: the bit without `CLEARS`, and a density above 1 with it. Without the bit a clearing's
  density is ignored, as before.
- **`BTBH_GPU_SCENE_HAS_VOLUME_ANALYTIC_SLABS`**, **`_HAS_VOLUME_LIGHTS`** and **`_HAS_VOLUME_CLEARS_SHARE`.**
- **Four shaders**, the froxel pass with `BTBH_VOLUME_SHARES 1`:
  `production_volume_froxel_shares.comp` and `production_volume_froxel_global_cap_shares.comp` (the base pass's
  slots and block, no anchor or churn code) and `production_volume_froxel_anchor_churn_shares.comp` and
  `production_volume_froxel_global_cap_anchor_churn_shares.comp` (the churn variants', heightfield 6, records 7). The
  shares ride in the field block's free `misc.w` and the clearing record's `center_density.w`; no new slot or block.
  The new code sits under `#if BTBH_VOLUME_SHARES` in `production_volume_froxel.comp.hlsl`: the clearing's line, and
  after a field's `volume_medium_add` what it takes beyond a share of 1,
  `scatter_local += sigma * albedo * (misc.w - 1)`.
- **When they run:** from `LOW` up, when the light call gives a share other than 1 (and 0) to a field with a density
  that is lit and takes local lights, or the setting has a `CLEARS_SHARE` clearing with a density above 0 and below 1
  (counted, even if culled: outside every view's grid, as 0.32.0's churning volume). The shares-only pair on a frame
  without a churn or an anchored field, the churn shares pair on one with (the churn's packing: the anchor's block or
  the 1 x 1 fallback field, the turn `(1, 0)` without a churn). Otherwise a frame runs what 0.32.0 runs. A share of 1
  and a clearing at 1 run nothing new, so a host prewarms with the shares it will use set (a share on a lit field, or
  a clearing below 1).
- **The CPU reference** (`btbh_gpu_volumes.h`): `btbh_volume_field_analytic`, `btbh_volume_pack_analytic_slab`,
  `btbh_volume_lights_check`, `btbh_volume_field_share`, `btbh_volume_clear_share`, `btbh_volume_shares_runs`,
  `btbh_volume_medium_add_share`, `btbh_volume_froxel_churned` and `btbh_volume_froxel_global_cap_churned` (a froxel
  as a variant takes it, with a `BTBHVolumeChurnRead` and the shares) and `btbh_volume_medium_at_shared` (the medium
  with the shares; `btbh_volume_medium_at_churned` calls it without them). `BTBHVolumeChurnRead` doesn't change (a new
  member would leave the existing tests' positional initializers short under clang's `-Wextra -Werror`).
  `btbh_volume_froxel`, `btbh_volume_froxel_global_cap` and `btbh_volume_medium_at_churned` keep their signatures and
  read as before.
- **`btbh_gpu_volume_shares_smoke`** (ctest, so in `check.ps1` and `check.sh`; below) and the volumes test's
  `check_fog_asks`.
- Internal, for the smokes: `btbh_gpu_window_scene_volume_variant` returns 3 for the shares variant and 4 for the
  churn shares variant.

#### Changed

- `btbh_volume_check` takes volumes flags bit 5 and volume flags bit 6; volumes bits 6 and 7 and volume bit 7 stay
  refused. `btbh_volume_counts` skips a `CLEARS_SHARE` clearing of density 0, and `btbh_volume_check_one` checks a
  `CLEARS` volume's half-axes whatever its density (that clearing's too). The volumes test's and the churn smoke's
  refusal of volume bit 6 now names "CLEARS_SHARE without CLEARS" (it was an unknown bit); the volumes test's refusal
  of volumes bit 5 moved to bits 6 and 7.

#### Identity

- **Shaders: 150 before, 154 after.** A build of the parent's shader sources (`ccc350ac`, whose shaders are
  `cd6c9da6`'s) in the same build tree before any shader changed, against this branch's: of the 453 existing outputs
  (the 150 shaders' SPIR-V, MSL and reflection, and the three assets) 450 are byte for byte the same, every SPIR-V and
  reflection file among them. The other three are FSR 3 MSL files (`production_fsr3_luma_pyramid`,
  `_prepare_inputs` and `_shading_change_pyramid`, which make no metallib) that differ only in the index SPIRV-Cross
  gives an image atomic's buffer (`[[buffer(475)]]` against `[[buffer(358)]]`): its MSL from one and the same SPIR-V
  is nondeterministic, four runs of the build's `shadercross` on the identical file giving 445, 357, 624 and 452. No
  file they come from changed. Twelve files are new.
- **A frame that uses none of the new things** packs the blocks and records it packed and runs the passes it ran: the
  slab packing only at `ANALYTIC` with the bit, the shares only on a frame that runs the variants (a field's `misc[3]`
  stays 0, a clearing's density the host's).
- **In the smoke, 0 px and 0 HDR px** against the frames without each feature: the slab without the bit (the frame
  without volumes, reported `EMPTY`; on the `DEVICE` fallback `DEVICE` with no view), the lit slabs without the bit
  (the haze's frame), no light call, the call cleared, shares of 0, of 1, of 1 and 0, a share on a `NO_LOCAL_LIGHTS`
  field (each on the passes without the variants), a clearing at 0 with the bit (the frame without it), at 1 (`CLEARS`
  alone), a clearing's density of 0.5 without the bit. **Inside the variants, to the byte, with Vulkan on this PC:**
  shares of 1 with the shares variant running (a half clearing past `far_distance`, counted but culled) draw the frame
  without the call at `LOW` and `MEDIUM` (0 px, 0 HDR px, 0 grid texels), and the same on the churn shares variant
  against the churn variant and on the global-cap shares variant against the global-cap pass; with field 0 at 3,
  every froxel outside field 0 (68,096 at `LOW`, 229,728 at `MEDIUM`) and every froxel in it out of every light's reach
  (4,645 and 15,605) is the frame without the call's to the byte. **The slabs' twins:** with the bit the frame is the
  twin's (`ALONG_VIEW`, `anchor_height` the middle; with `ANCHOR_LIFT` for the anchored slab) to the byte, the output
  and the HDR picture, and their analytic blocks are equal.
- **Review 1's identities, each 0 px and 0 HDR px:** the slabs' bit from `LOW` up (`LOW` and `MEDIUM`, without the
  shares and with them: also 0 grid texels, the fields' blocks equal, the same variant, 0 and 3); the bit on a setting
  of `ALONG_VIEW` fields only at `ANALYTIC`, asked and on the `DEVICE` fallback (the analytic block equal, variant 0);
  `CLEARS` clearings alone inside the grid with the shares variant running, against the base pass (0 texels); shares of
  1 with an anchored field (the churn shares variant) against the anchor variant's frame (0 texels).
- **On Metal the variants' identity is unverified,** as 0.32.0's churn variants' is (the metallibs are compiled
  without `-fno-fast-math`).
- **Not run on this branch** (they run at release time): the release's 20-run identity check against 0.32.0's images,
  `btbh_gpu_volumes_smoke` with `BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS` set to 0.32.0's shaders, and the Swift suite
  with the GPU tests (`swift build` only, here).

#### Cost

Not measured on this branch (the bench runs under the perf lock at release time; the bench's `SHARES` and
`ANALYTIC_SLAB` cases of the RFC aren't built). What runs: the shares-only variants are the base pass plus a multiply a
clearing and a multiply-add a lit field (SPIR-V 61,028 and 62,668 bytes against the base pass's 60,636 and 62,276);
the churn shares variants 73,536 and 75,176 (the churn variants' 73,144 and 74,784). A frame with only a share or a
clearing's share runs no anchor or churn code (v2's Adreno concern; its gate B measures registers and cost). At
`ANALYTIC` a slab is one field more a pixel (no texel, one noise value), and an anchored slab also the anchor's search
(0.29.0 measured +0.104 ms at 1440p `ANALYTIC`). CPU: the setter copies 32 bytes; a frame packs two floats and a
clearing's share.

#### Checks

On this PC (Windows 10, Vulkan, RTX 3070 Ti); the release's 20-run identity check, the volumes smoke with 0.32.0's
reference shaders, the Swift suite with the GPU tests and the bench run at release time, not here:
- **`check.ps1` 90/90** (0.32.0's 89 and the new `btbh_gpu_volume_shares_smoke`), **154 shaders** with SPIR-V and MSL,
  the public headers C11 and C++17 with `/W4 /WX`; `swift build` complete. clang 19 (Swift 6.2.3's) with
  `-Wall -Wextra -Wpedantic -Werror`: the volumes test natively and with `__APPLE__`, the shares and churn smokes
  natively (with `_CRT_SECURE_NO_WARNINGS`) and `btbh_gpu_scene.c` natively (with `-Wno-language-extension-token` for
  its existing `__forceinline`) clean; the SDL-including files can't be compiled with `__APPLE__` on Windows.
- **`btbh_gpu_volume_shares_smoke`** (640 x 360, `NO_TEMPORAL`):
  - **Slabs at `ANALYTIC`, asked and on the `DEVICE` fallback:** the unlit slab with the bit, 178,386 pixels (535,158
    values) against the smoke's own closed form of the level slab: 0 outliers outside 1 % + 2e-3 (worst 0.09 of the
    tolerance), opacity up to 0.970; the control, the closed form against the frame without the bit, misses 133,443 of
    133,443. The lit, noisy, top-heavy slab with a soft top and a `BY_HEIGHT` rect slab beside a haze: 535,158 values
    against `btbh_volume_analytic` on the frame's block, 0 outliers (worst 0.10). An `IN_VOLUMES` quad inside the slab
    differs from the quad over the volumes on 4,628 px with the bit, 0 without. The fallback's frame is the asked
    `ANALYTIC` frame's (0 px, 0 HDR px). (Review 1) The noisy slab churning without an anchor (the churn naming it,
    phase 0.3): the churn variant with the bit, 535,158 values against `btbh_volume_analytic_churned` with the churn,
    0 outliers (worst 0.10), the unchurned reference missing 110,664 of 133,443; without the bit variant 0, the haze's
    frame (0 px).
  - **An anchored slab at `ANALYTIC`** (the churn smoke's ridge as the anchor): the churn variant runs; 189,014 pixels
    against `btbh_volume_analytic_churned`, 87 of 567,042 values outside the tolerance (a thousandth allowed); against
    the smoke's own search of the ground (a march in hundredths along the ray to where it meets the lift plus the
    middle, bisected) and the plane tilted there, 3,515 (0.62 %, a hundredth allowed: the GPU's 16-step search and the
    march part on rays that graze a crest). The controls, read where the ray meets the level middle: the reference and
    the smoke's own both miss 56,982 of 141,633.
  - **The lamps' share** (lamps and a point light; field 0 at 3 beside field 1, a lit haze and a lit local volume):
    every froxel against `btbh_volume_froxel_churned` with the shares, 0 outliers of 73,728 (`LOW`) and 248,832
    (`MEDIUM`), worst 0.09; without the shares the reference misses 722 and 2,494. In field 0 and in a light's reach
    946 of 987 and 3,251 of 3,403 froxels change; nothing else does (above). Share 3 under `local_light_scale` 1
    against share 1 under 3, field 0 alone taking local lights: 13,312 and 45,120 lit froxels, the largest difference 0
    (bound two half-float steps). At `MEDIUM` with field 1 churning (the churn shares variant) and with the global
    medium's own cap (its shares variant): 248,832 froxels each against the reference, 0 outliers; without the shares
    2,494 and 2,494 miss. A frame without the shares packs 0 in both fields' `misc[3]`.
  - **An anchored field's share** (review 1; `MEDIUM`, the ridge as the anchor, no churn): field 0 `ALONG_VIEW` and
    `ANCHOR_LIFT` in a rect over the far ridge, at 3. The anchor variant without the shares, the churn shares variant
    with them; 248,832 froxels against `btbh_volume_froxel_churned` with the anchor read and the shares, 0 outliers
    (worst 0.08); without the anchor the reference misses 493, without the shares 372; 4,797 px change.
  - **A clearing's share** (`LOW`): at 0.25, 0.5 and 0.75 every froxel against the reference, 0 outliers of 73,728
    (worst 0.07), the whole clearing missing 252, 246 and 236; both records packed as their shares (the clearing's
    density, 1 for the `CLEARS` box beside it). The core's extinction (the field's 0.6) at 0, 0.25, 0.5, 0.75 and 1:
    0.5996, 0.4500, 0.2998, 0.1499, 0.0000, falling as the share rises, each within a half's rounding of
    `0.6 (1 - s)`. At `MEDIUM` with both clearings churning (the churn shares variant): 248,832 froxels, 0 outliers;
    the whole clearing misses 850. (Review 1) `CLEARS` clearings alone inside the grid with the shares variant
    running: the base pass's frame (above).
  - **The refusals:** 26 (a `NULL` window, each share NaN, infinite, negative or above 65504, each reserved word;
    volume bit 6 without `CLEARS`, a share above 1, a `CLEARS_SHARE` clearing at 0 whose half-axes don't span space,
    volume bit 7, volumes bits 6 and 7), the shares and the setting kept (0 px); shares of 65504, `ANALYTIC_SLABS` at
    every quality, `CLEARS_SHARE` with `CHURN`, at 0 and at 1, taken. **Prewarm:** with the shares and a half clearing
    set, 0 made after it at `LOW`, `MEDIUM` (one view and two), `MEDIUM` with the global cap, `MEDIUM` churned,
    `MEDIUM` with an anchored field at 3 (review 1) and `ANALYTIC` with an anchored slab; without it the lazy log names
    the variant. A shader directory without `production_volume_froxel_shares.comp` or
    `production_volume_froxel_anchor_churn_shares.comp` fails the frame with a half clearing naming it; the frame with
    the clearing at 1 draws.
- **The volumes test** (`check_fog_asks`): a slab packs as `ALONG_VIEW` at its middle with the bit at `ANALYTIC`
  (`ANCHOR_LIFT` with `ANCHOR_SLAB` and an anchor), the twin's block to the byte; a textured field, an `ALONG_VIEW`
  field and every field without the bit keep theirs; the empty-frame rule and `btbh_volume_churn_runs` with and
  without it (a churning slab without an anchor: at `ANALYTIC` with the bit only, from `LOW` up either way); the slab
  everywhere (`BY_HEIGHT`, top-heavy, a soft top) within 9.6e-8 of a march of the profile over 63 rays; the lights'
  refusals (above 65504 too; 65504 taken); a field packs 0 in `misc[3]`; share 3 under scale 1 as share 1 under 3
  within 1e-6; `NO_LOCAL_LIGHTS` ignores the share; a clearing thins by `1 - s w` (s 0, 0.25, 0.5, 1), 1 as `CLEARS`
  to the bit, and its density unread without the shares; a `CLEARS_SHARE` clearing at 0 whose half-axes don't span
  space is refused.

#### Review 1 (an independent review of `8adf7562`)

No blocker; three gaps in the tests and eight smaller items, all fixed:
- **The slabs' bit from `LOW` up was said to change nothing, unchecked** (the header; the RFC's planned controls,
  never built). The smoke draws the lamp setting at `LOW` and `MEDIUM` with the bit and without it, without the shares
  and with them: 0 px, 0 HDR px, 0 grid texels, the fields' blocks equal, variants 0 and 3. And a setting of
  `ALONG_VIEW` fields only at `ANALYTIC`, asked and on the fallback: 0 px, 0 HDR px, the analytic block equal.
- **An anchored field with a share was untested:** the churn shares variant without a churn (`scene.c`'s ensure, pack
  and encode) ran only at `ANALYTIC`. A `MEDIUM` case (Checks, above): 0 outliers of 248,832 against the reference
  with the anchor read, the controls without the anchor (493) and without the shares (372) missing; shares of 1 there
  the anchor variant's frame to the byte. The prewarm check has the same case: 29 things made without the prewarm,
  0 after it.
- **A churning slab at `ANALYTIC` without an anchor was claimed, unchecked.** The volumes test:
  `btbh_volume_churn_runs` with the churn naming the slab is true at `ANALYTIC` with the bit and false without it. The
  smoke: the churn variant with the bit, 0 outliers against `btbh_volume_analytic_churned` (the unchurned reference
  misses 110,664 of 133,443); without the bit variant 0, the haze's frame.
- **A huge finite share** (`FLT_MAX`) overflowed `sigma * albedo * (share - 1)` to infinity, and infinity times a
  froxel no lamp reaches is NaN (the half texel saturates to 65504; a GPU's `min` of NaN is undefined). The setter
  refuses a share above 65504, a half float's largest, keeping the shares it had (the header; 4 more refusals in the
  smoke, 65504 taken).
- **"Drawn" was "counted":** a `CLEARS_SHARE` clearing culled from every grid still runs the shares variant
  (`btbh_volume_counts`, as 0.32.0's churning volume). The header (the flag, the setter) and "When they run" now say
  "counted, even if culled".
- **A `CLEARS_SHARE` clearing at 0 whose half-axes don't span space was taken** (it isn't counted, and the check ran on
  counted volumes only), though the header refuses any `CLEARS` volume's. `btbh_volume_check_one` now checks a
  `CLEARS` volume's half-axes whatever its density; a refusal each in the volumes test and the smoke (26 in all).
- **ADOPT:** step 4 clamps k to 0..1 on the host (a density above 1 or NaN refuses the whole `set_volumes` call);
  step 5 prewarms the setting without the shares as well as the one with them.
- **The identity wording:** the header said a share of 1 "multiplies by 1"; as built the variant adds
  `s * (share - 1)`, 0 for a share of 1, after the pass's own sum (and a clearing without `CLEARS_SHARE` thins by
  `1 * saturate(w)`).
- **Two small tests:** `CLEARS` clearings alone inside the grid with the shares variant running, the base pass's frame
  (0 px, 0 HDR px, 0 texels); a frame without the shares packs 0 in `misc[3]` (the smoke; `btbh_volume_pack_field` in
  the volumes test).
- **The RFC's phase 2 counts:** on phase 1 as built, probably four `_cascades` variants, 156 to 158 shaders, and
  0.33.0's 465 outputs (not 459) to keep; the README's row too. Phase 2 stays parked.
- **Two lines** past 120 columns, wrapped (the header's `CLEARS_SHARE` comment, the smoke's second line).
- **After the fixes:** `check.ps1` 90/90, 154 shaders; no shader source changed, and the 465 outputs are the first
  build's (the 453 existing ones against the parent's as in Identity, above); `swift build` complete.

#### ADOPT (Be The Bullet Hell v2)

1. Guard each with its own switch and macro: `BTBH_GPU_SCENE_HAS_VOLUME_ANALYTIC_SLABS`,
   `BTBH_GPU_SCENE_HAS_VOLUME_LIGHTS`, `BTBH_GPU_SCENE_HAS_VOLUME_CLEARS_SHARE`. With them off your frames are 0.32.0's.
2. **The fallback's slabs:** `BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS` on every setting (`gpu.rs` `Volumes::raw`'s flags,
   beside `PREWARM_IN_VOLUMES`). It costs nothing at `LOW` and up, and only a device without 3D RGBA16F storage (or
   a setting that asks for `ANALYTIC`) runs `ANALYTIC`: your phone Low and the Deck run the `LOW` grid.
3. **The lamps:** `local_light_scale` becomes the haze's and the locals' (1, or your choice), and
   `btbh_gpu_window_scene_set_volume_lights` gives field 1 the ground fog's x2, x3 or x1 (`a.lamps`) or the night
   mist's `NIGHT_LAMPS`, set when the stage or the hour changes (`v2-game/src/volumes.rs` `atmosphere`); `NULL` clears
   it on other stages. Shares of 0 or 1 run nothing new.
4. **The wake:** `FogFeed::clear` (`ground_fog.rs` 235-300) at its full size (`across`, not `across * k`) with
   `CLEARS | CLEARS_SHARE` and `density = k`. At 0 the volume is skipped; at 1 it is today's clearing. **Clamp k to
   0..1 on your side:** a density above 1 (or NaN) refuses the whole `set_volumes` call, which keeps the previous
   setting. The blasts' rings can open and fill the same way.
5. **Prewarm both settings:** the one without the shares (a day frame at a share of 1, or a wake at k = 1, runs
   0.32.0's passes) and the shares setting, with a share other than 1 on a lit field, or a clearing above 0 and below
   1, set (and the churn, if you run it). The second makes the shares variant the frames will run (the shares-only
   one, or the churn shares one with a churn or an anchored field).

#### Known

- **`ANALYTIC` takes no lamps, no point lights and no clearings,** with the shares or without (the RFC's "Not in this
  RFC").
- **A textured field that isn't `ALONG_VIEW`** still isn't drawn at `ANALYTIC` with the bit.
- **The slab's noise at `ANALYTIC`** is read once a ray, at the middle plane, as every `ALONG_VIEW` field's there.
- **The `IN_VOLUMES` variants at `ANALYTIC`** read the slab level on its middle plane (no slot for the anchor).
- **Run only on Windows (Vulkan, RTX 3070 Ti).**

#### For the Mac (only it can check)

- **The four metallibs** (`tools/check.sh` asks for them on Darwin): the shares-only pair's MSL has the base pass's
  bindings (samplers 0 to 5, textures 0 to 8, buffers 0 and 1), the churn shares pair's the churn variants' (samplers
  0 to 6, textures 0 to 9). Generated and read here, never compiled to a metallib.
- **`btbh_gpu_volume_shares_smoke` on Metal,** whose identity checks inside the variants expect 0 px: Metal's compiler
  may contract the variants' arithmetic otherwise than the base pass's.
- **The volumes test, `btbh_gpu_volumes_smoke` and `btbh_gpu_volume_churn_smoke` on Metal,** and clang's `-Wextra` on
  the smokes there (checked here only natively).

### 0.33.0: the library links without assimp

On `fix/0.33.0-no-assimp-link` (from `release/0.32.0`, `cd6c9da6`), found by a reviewer who built the core without
assimp. `btbh_gpu_model_set_debug_name` (`btbh_gpu_model.c`, a model's name for the cost log since 2026-10-16) was
defined inside the `#if defined(BTBH_GPU_HAS_ASSIMP)` block beside the Assimp loader, but the glTF loader outside the
block calls it too. A build without `BTBH_GPU_HAS_ASSIMP` (SwiftPM's on a platform other than macOS, Windows and Linux,
or one made by hand; the CMake build always defines it) compiled, and every program that linked the model loader failed
on that one unresolved symbol: 64 of the 75 programs of a check build with the define taken away (`/U`). Every release
since 0.1.0 has it.

- **The fix:** the function stays where it was, between the Assimp helpers and the Assimp loader; the `#if` closes
  before it and opens again after it. Nothing else was missing: with the fix the same build links all 75 programs, and
  the library compiles clean without assimp (`/W4 /WX`; clang's `-Wall -Wextra -Wpedantic -Werror` on the model file).
- **The assimp build is unchanged:** `btbh_gpu_model.c` compiles to 0.32.0's object, byte for byte but the compile
  time in its header; no other object changed. Shaders: unchanged.
- **A guard:** `btbh_gpu_no_assimp_link` (with `BTBH_BUILD_GPU_NATIVE_TESTS`, so `check.ps1` and `check.sh` build it):
  the library's sources compiled once more without `BTBH_GPU_HAS_ASSIMP` and linked whole into a program that runs
  nothing, so a symbol only the assimp build defines fails the build. With 0.32.0's `btbh_gpu_model.c` it fails on the
  same symbol. It costs one more compile of the library. Alone: `cmake --build <dir> --target btbh_gpu_no_assimp_link`.
- **Checks** (Windows): `check.ps1` 89/89 with the guard built; `swift build`; the no-assimp build of every target
  (the library, the 75 programs and the guard).

### 0.32.0: distortion sources on the height lift

On `feature/0.32.0-distortion-lift` (from `release/0.30.0`, `d6e88048`), asked for by Be The Bullet Hell v2 on
2026-12-05 from its terrain audit (the owner: "everything gets tried on uneven terrain"): a `FLAT` distortion source can
lie on the ground's heightfield instead of a level plane. v2's stomp ring sits level at its middle's ground + 0.15, so
on a 0.3 slope its band is more than a cell off the street at the far side and parts from the dust and the shock ring
it belongs to. New: one function, one source flag bit and one `HAS_` macro; no struct changed. Shaders: 131 (one new,
`production_distortion_lift.vert`). A frame without the flag draws byte for byte as before, and the 393 existing shader
files compile to the parent's bytes. Design and decisions: RFC 0018, "Phase 2: sources on the height lift".

#### Added

- **`btbh_gpu_window_scene_set_distortion_lift(window, const BTBHGPUSceneHeightLift *lift, report)`**: the window's
  distortion lift, RFC 0012's lift as a lifted batch takes it (give the street tiles' own). Copied; the heightfield
  borrowed (destroying it clears the lift); NULL or a NULL heightfield clears it; kept until the next call, for every
  present and prewarm. Refused, keeping the lift it had, as `btbh_gpu_window_scene_set_volume_anchor` refuses: a NULL
  window, a texture that isn't a heightfield or is another window's, and what the lift's own checks refuse
  (`KEEP_NORMALS` is taken and changes nothing). The distortion's own setting: the volume anchor is apart.
- **`BTBH_GPU_SCENE_DISTORTION_LIFT`** (`BTBHGPUSceneDistortionSource.flags` bit 1, 2; with `FLAT` only): each point of
  the shape is drawn at the lift's surface under it plus the shape's own height, so `position[1]` (and a strip's
  `end[1]`) is the height over the surface. Without a lift set the source draws as without the flag, to the byte.
- **`BTBH_GPU_SCENE_HAS_DISTORTION_LIFT`.**
- **How a lifted source is drawn,** each frame:
  - **The survey** (CPU): the heightfield's samples a bilinear read takes under the shape's x-z footprint, one to spare
    each way, up to 4,096 (past that, as uneven ground between the heightfield's lowest and highest).
  - **Level ground** (those samples' halves all equal): as without the flag, raised by the lift there. A flat lift at 0
    draws the unflagged frame to the byte; level ground costs nothing more.
  - **Uneven ground:** `production_distortion_lift.vert` with the unchanged `production_distortion.frag`: a grid of
    16 x 16 cells over the source's quad (1,536 vertices instead of 6), each vertex raised by the lift at its own x and
    z (one bilinear read). The profile stays in the shape's plane coordinates, and a PUSH source's outward direction
    comes from their screen derivatives, which follow the surface. A strip follows it the same way, its own rise kept.
    The lift rides in the source block's reserved words; the heightfield is the vertex stage's one sampler.
  - **Its bounds** (the views' frustums and halves) are raised and widened by the lowest and highest lift under it.
  - **Its fold clamp** (as revised after review 1, below) is one strength for the source in a view, the least of the
    plane's (as without the flag, at the lifted height) and, wherever the slope makes the surface thinner on screen,
    every heightfield cell and every grid triangle under the shape's band: no fold on the lift's surface at the
    heightfield's resolution nor on the grid's triangles, within the clamp's margin; on level ground the plane's, to the
    bit for rings and discs and within rounding for a rising strip. Not covered: a seam where the push's direction
    turns between grid triangles on a crease, ground folded over on screen, and the cells of a shape wider than 64
    samples each way (Known).
  - FSR 3's reactive mask, the split line's fade, the sum's clamp, the report and the debug view are unchanged: lifted
    sources draw into the same field.
  - A frame that draws a source on uneven ground needs `production_distortion_lift.vert` beside the post vertex shader;
    a prewarm with `BTBH_GPU_SCENE_POST_DISTORTION` while a lift is set makes its pipeline. Either fails naming the file
    when it is missing; frames whose lifted sources all lie on level ground don't need it.
- **The CPU reference** (`btbh_gpu_distortion.h`): `btbh_distortion_lift_of`, `_lift_at`, `_footprint`,
  `_lift_survey`, `_lift_place`, `_lift_scales`, `_lift_clamp_points`, `btbh_distortion_pack_lifted` with the clamp's
  `_projection`, `_lift_in_band`, `_lift_local_xz`, `_clamp_take`, `_lift_cells` and `_lift_triangles` (review 1), and
  for the tests `btbh_distortion_lift_local_at` and `_lift_field_at` (each texel's ray met with the lift's own bilinear
  surface).
- **`btbh_gpu_distortion_lift_smoke`** (and its `_runs_verify` run), in `check.ps1` and `check.sh` with the GPU smokes.

#### Changed

- **`btbh_gpu_window_scene_set_distortion`** takes flag bit 1 (refused as unknown before) and refuses `LIFT` without
  `FLAT`. `btbh_gpu_distortion_test`'s unknown-flag case moves from bit 1 to bit 2.
- **`btbh_gpu_texture_destroy`** of the distortion lift's heightfield clears the lift.
- Internal: the distortion's pipeline maker takes a vertex sampler count; the source pass takes the window (for the
  lift); the runtime keeps a second record array (the sources on uneven ground) and the lifted pipeline.

#### Decisions where the ask left room (RFC 0018, phase 2's "Design")

1. **The lift through a setter of its own,** mirroring the volume anchor: explicit and additive, no struct grows (the
   source's 4 reserved bytes can't hold a pointer; the call has no frame struct), and no coupling to the volumes'
   anchor, which a host sets and clears with its fog.
2. **Bit 1 of the source's flags,** free since 0.18.0.
3. **A new vertex shader file used only by lifted sources on uneven ground**, a 16 x 16 grid; level ground takes the
   plain quad raised on the CPU, which also makes a flat lift exact.
4. **No lift: drawn as without the flag** (not refused): the lift is a window setting a host may set after its sources,
   and refusing the present would drop a frame for an effect. `LIFT` without `FLAT` is refused.
5. **The fold clamp on the surface:** one strength for the source, so a steep place dims the whole shape, to nothing
   where the ground under its band turns edge-on to the camera (a slope as steep as the line of sight). The plane's
   clamp would keep the strength and fold there (the CPU test shows it); a clamp per place would need a fragment
   variant (later, if a play-test asks).

#### Cost

- **Without the flag:** nothing (one flag test a source).
- **CPU, a lifted source on uneven ground** (the delta review's measures on this PC, review 1's clamp): about 23-33 µs
  a source and view for rings and discs of v2's size, at most about 280 µs at the 4,096-cell limit, about 0.2 ms for
  4 rings in 2 views. On level ground a lifted source costs its survey only (as unflagged).
- **The 64-sample cliff:** a shape wider than 64 samples each way under it (past 4,096 heightfield cells) skips the
  cells: its clamp costs the grid's triangles and the 30 points only, and no longer sees a feature narrower than a grid
  cell there (Known).
- **GPU:** 1,536 vertices a source on uneven ground instead of 6, each with one bilinear read, and the same fill. Not
  measured.

#### Checks

On this PC (Windows, Vulkan, RTX 3070 Ti):
- **`check.ps1` 83/83** (the new `btbh_gpu_distortion_lift_smoke` and its `_runs_verify` run; 131 shaders, SPIR-V and
  MSL present; the headers alone as C11 and C++17).
- **The lift smoke** (320 x 180):
  - **On the surface:** each case's field against the CPU's lifted shape (peak, largest error, texels past 5 % of the
    peak + 0.05 px of those covered): a ring on the rise 4.27 px, 0.034, 0 of 1,406; over the ridge 2.06, 0.172, 1 of
    836; with chroma 2.96, 0.216, 2 of 1,051; past the clamp 3.33, 0.195, 0 of 913; a disc's haze 2.90, 0.004, 0 of
    720; a level strip 1.80, 0.197, 1 of 729; a rising strip 1.17, 0.138, 2 of 593; a lifted ring and a facing disc
    5.99, 0.380, 1 of 1,501. Every frame against the undisplaced one resampled by the CPU's field: 0 pixels past 4
    levels (largest 1).
  - **Negative controls:** the same rings level at their middle's ground plus 0.15 (v2's way) and level at 0.15 are off
    at 85-91 % of their covered texels (ring on the rise 1,315 of 1,557 and 1,405 of 1,646; over the ridge 943 of
    1,105 and 1,035 of 1,197; the strip 777 of 885 and 770 of 860).
  - **Level ground:** `LIFT` on a flat lift at 0, and raised by 0.5, against the unflagged ring (0.5 higher): 0 pixels
    and the field byte for byte. On the grid over level ground (`bump`): the field within 0.0031 px of the plane's quad
    (1,022 of 1,144 texels differ in their last bits), 8 pixels by 1 level.
  - **No lift:** `LIFT` with no lift, a lift without a heightfield, a cleared lift, a destroyed heightfield: 0 px each
    against the unflagged sources; `LIFT` without the post flag: 0 px against the frame without sources.
  - **Bounds:** on the plateau 30 up the lifted ring is drawn (4,165 px changed) where the unflagged one is culled; at
    the street the lifted ring is culled (0 px) where the unflagged one is drawn.
  - **Views:** a split frame with a lifted ring across the line against the whole frame: 0 levels beyond 9.5 px of the
    line. **FSR 3:** the reactive mask against min(1, |d| / 6) x 0.8: largest 0 levels, 1,416 px marked.
  - **Prewarm:** with a lift set, the first frames with a lifted source on uneven ground made nothing; without, 3
    things (the lifted vertex shader, the fragment shader's module, the pipeline), all a prewarm makes.
  - The refusals; a missing `production_distortion_lift.vert` fails a frame on the rise and a prewarm with a lift,
    naming it, while unflagged and level-ground frames draw. **Runs verified:** 34 run draws, 0 mismatches.
- **The distortion test:** the lifted clamp on ground falling away from a 45 degree camera: lowest determinant 0.209
  over the three shapes at chroma 0 and 0.6; the plane's clamp on the same ground folds in every case (at most
  -0.028).
- **Identity** against the parent's build (`d6e88048`, built here before the change), 25 image-dumping smokes in three
  modes (plain, `BTBH_GPU_SCENE_RUNS=verify`, `BTBH_SMOKE_DISTORTION=1`), 1,107 images each: 1,105 are 0 px
  different. The other two, the SSR half smoke's FSR 3 frames (`fsr3-pan-half`, `fsr3-still-half`), differ in every
  mode and by 3,999 to 12,806 px between three runs of the same build (the reflections' and FSR 3's run-to-run
  variance on NVIDIA, 0.22.0's Known); that smoke draws no distortion. After `check.ps1` rebuilt the final tree,
  plain mode again: the same 1,105 at 0 px.
- **Shader bytes:** all 393 files (SPIR-V, MSL, reflection) of the 130 existing shaders match the parent build's;
  three files are new.
- **`swift build`** (against this build's libraries): complete, no warnings.
- Not run: macOS, Linux, a Steam Deck, v2 itself; no timed bench.

#### Review 1 (an independent review of `c617dae7`)

Four findings, all fixed; the reviewer's probes (`probe.c`, `fold.c`, `fold2.c`) reused.
- **The clamp missed narrow steep ground** (medium-low): its 30 points let a feature between them, or a symmetric
  crest where the central difference reads 0, go unseen. Under the CPU test's 45 degree camera, a ring of radius 4 and
  width 1 at strength 5000 folded over a smooth ridge (sigma 0.3, 1.6 steep) between the points (lowest Jacobians
  -0.53 to -1.15) and over a tent 0.5 wide even on a point (-0.70, -0.82). The clamp now takes every heightfield cell
  under the band (bounds over each cell's slopes) and every grid triangle under it, besides the points. Lowest
  Jacobian over every render pixel on the lift's own surface, the clamp against the first commit's: the ridge at
  -78.75 degrees 0.310 at 0.781 px (-0.626 at 1.856 px); at -56.25 and 11.25 degrees its far flank is past edge-on, so
  0 px (-1.153, -0.528); the wall 0.5 wide at -78.75 and -90 degrees 0.923 and 0.185 (-0.696, -0.816); the bank 1 wide
  0.278 and 0.064 (-0.498, -0.452). `btbh_gpu_distortion_test` asserts each: positive with the clamp, negative with the
  first.
- **The strength popped between the paths** (low): on the same level ground the grid's clamp was 2-8 % stronger than
  the plane's (at 1080 lines 16.87 against 16.03 px for radius 2.2 and width 1.4; 13.77 against 12.80 for 5 and 1.5).
  The lifted clamp now takes the plane's points too and its other places only where the slope thins them, so on level
  ground it is the plane's (to the bit for rings and discs; review 2: within rounding for a rising strip): the review's
  probe 16.033 = 16.033, 9.667 = 9.667, 8.228 = 8.228, 12.799 =
  12.799 px; the test, four sizes under its own camera, 18.051, 11.199, 8.968, 15.122 px on both; the smoke's ring on
  the grid over level ground 3.5700 px on both.
- **The culled lifted ring passed without lifted bounds** (low): its PUSH ring's lifted centre lay behind the camera,
  which culls it anyway. The test and the smoke's street half now use HAZE rings (no centre test), and the test adds
  negative controls: with the bounds not lifted (a survey of 0 to 0) the ring out of view is drawn, and the sunk ring
  lifted into view is culled.
- **Gaps** (low), now covered:
  - a negative `height_scale` (heights negated): the survey and record to the bit on the CPU, the GPU's field to the
    bit;
  - a negative `world_to_uv` scale (the field mirrored along x): the lift within 3.6e-7 and the same clamp on the CPU,
    the GPU's field within 0.00024 px (1 texel of 14,400 differs);
  - a ring across the heightfield's edge: the lift past it the edge column's to the bit, the survey's lowest the
    edge's (-0.325, not the rise carried on), no fold (0.196); on the GPU 0 of 1,271 covered texels past the tolerance;
  - a camera yawed 35 degrees: no fold (0.217); on the GPU 0 of 1,091 texels past the tolerance, the controls far off.
- **The vertex shader didn't change:** every shader file is `c617dae7`'s (and the 393 existing ones the parent's).
- **After the fixes** (the smoke's field against the CPU's, peak, largest error, texels past the tolerance): the ring
  on the rise 3.26 px, 0.026, 0 of 1,406; over the ridge 1.84, 0.153, 1 of 836; with chroma 2.61, 0.190, 1 of 1,051;
  past the clamp 2.77, 0.162, 0 of 913; the haze 2.90, 0.004, 0 of 720; the level strip 1.15, 0.126, 1 of 729; the
  rising strip 0.69, 0.082, 0 of 593 (the smoke's least peak now 0.5 px); the ring and disc 5.99, 0.331, 0 of 1,501;
  every frame 0 pixels past 4 levels. Runs verified: 50 run draws, 0 mismatches. `check.ps1` 83/83 (the CPU test now
  7.0 s, 1.6 before); identity in plain mode against the parent's images again 1,105 of 1,107 at 0 px (the SSR half
  smoke's two FSR 3 frames as before); the 393 existing shader files still the parent's; `swift build` complete.

#### Review 2 (a delta review of `ff4036a9`)

All four findings of review 1 closed, the clamp's cost measured as bounded (Cost, above); three low items, fixed:
- **The cells past the heightfield's edge were skipped** more than about 4 samples out: their range was held to
  [-4, width + 3]. A ring of radius 4 and width 1 over the review's ridge (sigma 0.3, 0.8 high, along x) clamped to
  0.004 px at x 0 and 14 but 0.920 at x 20 on the same ground (the edge column carried on). The range is now held only
  as far as an int needs (a billion); the 4,096-cell limit bounds the cost, and the clamped reads already give no slope
  across the edge. `btbh_gpu_distortion_test` checks x 14 against x 20 under a camera at each: 0.0169 and 0.0169 px
  (with the old range, 0.0169 and 0.6550: the test fails).
- **The fold checks couldn't catch a clamp too strong:** a clamp gone to 0 displaces nothing, which no fold check
  sees. The test now asks for a least strength where the ground under the band never turns edge-on (half the values
  printed when they were written): the ridge at -78.75 degrees 0.39 px, the wall at -90 0.42, the bank 0.43 and 0.65,
  the ring across the edge 1.32, the yawed camera 1.03. With the clamp forced to 0 in `btbh_distortion_pack_lifted`,
  the test fails (in `check_lift`'s fold check first; with that one skipped, at the ridge's floor); both files restored
  after, their hashes as before (`30de470e`, `5ba5b542`).
- **"The plane's to the bit on level ground"** holds for rings and discs; a rising strip's axis is its ends' difference
  raised by the lift before it on one path and after it on the other, about an ulp apart: the header, the RFC and this
  file now say so.
- **After the fixes:** `check.ps1` 83/83; no shader changed (the 393 existing files the parent's); `swift build`
  complete.

#### Known

- **The grid is linear across each triangle:** a band follows a crest that is sharper than a cell (a 16th of the
  source's quad) by cutting its corner, as a lifted mesh that coarse would. v2's field (a sample a cell, nearly planar
  cells) is finer than the grid for rings up to 16 cells across.
- **No depth test,** as without the lift: where the ground hides part of a shape on screen (a ridge before a valley),
  every layer draws.
- **The clamp is one strength a source and view:** a steep place dims the whole shape, and where the ground under the
  band turns edge-on to the camera it draws nothing (Decisions, 5). Against the first commit's clamp the smoke's rings
  on uneven ground are 0-36 % weaker (a ring on the rise 4.27 to 3.26 px, the level strip 1.80 to 1.15).
- **What the clamp doesn't cover:** the push's direction is a grid triangle's (the GPU's derivatives), so where the
  ground creases between triangles the field has a seam; ground folded over on screen (a crest hiding part of the
  band) draws its hidden part too, unclamped where it meets the crest; a shape wider than 64 samples each way (past
  4,096 cells) is clamped by the grid's triangles and 30 steep points only, so a feature narrower than a grid cell can
  fold under it; each cell and triangle is taken at its middle (the perspective within it).
- **The cost is estimated, not measured** (RFC 0018 phase 2, "Cost"): no timed bench was run.
- **Run only on Windows (Vulkan, RTX 3070 Ti).**

#### For the Mac (only it can check)

- **`production_distortion_lift.vert`'s metallib** (`tools/check.sh` builds and asks for it on Darwin): its MSL takes
  the heightfield as `texture(0)` and `sampler(0)` and the block as `buffer(0)`; generated and read here, never compiled
  to a metallib. If it fails, a frame with a lifted source on uneven ground fails naming it (level ground and unflagged
  sources don't need it): say so to the renderer.
- **`btbh_gpu_distortion_lift_smoke` on Metal** (Apple's filtering of the RGBA16F heightfield in the vertex stage; the
  field's tolerances are 5 % of a case's peak and 0.05 px, 2 % of the texels allowed past them) and the distortion
  test; the Swift suite.

#### v2: to adopt it (ADOPT)

- **Pin, bindings, shaders.** Regenerate the bindings: `btbh_gpu_window_scene_set_distortion_lift`,
  `BTBH_GPU_SCENE_DISTORTION_LIFT` (2) and `BTBH_GPU_SCENE_HAS_DISTORTION_LIFT` are new; no struct changed. The shader
  list from `CMakeLists.txt` gives the new `production_distortion_lift.vert` (and its metallib on the Mac).
- **Set the lift** once a stage, when the heightfield is made and before the prewarm:
  `btbh_gpu_window_scene_set_distortion_lift(window, &ground_lift, &report)` with the same `BTBHGPUSceneHeightLift` the
  street tiles are drawn with. Clear it (NULL) or destroy the heightfield when the stage goes. The prewarm then makes
  the lifted pipeline (with `BTBH_GPU_SCENE_POST_DISTORTION` in its post, as today).
- **Flag the stomp rings** `BTBH_GPU_SCENE_DISTORTION_FLAT | BTBH_GPU_SCENE_DISTORTION_LIFT`, and give **`position[1]`
  as the height over the street**: 0.15, not the middle's ground + 0.15. Radius, width, strength and chroma as today.
- **The rest (defaults, RFC 0018 phase 2's "Decisions for v2"):** the desert's flat haze discs and a beam's strip on the
  ground may take the flag the same way (their height over the ground in `position[1]`); facing sources (orbs, a fire's
  haze) can't (refused) and keep their own heights. The clamp follows the surface; the grid is 16 cells.
- **A/B:** a stomp on a 0.3 slope and on a hill's crest, with the flag and without: the band on the street at the far
  side, with the dust and the shock ring; `BTBH_DEBUG_DISTORTION=1` shows the field. With an older renderer (no
  `BTBH_GPU_SCENE_HAS_DISTORTION_LIFT`) keep today's level ring.

### 0.32.0: volume churn and a field slab over the terrain (RFC 0029)

On `feature/0.32.0-volume-churn` (from `release/0.30.0` at `d6e88048` and RFC 0029's draft, `f62efdd6`), asked for by
Be The Bullet Hell v2 for its desert sandstorm, whose brown clouds "look unrealistic when they move": the volumes' noise
can evolve in place instead of sliding, and a field's slab can lie over the terrain instead of one height for the map.
Built with every default of the RFC's "Questions for v2". Additive: one function and its 32-byte struct, a field flag
bit, a volume flag bit, two `HAS_` macros and three shaders (130 to 133, with metallibs). No struct grows. The 393
existing shader outputs are the parent build's bytes, and a frame that uses neither feature runs the passes it ran,
to the byte.

#### Added

- **`btbh_gpu_window_scene_set_volume_churn(window, const BTBHGPUSceneVolumeChurn *churn, report)`** and
  **`BTBHGPUSceneVolumeChurn`** (32 bytes: `phase` 0, `fields` 4, `flags` 5, `reserved16` 6, `reserved[6]` 8): one
  phase a window, in turns. Copied; it stays across `set_volumes` calls, for every present and prewarm; `NULL` clears
  it. `fields` bit i names `fields[i]`; a local volume opts in with **`BTBH_GPU_SCENE_VOLUME_CHURN`** (volume flags bit
  5, 32). Refused, keeping the churn it had: a `NULL` window, a phase that isn't finite (NaN, either infinity), a
  `fields` bit above 1, `flags`, `reserved16` or a reserved word not 0.
- **The churn: a lattice turn.** Each lattice corner's value, today's `a` (the hash's low 24 bits) and the hash's top
  byte `b` (thrown away until now, `-255/256..255/256`), becomes `a cos(theta_k) + b sin(theta_k)`,
  `theta_k = 2 pi frac((k + 1) phase)` for octave k. The taps are the same (eight hashes an octave); the sample points
  don't move, so nothing translates. The CPU computes the three `(cos, sin)` pairs in double from the float phase and
  gives exactly `(1, 0)` where the fraction is 0: at a whole phase the noise is today's to the bit. The variance is the
  same at every phase (no pulse); against phase 0 the pattern correlates as the RFC's table (`LOW` `cos 2 pi x`: 0 at a
  quarter turn, -1 at a half; `MEDIUM` and `HIGH` -0.2 and -0.6 there). The values reach `+-sqrt 2` mid-turn, the mean
  unchanged. Every quality churns, `LOW` included: the grid's fields, local volumes and clearings (a `CLEARS` volume
  with the bit churns its ragged edge), and `QUALITY_ANALYTIC`'s `ALONG_VIEW` fields (read once a ray).
- **`BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB`** (field flags bit 6, 64): the profile (`bottom`, `top`, the soft top)
  is read at `y - lift(x, z)`, `lift = height_scale * h + height_offset` from the window's volume anchor
  (`btbh_gpu_window_scene_set_volume_anchor`, 0.29.0): one bilinear read a froxel for both fields, no search. The
  texture and the noise are read as without the bit. It combines with everything (refused in no combination):
  - with `ALONG_VIEW` and `ANCHOR_LIFT` the texture is read as before and the profile follows the ground under each
    point;
  - with `BY_HEIGHT` the density counts the height over the anchor a ray crosses, `|d.y - (dL/dx d.x + dL/dz d.z)|`,
    the slopes from the same texel (its g and b times `height_scale * width * world_to_uv[0]` and the v counterpart):
    a ray down to the ground takes the same from the slab on a hill's faces as on the floor;
  - at `QUALITY_ANALYTIC` an `ALONG_VIEW` slab is the plane through its read point tilted by the anchor's slopes
    there, the closed form run in height over it (one read a pixel); `BY_HEIGHT` times the rise's magnitude;
  - without an anchor set the field is the level slab, to the byte.
- **`BTBH_GPU_SCENE_HAS_VOLUME_CHURN`** and **`BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR_SLAB`.**
- **Three shaders**, the anchor variants' sources with `BTBH_VOLUME_CHURN 1`: `production_volume_froxel_anchor_churn.comp`,
  `production_volume_froxel_global_cap_anchor_churn.comp` (heightfield slot 6, records 7) and
  `production_volume_analytic_anchor_churn.frag` (heightfield slot 5). Their block is the anchor variant's followed by a
  48-byte `BTBHVolumeChurnUniforms` (the three turns, the slab's two slope scales and half a texel in u and v: past
  the heightfield's last samples along an axis the slab's slope along it is 0, as the clamped lift is level there). The new code sits under
  `#if BTBH_VOLUME_CHURN` in `production_volume.hlsli` (`volume_lattice_turned`, `volume_noise_turned`),
  `production_volume_anchor.hlsli` (`volume_anchor_slab`, `volume_churn_noise_factor`),
  `production_volume_froxel.comp.hlsl`, `production_volume_analytic.frag.hlsl` and `production_volume_analytic.hlsli`.
- **When they run:** a frame runs the churn variants when a churn is set that names a field with a density and a
  `noise_strength`, or (from `LOW` up) the setting has a drawn volume with `BTBH_GPU_SCENE_VOLUME_CHURN` and a
  `noise_strength`; or an anchor is set and a field has a density and `ANCHOR_SLAB`. At `ANALYTIC` only `ALONG_VIEW`
  fields count, and no volume. Otherwise a frame with an anchored field (`ANCHOR_LIFT`) runs 0.29.0's anchor variants
  and every other frame the passes without them. A whole phase still runs the variants, so a prewarm at phase 0 covers
  the frames after it. Inside them a field the churn doesn't name, a volume without the bit and every medium at a whole
  phase take the turn `(1, 0)`; a frame packs no anchor bit when no anchor is set (the 1 x 1 fallback field sits in the
  heightfield's slot, never read). The churn doesn't make a frame draw: an empty frame stays empty.
- **The CPU reference** (`btbh_gpu_volumes.h`): `btbh_volume_lattice_turned`, `btbh_volume_value_noise_turned`,
  `btbh_volume_noise_turned`, `btbh_volume_noise_factor_turned`, `btbh_volume_churn_turn`, `btbh_volume_pack_churn`,
  `btbh_volume_slab_lift`, `btbh_volume_churn_runs`, `btbh_volume_churn_field_flags`, `btbh_volume_churn_problem`,
  and `btbh_volume_medium_at_churned` and `btbh_volume_analytic_churned`, which take a `BTBHVolumeChurnRead` (the churn
  block, the anchor's block and a texel reader); `btbh_volume_medium_at` and `btbh_volume_analytic_anchored` keep
  their signatures and read as before.
- **`btbh_gpu_volume_churn_smoke`** (ctest, so in `check.ps1` and `check.sh`; below) and the volumes test's
  `check_churn` and `check_slab`.
- **`btbh_gpu_volumes_bench`:** `BTBH_VOLUMES_BENCH_CHURN=[whole][,pair]` (both fields and every volume churning at
  0.04 turns a second, or held at a whole turn: the variants' fixed cost alone) and `BTBH_VOLUMES_BENCH_SLAB=[pair]`
  (the textureless mist over the anchor's hills), each paired with the same setting without.
- Internal, for the smokes: `btbh_gpu_window_scene_volume_variant` (which pass variant the last frame packed).

#### Changed

- `btbh_volume_check` takes field bit 6 and volume bit 5; field bit 7 and volume bits 6 and 7 stay refused. The
  volumes test's refusals moved from 0x40 to 0x80 for a field.

#### Identity

- **Shaders: 130 before, 133 after.** All 393 existing outputs (the 130 shaders' SPIR-V, MSL and reflection, and the
  three assets) are byte for byte those of a build of the parent commit (`f62efdd6`) in the same build tree, the five
  touched sources included (their new code under the define); nine files are new.
- **Frames with neither feature** run the passes they ran with the blocks they packed: the base passes' fields carry
  their public flags as before (the churn's internal bit and the anchor-bit strip are packed only for the churn
  variants), and the anchor variants' frames are 0.29.0's.
- **In the smoke, against frames with neither feature, 0 px** at `ANALYTIC`, `LOW`, `HIGH` and `LOW` with the global
  cap, each on the passes without the variants: the churn cleared, a churn naming a field with no noise, one naming a
  field with no density, `fields` 0 beside volumes without the bit, `ANCHOR_SLAB` without an anchor, an anchor whose
  heightfield was destroyed; `ANCHOR_LIFT` alone still runs the anchor variant. **Inside the variants, to the byte,
  with Vulkan on this PC:** whole phases 0, 1, -3 and 1000 draw the frame without a churn (0 px in the output and 0 in
  the HDR picture's RGBA16F bytes; the grid's scatter and emission textures 0 texels different); a flat heightfield at
  0 under `ANCHOR_SLAB` draws the level slab (0 px, 0 HDR px, 0 texels); `ANCHOR_SLAB` without an anchor beside a
  churn is the churn's level slab (0 px, 0 HDR px); a local volume without the bit beside a churning field keeps its
  own extinction to the byte (0 texels); in a churn frame that names no field, every froxel outside every volume's
  shape is the unchurned frame's (0 of 73,485 at `LOW`, 0 of 918,294 at `HIGH`, beside volumes and beside clearings
  with the bit).
- **On Metal the variants' identity is unverified:** the metallibs are compiled without `-fno-fast-math`, so the Mac's
  compiler may contract the variant's arithmetic otherwise than the base pass's, and a frame at a whole phase may
  differ from the frame without a churn in the last bits there (the header says so).
- **Not run on this branch** (they run at release time): the release's 20-run identity check against 0.30.0's images,
  `btbh_gpu_volumes_smoke` with `BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS` set to 0.30.0's shaders, and the Swift suite
  with the GPU tests (`swift build` only, here).

#### Cost

Not measured on this branch (the bench runs under the perf lock at release time; this branch's session doesn't take
the lock). The RFC's estimate stands: about four ALU operations a
lattice corner (32 a froxel at `LOW`, 96 at `HIGH`, for each churning medium whose box holds the froxel), one bilinear
read a froxel for the slab, and the variants' fixed cost (the heightfield's sampler, a block 80 bytes longer than the
base pass's); under 0.005 ms at the Deck preset, about 0.02-0.03 ms at 4K `HIGH`, about 0.05 ms on the phone. The
variants' SPIR-V is 73,144 and 74,784 bytes (the anchor variants' 65,436 and 67,076) and 41,700 for the analytic one
(37,520). To measure, under the lock: `btbh_gpu_volumes_bench` with `BTBH_VOLUMES_BENCH_CHURN=pair`,
`BTBH_VOLUMES_BENCH_CHURN=whole,pair` (the fixed cost alone) and `BTBH_VOLUMES_BENCH_SLAB=pair`, 48 rounds with the
cost log, at the Deck preset, 1440p `MEDIUM`, 4K `HIGH` and 1440p `ANALYTIC`, one view and split. CPU: the setter
copies 32 bytes; a frame that runs the variants takes three sine-cosine pairs in double and packs 48 bytes a view.

#### Checks

On this PC (Windows 10, Vulkan, RTX 3070 Ti); the release's 20-run identity check, the volumes smoke with 0.30.0's
reference shaders, the Swift suite with the GPU tests and the bench run at release time, not here:
- **`check.ps1` 82/82** (0.30.0's 81 and the new `btbh_gpu_volume_churn_smoke`), **133 shaders** with SPIR-V and MSL,
  the public headers C11 and C++17 with `/W4 /WX`; `swift build` complete (0 warnings). clang 19 (the Swift
  toolchain's) with `-Wall -Wextra -Wpedantic -Werror`, natively and with `__APPLE__`: `btbh_gpu_scene.c`, the churn
  smoke, the volumes test and the bench clean; the public header as C11 and C++17 clean.
- **`btbh_gpu_volume_churn_smoke`** (640 x 360, `NO_TEMPORAL`, about 13 s):
  - **Per froxel:** every froxel's extinction at phases 0.1, 0.37 and 0.8 against `btbh_volume_medium_at_churned`: 0
    outliers outside 1 % + 2e-3 of 221,184 (`LOW`), 746,496 (`MEDIUM`) and 2,764,800 (`HIGH`), worst 0.07 of the
    tolerance.
  - **No translation:** the quarter turn's best Pearson correlation with 81 unchurned grids whose `noise_offset` moves
    over plus or minus a noise cell in quarter cells: **0.030 (`LOW`), 0.017 (`MEDIUM`), 0.011 (`HIGH`)** (bound 0.4).
    The controls, translated and not churned: 1.0000 on one of the offsets, 0.954, 0.928 and 0.906 between them (a
    churn that slid would be caught).
  - **Over the phase** (against phase 0, the table in brackets): `LOW` 0.923 (0.924), 0.710 (0.707), 0.019 (0.000),
    -1.000 (-1.000) at 1/16, 1/8, 1/4, 1/2; `MEDIUM` 0.881 (0.881), 0.572 (0.566), -0.184 (-0.200), -0.597 (-0.600);
    `HIGH` 0.857 (0.857), 0.509 (0.505), -0.182 (-0.190), -0.622 (-0.619): within 0.05. **No pulse:** over 16 phases
    the mean within 1.22, 1.02, 0.76 % and the deviation within 1.75, 1.14, 1.18 % of phase 0's (bound 2 %).
  - **Smooth:** a step of 1/600 turn keeps a correlation of 0.99989 or more, no froxel moving more than 0.0042 (the
    turn's own bound 0.0057 to 0.0078; a quarter turn moves one by 0.40 to 0.46).
  - **The CPU's 3D shift search** (two cells each way, in eighths): at 1/16 turn the best shift is (0, 0, 0) at every
    quality; a pure drift of (0.5, 0.125, -0.375), its control, is found exactly (correlation 1.0000).
  - **The slab hugs a ridge** (the anchor smoke's two steep ridges on a rolling floor, a slab from 0.25 under the ground
    to 0.5 over it): every froxel against the smoke's own computation (density x `[bottom <= y - L <= top]`, L its own
    bilinear read of the heights as halves): `LOW` 73,728 froxels, 2,066 in the slab (342 on the crests, above y 1.5),
    0 mismatches; `MEDIUM` 248,832, 6,685 (940), 2 within the filter's reach of a face, 0 beyond. The control: without
    the bit the slab is level (0 mismatches against the level computation) and misses the anchored one by 1,678 and
    4,971 froxels. Beside a churning `BY_HEIGHT` field over the anchor at `MEDIUM`: 248,832 froxels against
    `btbh_volume_medium_at_churned`, 2 outliers.
  - **`ANALYTIC`:** the ridge's two slabs along the view (one `BY_HEIGHT`), every pixel against the smoke's own
    tilted-plane closed form: 52 of 567,042 values outside 1 % + 2e-3 (a thousandth allowed); the level slabs miss it on
    87,474 of 141,633. The churn, `ANCHOR_LIFT`, `ANCHOR_SLAB` and `BY_HEIGHT` together against
    `btbh_volume_analytic_churned`: 72 of 567,042; the reference without the turn misses 127,403 of 141,633.
  - **`BY_HEIGHT` over the anchor** (a gentle hill): the transmittance down to the ground (e^-0.5 = 0.6065) at
    `ANALYTIC` 0.6062 on the camera-facing face, 0.6062 on the far face, 0.6064 on the floor (worst pixel 0.0008 off);
    in `MEDIUM`'s grid 0.6085, 0.6057, 0.6070 (a spread of 0.0028; bound 0.03). World `|y|` would give 0.6806, 0.3930
    and 0.6062 (a spread of 0.29).
  - **Off the heightfield:** the level slab at the edge's height, past every edge (Review 1, below).
  - **Identity and the controls:** above. **The refusals:** 20, the churn kept (0 px); `ANCHOR_SLAB` alone and with
    every bit, a volume's `CHURN`, taken. **Prewarm:** with a churn and a slab set, 0 made after it at `ANALYTIC`,
    `LOW`, `MEDIUM` (one view and two) and `MEDIUM` with the global cap; without it the lazy log names the churn
    variant. A shader directory without `production_volume_analytic_anchor_churn.frag` or
    `production_volume_froxel_anchor_churn.comp` fails a churning frame naming it; the frame without the churn draws.
  - (The churn's medium has its noise at 2 cells a unit, not the RFC's 0.5: at 0.5 the slab holds about 1,600 cells
    and the grid's statistics wandered by 5 % from one realisation of the lattice to the next, more than the bounds.)
- **The volumes test:** whole phases turn `(1, 0)` and the turned lattice is the lattice to the bit over 10^6 corners;
  `a` and `b` correlate -0.0005; over 262,144 independent points the variance at 64 phases within 0.31 % of phase 0's
  and the correlation table within 0.003 at one, two and three octaves; phase 0.25 + n turns as 0.25 to the bit; the
  slab's lift and slopes against the heightfield's; a flat heightfield at 0 the level slab to the bit, one at 1.5 under
  a slab lowered by 1.5 the same; `BY_HEIGHT` on a tilted plane within 0.03 % of density x depth for 24 rays (world
  `|y|` parts them by 2.6x); the analytic tilted plane within 1.8e-7 of a fine march; the setter's checks and when
  the frames run the variants.

#### Review 1

An independent review: three findings in the slab and the smoke, and the docs; all fixed.
- **The slab's slopes off the heightfield.** The sampler clamps, so past the last texel centres the lift is level, but
  the texel's g and b still gave the edge texel's one-sided slope: off a map whose edge slopes 0.25, `BY_HEIGHT` took
  `|d.y - 0.25 d.x|` instead of `|d.y|`, and at `ANALYTIC` the plane tilted where the grid's slab is level. Now
  `volume_anchor_slab` and `btbh_volume_slab_lift` give 0 along an axis whose coordinate lies outside
  `[0.5 / width, 1 - 0.5 / width]` (v: `height`), the half texels packed in the churn block's `slab.zw`. The smoke:
  heights sloping 0.25 a unit to the x edges and 0.1 to the z edges, a `BY_HEIGHT` slab reaching past them. In
  `MEDIUM`'s grid 3,663 froxels past the x edges and 2,496 past the far z edge, every one the level slab's at the
  edge's height to the byte; at `ANALYTIC` 21,492 pixels read past the x edges (without `BY_HEIGHT`, a ground under
  both slabs) and 10,746 past each (with it, a ground inside that slab) within 0.00000 of the level slab's picture
  (bound 0.002). The controls: on the lattice within 3 units of an edge, where the slope is real, every one of 2,803
  and 672 froxels and 25,700 of 30,086, 15,043 of 15,043 and 15,043 of 15,043 pixels differ; the edge texels' slope
  would have changed the froxels past the edges by up to 51 % (x) and 26 % (z). With the clamp taken out of the
  shader the check fails: all 3,663 and 2,496 froxels, the pictures 0.372, 0.019 and 0.125 off (the file restored
  byte for byte after). The volumes test checks the C copy at six points on and off the lattice. Only the three churn
  variants changed bytes: the 393 existing outputs are still the parent build's.
- **`ANALYTIC` identity covers the HDR target.** The `ANALYTIC` pass writes only the scene colour target, which the
  tonemap to 8 bits could hide a difference in: every identity comparison now also compares its RGBA16F bytes (0 HDR
  px for the whole phases, the flat heightfield and every control, at each quality; a phase of 0.3 differs in
  191,525 HDR px at `ANALYTIC`).
- **An unnamed noisy field stays unturned in a churn frame.** Beside volumes with the bit, and clearings with it, a
  churn naming no field: every froxel whose centre lies outside every volume's shape (worked out from the volumes as
  set, not from the packed flags) is the unchurned frame's to the byte, 0 of 73,485 at `LOW` and 0 of 918,294 at
  `HIGH`; inside them 242 and 3,283 froxels (the volumes), 220 and 2,999 (the clearings) differ.
- **Docs:** the header says whole-phase identity is measured with Vulkan and unverified on Metal (the metallibs are
  compiled without `-fno-fast-math`); Checks and Cost say what runs at release time and wasn't run here.
- **After the fixes:** `check.ps1` 82/82, 133 shaders, the 393 existing outputs byte for byte the parent build's.

#### Delta review

A review of review 1's fixes: all four closed; two minor items, both fixed.
- **The off-map check couldn't see a per-axis fault.** Each edge terrain was level along the other axis, so a shader
  that zeroed both slopes past either edge, or read the half texel in u for v's and in v for u's, passed it. The edge
  terrains now slope along both axes: 0.25 a unit along x and 0.05 along z over 193 x 33 samples, and 0.1 along z and
  0.1 along x over 25 x 257 (so that the half texels in u and in v part by 0.3 to 0.6 units at the edges). Every
  `BY_HEIGHT` froxel of `MEDIUM`'s grid is checked against the smoke's own per-axis lift (level across an edge past it,
  its slope along the edge kept), not against a level slab, and so is every `ANALYTIC` pixel along the view (without
  `BY_HEIGHT`, and with it over a ground inside the slab), each counted past the edges, within a unit inside them and
  elsewhere; a centimetre about every edge is skipped (the GPU's u and v and the smoke's x and z may round to either
  side there):

  | Edge terrain | Grid: in the slab past the edges, within a unit, elsewhere (froxels compared) | Mismatches beyond a face | `ANALYTIC` pixels: past, within a unit, elsewhere | Outliers |
  | --- | --- | --- | --- | --- |
  | along x | 3,935, 858, 14,644 (248,532) | 0 (4 by a face) | 21,492, 7,536, 201,236, three grounds | 0 (worst 0.12 of the tolerance) |
  | along z | 2,223, 249, 14,707 (248,532) | 0 (9 by a face) | 49,250, 3,198, 177,748, two grounds (read at y = -10) | 0 (worst 0.10) |

  The computed controls: past the edges the edge texels' slope across them would have put 3,911 and 2,221 of the
  froxels out, both slopes zeroed 3,341 and 764. **By experiment** (the shader changed, the smoke's two off-map asserts
  disabled to see every number, both files restored after and their hashes checked): zeroing both slopes past either
  edge gives 3,341 hard mismatches past the x edges (and 21 and 269 more) and 764 past the z edge (142, 4,013), and at
  `ANALYTIC` 20,218 and 21,491 outlier values past the x edges; the half texels swapped give 28, 234 and 38 hard
  mismatches along x and 46, 150 and 323 along z, and 3,980, 834 and 1,885 outlier values within a unit inside the x
  edges. Either fails the check. (The level-slab comparison of review 1 is replaced by this one.)
- **The header overclaimed Vulkan:** whole-phase identity is "measured with Vulkan on one driver, an RTX 3070 Ti's"
  (it depends on how the driver's compiler contracts the arithmetic), in the churn struct's comment and the Identity
  bullet.
- **After the fixes:** `check.ps1` 82/82, 133 shaders, the 393 existing outputs byte for byte the parent build's
  (no shader changed); `swift build` complete.

#### ADOPT (Be The Bullet Hell v2)

1. Guard it with `BTBH_GPU_SCENE_HAS_VOLUME_CHURN` and `BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR_SLAB`, and a switch of your
   own: with it off your frames are 0.30.0's.
2. **The anchor, once a stage:** `btbh_gpu_window_scene_set_volume_anchor` with the `BTBHGPUSceneHeightLift` the Height
   terrain draws with (`ground.rs` 495: its heightfield, `world_to_uv`, `height_scale` 1, `height_offset` 0). `NULL`
   (or destroying the heightfield) clears it.
3. **The storm and the khamsin:** `slab_field` and `fog_field` with `BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB`, their
   `bottom` and `top` heights over the ground (drop `f.ground`: `bottom: s.bottom`, `top: s.top`). The storm hugs the
   hills and sits on the valley floors; the khamsin (`BY_HEIGHT`) then counts its height over the ground. The ground
   fog can take the bit too.
4. **The churn, every frame:** `btbh_gpu_window_scene_set_volume_churn` with `phase = fract(seconds * rate)`, computed
   in f64 and wrapped with `fract` before the cast (about 0.04 turns a second: a quarter turn in the 6.5 s the drift
   takes to cross a feature), and the field mask `fields = 0b11` (the khamsin is field 0, the storm field 1). Keep the
   wind's `noise_offset` drift; it can drift slower now that the shape evolves on its own.
5. Local volumes (dust, gas, steam, blasts) can take `BTBH_GPU_SCENE_VOLUME_CHURN` one by one.
6. **Prewarm** after setting the anchor, the volumes and the churn (at any phase, 0 included): it makes the churn
   variants for the frames that run them.

#### Known

- **The `IN_VOLUMES` variants at `QUALITY_ANALYTIC`** read every field level and unchurned (no texture slot; RFC 0029,
  question 4). At `LOW` and up they take the churn and the slab from the grid.
- **In the grid** the slab's faces are sampled at the froxel centres, as a level slab's are.
- **Past about 8,000 turns** the float phase's step is coarser than a 60 Hz frame's change: wrap it.
- **Run only on Windows (Vulkan, RTX 3070 Ti).**

#### For the Mac (only it can check)

- **The three metallibs** (`tools/check.sh` asks for them on Darwin): the froxel variants' MSL gives textures and
  samplers 0 to 6 and the records buffer 1, the analytic variant's 0 to 5, as the anchor variants'; generated and read
  here, never compiled to a metallib.
- **`btbh_gpu_volume_churn_smoke` on Metal**, whose identity checks (whole phases, the flat heightfield) expect 0 px: if
  Metal's compiler contracts the variant's arithmetic differently from the base pass's, they report the difference.
- **`btbh_gpu_volumes_smoke`, `btbh_gpu_volume_anchor_smoke` and the volumes test on Metal.**

### 0.31.0: a dithered height fade (RFC 0028)

On `feature/0.31.0-height-fade` (from `26177606`, RFC 0028's draft on `release/0.30.0`'s `4eed6f3a`), for Be The Bullet
Hell v2's "Behind buildings: Above kaiju" camera: what stands at or above the player kaiju's highest point fades, the
street-level city stays solid. RFC 0028 with every default of its "Questions for v2". New: one flags2 bit (the byte's
last), one prewarm bit and one `HAS_` macro; no struct grows (the batch keeps its 288 bytes). Shaders: 16 new (146, all
with metallibs); `production_model.frag.hlsl` gained `#if BTBH_HEIGHT_FADE` parts, and the 130 existing shaders' 393
outputs are 0.30.0's byte for byte. A host that never sets the bit draws byte for byte as 0.30.0, opens no new file and
makes no new pipeline (proofs below).

Why: v2's camera mode keeps the camera above and behind the kaiju, where tall buildings hide it. Nothing fades part of
an opaque batch today: transparency moves a whole batch out of the depth and the shadows, DISSOLVE and SHATTER come with
their own motion and custom floats, `alpha_cutoff` has no height. v2 cuts its storeys and draws see-through copies.

#### Added
- **`BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE`** (flags2 bit 7, 128) and **`BTBH_GPU_SCENE_HAS_HEIGHT_FADE`**, on an
  opaque batch:
  - **The rule:** each instance's custom y is a height H and its custom z an amount F (clamped to 0..1);
    `surface_parameters1.z` is the band B (world units, 0 or more) and `.w` the least opacity A (0..1). A fragment whose
    world y (after `height_lift`, before `world_curvature`) lies at or above H is cut where
    s = F (1 - A) saturate((y - H) / B) (B 0: 1 at or above H) exceeds its pixel's place in SHATTER's 4 x 4 ordered
    pattern on the render target's pixels (`btbh_surface_coverage_visible`, 1 - s its coverage): a share s of each
    4 x 4 block, to the nearest 1/16, the same pixels every frame (v2's A 0.2 at F 1 cuts 13 of 16: 0.1875 shows). Below
    H, and wherever s is 0, the batch draws as without the bit, depth included. A NaN H or F cuts nothing (tested on the
    bits, for Metal's fast math); H +infinity nothing, -infinity the whole instance by F (1 - A); F +infinity is F 1. A
    cut fragment leaves no colour, depth, motion or G-buffer value: SSAO, HBAO, SSR, the distance pass, the volumes, the
    fog, the cascades' screen passes, FSR 3 and the phone TAAU see what is behind it.
  - **The custom floats are taken flat** (the same at every vertex, as an FX card's) by `production_prepass_fade.frag`
    and the `_fade` files: H and F reach the cut as set, an infinity as it is (interpolated, it arrived as a NaN), a
    finite H without a ULP's wobble. The vertex shaders are unchanged. Side effect: the `_fade` files take custom x and
    w (the light factor, GLITTER's level, a world detail's seed) exactly too, so they match the interpolated scene files
    except where a value sits at a rounding edge (none in the smoke, whose towers' x and w are 0). Two edges: a custom
    x of +infinity is 1 to the light factor (the bit clamp in `production_light_factor.hlsli`) and above GLITTER's
    threshold in a `_fade` file, which lights the instance, while the interpolated files see a NaN and leave it dark:
    the discard path is lit, the `EQUAL` path and the unfaded twin dark. And a world detail's seed of 2^22 or more
    (either sign), or an infinite one, may give another detail offset. In both the interpolated files are the ones off
    their own documented contract (custom x clamped to 0..1, only a NaN 0; a seed exact up to 2^24), which predates
    0.31.0.
  - **Two paths, picked per batch and frame.** With `BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS` and the prepass running,
    the prepass cuts (`production_prepass_fade.frag`, beside the fast shadow fragment shader, in its place) and the
    opaque pass draws the batch at `EQUAL` without depth writes, with the scene files as they are: a kept pixel's depth
    is the prepass's, a cut one's lies behind it, so `EQUAL` fails it early (`LESS_EQUAL`, the prepassed batches'
    compare, would let it through and leave the wrong depth: RFC 0028, "`LESS_EQUAL` doesn't drop them"). Otherwise (no
    `DEPTH_PREPASS`, `BTBH_GPU_SCENE_PREPASS=0`, a frame without a prepass) the scene shader's one discard cuts, from
    the batch's `_fade` file at `LESS` with depth writes: `production_model_fade.frag` and the siblings of the files a
    frame picks (`_2d_shadows`, `_unshadowed`, the cascades' three, the cover's six; on a lean frame the lean three),
    found beside the host's fragment shader. A lean frame's faded batch keeps the lean tier (prepassed, its lean file at
    `EQUAL`).
  - **Whole, as without the bit:** the shadow maps (the sun's, the secondary sun's, the spot's, the omni cube), the
    particle transmittance map, the radiance cascades' material sources.
  - **Refused** by the presents (`BTBH_GPU_INVALID_ARGUMENT`, "GPU scene batch N: flags2 HEIGHT_FADE: ..."; a batch with
    both bits names "flags2 DEPTH_PREPASS" for the rules they share), with the prepass or the fade switched off too: a
    batch the transparent or refraction pass draws, `depth_compare` other than `LESS`, a stencil, `alpha_cutoff` above
    0, `dug_by`, `DISSOLVE`, `SHATTER`, `PIXEL_WATER`, `ICE`, an animated model, `INSTANCE_UV_RECT`, a world detail with
    a texture or a table with `map_layers` seeded by custom y or z, a band below 0, a least opacity outside 0..1. The
    first five are the prepass's rules, kept with or without it: a template valid with the prepass is valid without.
    The prewarms drop the bit from such a batch, as they do `DEPTH_PREPASS`'s.
  - **A missing fade file** (shaders from before 0.31.0) fails the present or prewarm that needs it, naming it: "A faded
    batch's fragment shader, <file>, is missing (build the shaders from 0.31.0 or later): <path>". A solid building
    would hide, without a word, what the fade shows.
- **`BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS`** (`prewarm_flags` bit 2, 4): a faded template also makes the
  pipelines it draws with without the bit (with `DEPTH_PREPASS` the plain depth-only one and its `LESS_EQUAL` ones), so
  the mode's toggle makes nothing; with `BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS` a prepassed faded template also
  makes its `_fade` ones (and with both bits its `LESS` ones). Bit 3 and up stay refused.
- **`BTBH_GPU_SCENE_HEIGHT_FADE`** (read once a present or prewarm): `0` checks the bit, then ignores it (every batch
  draws byte for byte as without it: v2's A/B); `temporal` turns the pattern a place a present while FSR 3 or the phone
  TAAU runs, so that the accumulation averages it (v2's look test; it flickers without them; the stable pattern is the
  default).
- **The cost log:** a frame's line (and a pass frame's) that drew a faded batch ends with `fade_draws=` (the opaque
  pass's faded draws, both paths; a render into a target's join the next frame's line, as its draws do).
- **Sixteen shaders:** `production_prepass_fade.frag` (no texture, one block: the band, the least opacity and the
  phase; the scene vertex shaders' world position and custom floats at locations 2 and 5) and the fifteen
  `production_model*_fade.frag` (each its sibling's source with `BTBH_HEIGHT_FADE 1`), on `production_height_fade.hlsli`
  (its C copy `src/gpu/btbh_gpu_height_fade.h`). Their reflection is their siblings' to the byte: the fade reads
  nothing new (the phase rides in `MaterialPBR.lamp_controls.z`, 0 and unread elsewhere). All make SPIR-V, MSL,
  reflection and on the Mac a metallib.
- **Pipelines of their own** (`BTBHGPUSceneHeightFadePipelines`, 1,740 pointers, about 14 KiB), made with a runtime's
  first faded batch (a frame's or a prewarm's); the lazy creation log names them by their file and `depth=eq`.
- **Tests:** `btbh_gpu_height_fade_test` (CPU, CTest `btbh_gpu_height_fade`: the C copy's steps, band, NaN and
  infinities, phase; every refusal's text); `btbh_gpu_height_fade_smoke` (GPU, with `_runs_verify` and `_cost_log`
  runs, in `check.ps1`'s and `check.sh`'s GPU lists); the order test's bit, prewarm bit, macro, offsets and run keys;
  the flags smoke's bit 7 (taken now); the prepass smoke's unknown prewarm bits (from 3); the shader reflection test's
  fade files. A test-only hook, `btbh_gpu_scene_set_height_fade_test_compare` (internal), for the smoke's negative
  control.

#### Changed
- **The run keys:** the shared key leaves `HEIGHT_FADE` out (a faded batch and its unfaded twin continue one run in the
  shadow passes and the cascades' sources); the opaque pass's key compares it always, and the prepass's too.
- **`production_model.frag.hlsl`'s one discard** gains the fade's term under `BTBH_HEIGHT_FADE` (0 by default: the
  preprocessor drops it from the 15 existing scene files, whose outputs are unchanged).

#### Decisions where the RFC left room or was off
- **The pattern's order, in words:** the RFC's prose called it SHATTER's "in reverse" (the pixels SHATTER keeps longest
  cut first); its code, built as written, cuts first the pixels SHATTER drops first. The RFC is corrected ("As built").
- **Rule 10** refuses only a world detail or table that draws (a texture, `map_layers`): only those read the seed.
- **The missing file's message** takes the FX card's form, the file's name first.
- **The smoke** is `Tests/btbh_gpu_height_fade_smoke.c` (the RFC named it `btbh_gpu_scene_height_fade_smoke`); it
  reads each pixel's world y from the camera's ray met with the tower's face, not from the depth.

#### Identity
- **Shaders:** the 130 existing shaders' 393 outputs (SPIR-V, MSL, reflection) byte for byte against a build of
  `26177606` (whose shaders are `4eed6f3a`'s: the RFC's commit touched docs only); 441 files now, 48 new.
- **Pixels:** the 11 identity smokes against that build, four modes (plain, runs verified, runs off, through
  `present_views`), 421 images each: 1,684 images, 0 px different, every run-verify window 0 mismatches. (The flags
  smoke's bit 7, refused before, is drawn now on a batch whose custom floats are 0: its pictures are unchanged.)
- **Nothing made:** a fresh window's first frame without the bit names no fade file and no `depth=eq` pipeline in the
  lazy creation log. `BTBH_GPU_SCENE_HEIGHT_FADE=0`, F 0 and A 1 draw the unflagged frames to the byte, both paths.

#### Cost
Not measured: no bench was run for this change (the machine's perf lock wasn't taken). RFC 0028's estimates stand: about
a dozen ALU a faded fragment; prepassed, the prepass's faded draws write their depth late and the opaque pass shades
each pixel once (about neutral); otherwise a cut fragment runs the scene shader up to the discard and what shows behind
it is shaded too: at the Deck preset on this desktop about +0.07-0.25 ms for a quarter of the frame faded, on v2's phone
Low (lean) about +0.8-2.7 ms for a tenth. The frame bench's `+fade` modes and v2's `tools/gpu_cost.py` (RFC 0028, "The
benches") are left to run. Memory: 14 KiB of pointers with the first faded batch; CPU: a 16-byte block a prepass run.

#### Checks
On this PC (Windows 10, Vulkan, RTX 3070 Ti): `tools/check.ps1` **85 of 85** (0.30.0's 81, and the CPU test, the smoke,
its `_runs_verify` and `_cost_log` runs), 146 shaders with SPIR-V and MSL, the public headers C11 and C++17; `swift
build` complete (0 warnings). The smoke (146 checks after review 1, below; the same under `BTBH_GPU_SCENE_RUNS=verify`,
12 run draws checked, 0 mismatches): a tower 2 x 8 x 1 with H 3, B 1, A 0.2, F 1 before a red box, its 12,046 inside
face pixels at 256 x 256:
- the cut set the C copy's to the pixel (5,882 cut, 0 wrong, 0 within 1e-5 of a step, none off the face or below H),
  every cut pixel what lies behind to the byte, every other pixel the unflagged frame's (the face below H, the ground,
  the tower's 1,860 shadowed ground pixels), both paths, the two paths' frames the same to the byte;
- the cut height (B 0): the lowest cut pixel 0.0018 above H, a row 0.0373; the band in eighths at B 4, the whole
  blocks' cut share within 0.02 of their mean s (0.021/0.041 to 0.750/0.743); every whole block above H + B keeps 3 of
  16 (398 blocks); F 0.5 cuts 6; A 1 and F 0 the unflagged frame; a faded and an unfaded instance in one batch (0 px on
  the unfaded one); a lifted tower cut at the lifted y;
- every file of the sixteen through both paths (the sun's, sun and omni, the spot's map alone, unshadowed, the
  cascades' three, the cover's six, the lean three), each held as above, and each first frame naming one `_fade`
  pipeline, one `production_prepass_fade.frag` and one `depth=eq`; under the cascades the frame that hides the tower
  lights the ground round it differently (208 px: the cascades take the view's visibility), so there the tower's
  pixels aren't compared against it (the cut set, the cut pixels' colours and the two paths still are, to the byte);
- negative controls: the prepassed faded tower's opaque pipelines at `LESS_EQUAL` (the hook) let all 5,882 cut
  fragments through (counted as wrong); the fade switched off, likewise;
- `=temporal` without a temporal upscaler the stable frames to the byte; under FSR 3 (window frames) 8,267 px off the
  stable ones, two stable windows 0 px apart;
- the refusals by the present (eleven, each also with `BTBH_GPU_SCENE_HEIGHT_FADE=0` and with both bits under
  `BTBH_GPU_SCENE_PREPASS=0`) and by the prewarm (passes; the unflagged render after it makes nothing);
- the prewarm with bit 2, full and lean: the faded and unfaded frames after it make 0 pipelines and 0 shaders (without
  bit 2 the unfaded frame makes 2); bit 3 refused;
- a shader folder without the 48 fade files: the faded render fails naming `production_model_2d_shadows_fade.frag`,
  the prepassed one `production_prepass_fade.frag`; an unflagged frame 0 px from the full folder's;
- the cost log: `fade_draws=1` last on the four faded frames' lines, none on the two others;
- (review 1) NaN and the infinities, both paths: H NaN, F NaN and H +infinity the unflagged frame to the byte; H
  -infinity the whole face by 0.8 (9,782 cut, the C copy's); F +infinity the F 1 frame to the byte;
- (review 1) a prepassed faded tower under `BTBH_GPU_SCENE_PREPASS=0` (the `_fade` file) the prepass path's frame to
  the byte;
- (review 1) two jitters under FSR 3 (window frames at the render size, its render-size scene colour read back): two
  frames whose unflagged pictures differ in 25,705 pixels cut the same render pixels where the face covers them in both
  above H + B (6,092 compared, 4,943 cut, 0 apart, 0 off the C copy's pattern), the prepass path's frames the `_fade`
  file's;
- (review 1) two views split down the middle (`present_views`, the main camera each): each half cuts the C copy's
  pixels (3,001 and 2,989 cut, the tower across the line), the two paths alike, the same cut set as one view's.
The CPU test: a block cuts round(16 s) over 1,601 shares; 22 refusals, 6 allowed materials. Not run here: the Mac
(`check.sh`, the sixteen metallibs, the smoke on Metal), Linux, a Steam Deck, the phone, v2 itself.

- **Review 1** (an independent review: one important finding, two minor, all fixed):
  - **H and F arrived interpolated.** The custom floats reached the fade as a smooth varying: a per-vertex infinity
    arrived as a NaN (measured on this RTX 3070 Ti), so H -infinity and F +infinity cut nothing, and a finite H could
    wobble by a ULP. `production_prepass_fade.frag` and the `_fade` files now take them flat (`nointerpolation` on the
    fragment input only, as RFC 0026's FX card does); the 130 existing shaders' 393 outputs are still 0.30.0's to the
    byte, and the fifteen `_fade` files' reflection still their siblings' (their MSL: `user(locn5), flat`). The
    smoke's two paths still agree to the byte everywhere.
  - **No GPU test for NaN and the infinities:** added (above), both paths.
  - **Three tests the RFC promised:** a prepassed faded batch under `BTBH_GPU_SCENE_PREPASS=0`, two jitters under FSR
    3, split views: added (above).

#### Known
- **`EQUAL`'s corners** (prepassed only): a platform whose prepass and opaque pass don't compute the same depth leaves
  a hole at a kept pixel (`BTBH_DEBUG_PREPASS=1` shows it magenta; NVIDIA holds the invariance, RADV and Metal are RFC
  0016's open gates); an opaque batch drawn before a prepassed faded one that writes a farther depth (`ALWAYS`,
  `GREATER`, `GREATER_EQUAL`, `NOT_EQUAL`) covers its kept pixels there (RFC 0028, question 7: accepted).
- **FSR 3 and the phone TAAU** anti-alias the stable pattern's edges but don't blend it into a soft fade; in motion the
  background behind a faded top is reprojected with the building's motion (FSR 3's depth dilation); the opaque pass
  can't mark the reactive mask.
- **On the phone (not prepassed, lean)** a cut fragment costs its shading up to the discard and what shows behind it:
  keep F on the instances in the way.
- **Not in the smoke:** `world_curvature` (the cut is at the unbent y by construction: the fragment shaders take the
  unbent world position) and `BTBH_DEBUG_PREPASS`'s finders against a faded batch. The split frames aren't the
  one-view frames to the byte (32 px, unflagged too: the views' own); their cut sets are the same.

#### For the Mac (only it can check)
- **The sixteen metallibs** (`tools/check.sh` asks for them on Darwin): their MSL is generated and read here (the
  prepass file's inputs at `user(locn2)` and `user(locn5)`, its block at `buffer(0)`), never compiled to a metallib. If
  one fails, a faded frame on Metal fails naming it; say so to the renderer.
- **`btbh_gpu_height_fade_smoke` on Metal:** both paths (the renderer runs the prepass on Metal; v2 keeps it off there
  until RFC 0016's gate). The prepassed path's `EQUAL` needs the prepass and the opaque pass to compute the same depth
  (RFC 0016's invariance, an open gate on Metal): if the smoke finds the two paths' frames apart, or kept pixels
  missing on the prepassed path, that is the hole RFC 0028 "Two paths" describes, and v2's Metal frames should stay on
  the `_fade` path (no `DEPTH_PREPASS` there, as today). The smoke's NaN and infinity instances (H NaN, F NaN, H plus
  and minus infinity, F +infinity, both paths) run under Metal's fast math there: the shader tests NaN on the bits, and
  `saturate` of an infinity is what fast math may change. The `[[flat]]` custom floats on the fragment side only (the
  FX card's form) are Metal's first such scene files.
- **The Swift suite on the Mac.**

#### Be The Bullet Hell v2: to adopt it (ADOPT)
1. **Pin and shaders:** `renderer.pin` to the release; `tools/build_shaders.py` reads CMake's list and builds the
   sixteen new files (`production_prepass_fade.frag` and the fifteen `production_model*_fade.frag`), metallibs too. A
   package that never fades may leave them out (they are looked for only when a faded batch needs one); one that fades
   on the phone needs at least the three lean `_fade` files.
2. **Bindings:** regenerate for `BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE` (128),
   `BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS` (4) and `BTBH_GPU_SCENE_HAS_HEIGHT_FADE`. No struct changed.
3. **The kit's chunks and the landmarks' templates:** `surface_parameters1.z` 0.15 cells (the band) and `.w` 0.2 (the
   least opacity), on the templates whether the mode is on or not (every run key compares them: a faded batch and its
   unfaded twin then continue one shadow run). Their custom y and z become the fade's: a world detail or table seeded by
   y or z (seed 2 or 3) is refused with the bit (seed by x or w, as today's w).
4. **In "Behind buildings: Above kaiju", each frame:** the bit on those batches; on every instance custom y = H, the
   kaiju's highest world y this frame (its bounds' top, in the city's lifted world y), and custom z = F, 1 on the
   instances between the camera and the kaiju and 0 on the rest (the faded area, and on the phone its cost, stays
   small). Out of the mode the bit off (an F of 0 draws the same pixels, but on the faded pipelines).
5. **Drop the workarounds:** the storey cut and the see-through copies of the cut storeys; the fade replaces both, keeps
   the depth, the shadows and the cascades' light whole, and costs no extra draws.
6. **Prewarm:** `BTBH_GPU_SCENE_PREWARM_HEIGHT_FADE_BOTH_VARIANTS` in the post's `prewarm_flags` with the bit on those
   templates (beside `BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS`, as today): the mode's toggle then makes nothing.
7. **A/B and the look:** `BTBH_GPU_SCENE_HEIGHT_FADE=0` (the frames without the fade, no rebuild), `=temporal` for the
   turning pattern under FSR 3 and the phone TAAU (a look test; say which v2 picks: RFC 0028, question 5). The cost
   log's `fade_draws=` counts the faded draws; `tools/gpu_cost.py` with the mode on and off, on the phone at Low too.

### 0.31.0: skeleton transforms and two test hooks made public (for v2's pose layers)

On `feature/0.31.0-pose-queries` (from `release/0.30.0` at `d6e88048`), for Be The Bullet Hell v2, which adopted RFC
0027 and asked for two things: it re-reads the glTF only to find its kaijus' leg heights for the masks (in each idle
clip's first pose), and its tests declare two internal functions by hand. Additive: a clip's name, five skeleton
transform queries, a constant and a `HAS_` macro; two functions moved from `src/gpu/btbh_gpu_internal.h` to the public
header, their result now a `uint8_t` (it was a `bool`). No struct changed, no shader, nothing on the GPU; the palettes
are 0.30.0's to the bit.

#### Added
- **`btbh_gpu_animation_library_animation_name(library, animation_index)`:** the clip's glTF name, NUL-terminated,
  valid while the library lives; `NULL` when the clip has none or past the clips. A host finds a clip by name with it
  (v2's idle clip).
- **`btbh_gpu_animation_library_node_rest_transform(library, node, translation[3], rotation[4], scale[3])`:** the
  node's rest transform as the library decoded it, the transform every clip's channels start from: the file's floats
  (the rotation as written, not normalised; the matrices normalise it), or the identity's part where the node gives
  none (0; 0, 0, 0, 1; 1). **A node with a `matrix`** gives the identity's parts: the library keeps the matrix whole
  (it doesn't decompose it), and the world matrices use it. The rest pose is the file's node transforms, which a rig
  may not stand in (a bind pose lying on its back): the header says to measure a standing rig in its idle clip.
- **`btbh_gpu_animation_library_node_world_matrix(library, animation_index, time, node, matrix[16])`:** the node's world
  matrix at rest (`animation_index` **`BTBH_GPU_ANIMATION_REST`**, `0xFFFFFFFF`; the time unread), or in a clip at a
  time, through the palettes' own code: the clip sampled as one sample of weight 1
  (`btbh_gpu_animation_library_sample_skin`'s path, `btbh_gpu_animation_sample_local_transforms` and the blend), the
  same local-to-world composition. At rest every node takes its rest transform and a node with a matrix its matrix; in
  a clip such a node keeps its matrix unless the clip animates it (glTF forbids that). A time before a channel's first
  key or past its last holds that key, as the palettes do.
- **`btbh_gpu_animation_library_world_matrices(library, animation_index, time, matrices, node_count)`:** every node's
  world matrix in one call (`node_count * 16` floats by library node, `node_count` the library's node count), each the
  bits `_node_world_matrix` gives. Each world matrix call samples and composes every node, so k `_node_world_matrix`
  calls do that work k times; this does it once.
- **`btbh_gpu_animation_pose_node_world_matrix(pose, node, matrix[16])`** and
  **`btbh_gpu_animation_pose_world_matrices(pose, matrices, node_count)`:** the same in the pose's current samples:
  their blend, or the layers over the base when a sample is masked and there are two or more (RFC 0027), as a scene
  draws the pose.
- **The convention** (the header says it): 16 floats, column-major as the palettes and glTF (row r, column c at
  `[c * 4 + r]`, the translation in `[12]`, `[13]`, `[14]`, a point mapped to `M p`), in the model's space (the glTF
  scene's, where its skinned vertices land) before the instance's transform; a node's height in the model is `[13]`. A
  joint's palette matrix is its node's world matrix times its inverse bind matrix, to the bit.
- **Refusals:** each returns 1, or 0 with its outputs untouched: a `NULL` library, pose or output, a node past the
  count, a node count other than the library's (the all-node calls), a clip past the clips (other than the rest), a
  time that isn't finite with a clip, a clip the library can't sample (the palettes refuse it too), a pose without
  samples.
- **`BTBH_GPU_HAS_ANIMATION_SKELETON_TRANSFORMS`:** the name call, the constant, the five queries and the two hooks
  below.
- **Tests:** `btbh_gpu_animation_skeleton_test` (CPU; ctest, so in `check.ps1` and `check.sh`),
  `Tests/btbh_gpu_animation_hook_hash.h`, and `Tests/Fixtures/idle-clip.gltf` (2.4 KB: Hips 0.2 up and turned -90
  degrees about x, lying on its back, with a Foot 1 below; an unnamed clip and an Idle clip that stands the hips 1.5
  high).

#### Moved to the public header (their result now `uint8_t`)
- **`uint8_t btbh_gpu_animation_pose_sample_skin(const BTBHGPUAnimationPose *pose, uint32_t skin_index, float
  *matrices, uint32_t matrix_capacity)`** and **`uint8_t btbh_gpu_animation_pose_sample_local_transforms(const
  BTBHGPUAnimationPose *pose, float *translations, float *rotations, float *scales, uint32_t node_count)`**: for tests
  and tools, on the CPU (a pose's palette and its blended local transforms as a scene computes them, sampled anew each
  call, without the palettes a window keeps). The same names, parameters and behaviour; **the result is a `uint8_t`
  (1, or 0 with the outputs untouched) where it was a `bool`**, like every other 0-or-1 result in the public headers,
  none of which used `bool` (so `btbh_gpu.h` doesn't include `<stdbool.h>`). `btbh_gpu_internal.h` no longer declares
  them; the renderer's caller (`btbh_gpu_scene.c`'s palette sampling) and the tests compare the result with `!= 0u`.
  A host that declared them by hand returning `bool` must take the header's declarations (v2: ADOPT 2).

#### Changed (internal)
- The palette code builds every node's local and world matrices in one function
  (`btbh_gpu_animation_build_world_matrices`), which the palettes and the new queries share; the blends
  (`btbh_gpu_animation_library_sample_blended`, before `_sample_skin_blended`, and the layered one) build into a target,
  a skin's palette or a run of nodes' world matrices (one node, or every node). The same arithmetic in the same order:
  the palettes don't move a bit.

#### Cost
CPU only, when called; nothing a frame does changes. A world matrix call is one palette's work: it allocates scratch for
every node, samples (a pose: blends every sample) and composes every node's world matrix, then copies out one node's or
all of them. For several nodes, one `_world_matrices` call; once at load for v2's leg heights.

#### Checks
On this branch (Windows 10, Vulkan, RTX 3070 Ti): `tools/check.ps1` **82 of 82** (`release/0.30.0`'s 81 and the CPU
test), 130 shaders with SPIR-V and MSL, the public headers C11 and C++17 with `/W4 /WX`; `swift build` complete (0
warnings). clang 19.1.5 (Swift 6.2.3's) with `-Wall -Wextra -Wpedantic -Werror`: `btbh_gpu_model.c`, `btbh_gpu_scene.c`
(but for its `__forceinline`, an extension clang flags when it targets Windows, as before) and the tests clean, the
public header as C11 and C++17 clean.
The CPU test, **7,848 checks**, on the eight fixtures with clips (the rig, `animation-samplers.gltf` with its two nodes
with a matrix, one under a rotated parent scaled by 2, `idle-clip.gltf`):
- **rest:** every node's rest transform is cgltf's reading of the node to the bit; its local matrix
  (`cgltf_node_transform_local`) and its world matrix at rest (`cgltf_node_transform_world`) within 1e-5 (largest
  difference 1.8e-7: cgltf composes in another order and doesn't normalise a rotation), and its parent's world matrix
  times its local matrix to the bit (the library's arithmetic, copied into the test); the time unread at rest (NaN and
  -inf give the same bits). The rig's leg heights: the shins at 0.45, the thighs at 0.9, 0.2 to each side;
- **a clip at a time:** every clip at seven times (before, on and past its keys): 602 world matrices, and for 133
  palettes each joint's node's world matrix times its inverse bind is the palette's matrix to the bit; the 21 refused
  clip and time pairs (`animation-samplers.gltf`'s three clips the library can't sample) are refused at every node and
  give no palette; a pose of that one sample gives the same world matrices to the bit;
- **poses:** 50 palettes of plain blends (one to four samples over every clip, a weight of 0 among them) and 24 of
  layered ones on the rig (the upper and a half mask, the dig at 1e-6 to 1.5, two masks, no base) are their world
  matrices times the inverse binds to the bit, and `btbh_gpu_animation_pose_sample_local_transforms` composed with the
  library's arithmetic gives those world matrices to the bit (a node with a matrix taking it unless a sample's clip
  animates it); 25 plain poses with a clip the library can't sample are refused alike by the three calls. Under a dig
  on the upper mask, the root, pelvis and legs are the walk's world matrices to the bit; setting that mask to 0 at
  every node brings the chest back to the walk's (the next call reads the mask as set);
- **all nodes at once:** 382 calls of `_world_matrices` (at rest, every clip and time, every pose above), each every
  node's `_node_world_matrix` to the bit, or refused alike with its output untouched (one matrix past the nodes never
  written);
- **names:** the 18 clips' names are cgltf's, `idle-clip.gltf`'s unnamed clip `NULL`, past the clips `NULL`, the same
  pointer each call; v2's way to its leg heights on `idle-clip.gltf`: the clip named Idle found, its first pose's foot
  at 0.5 high, where the rest pose (lying on its back) puts it at 0.2;
- **refusals:** 71 checks, each output untouched; a refused `set_samples` (a negative weight, no samples) keeps the
  pose's world matrices; the hooks refuse as they did;
- **the hooks, a record:** `Tests/btbh_gpu_animation_hook_hash.h` hashes their outputs (palettes, local transforms and
  results: plain blends of one to four samples on the seven first fixtures, refused clips and skins included, 24
  layered blends on the rig, and refused calls; 185 calls). With MSVC 19.44 on x64, `/O2 /MD`, it is
  `0x921a5b2823baf6d4` on this branch and on 0.30.0's `btbh_gpu_model.c` (`d6e88048`, compiled with the build's flags
  and linked beside this branch's library). The test prints it beside that record and doesn't gate on it: the shortest
  slerp's `acosf` and `sinf` come from the C runtime, and the UCRT's debug build rounds them differently from its
  release build (the review measured `0x0038ce2792e48925` with `/MDd`, on both commits: 1 to 80 ULP in 10 floats), as
  another Windows or CPU may. The palettes' bits are pinned by world x inverse bind = palette above. The hooks'
  signatures are checked against the header's at compile time.

Not run here: the Mac (`check.sh`, Metal), the phone, v2.

#### v2: to adopt it (ADOPT)
1. **Pin and bindings:** `renderer.pin` to the release; regenerate for `btbh_gpu_animation_library_animation_name`,
   the five queries, `BTBH_GPU_ANIMATION_REST`, `BTBH_GPU_HAS_ANIMATION_SKELETON_TRANSFORMS` and the two hooks (which
   return `uint8_t`: `u8` in Rust, 1 or 0). No struct changed, no shader.
2. **Drop v2's own declarations** of `btbh_gpu_animation_pose_sample_skin` and
   `btbh_gpu_animation_pose_sample_local_transforms` in its tests (they say `bool`) and use the bindings', comparing the
   result with `!= 0`.
3. **Leg heights without re-reading the glTF,** in the same pose as today (`pose_mask.rs`'s `probe_heights`, the idle
   clip at time 0, since a bind pose such as the mecha's lies on its back): once a library is loaded, find the idle
   clip by name (`btbh_gpu_animation_library_animation_name` over the clips, `report.animation_count` of them, with
   v2's own name rule), then call `btbh_gpu_animation_library_world_matrices(library, idle, 0.0f, m, node_count)` once
   and read each leg node's `m[node * 16 + 13]`, its height in the model's space (`[12..14]` its position). Only when a
   kaiju has no idle clip, pass `BTBH_GPU_ANIMATION_REST` (the file's node transforms). The leg nodes as today, by
   `node_count`, `node_name`, `node_parent`, and `skin_joint_node` for joints. Then drop the glTF read. The matrices are
   the palettes' own (cgltf's `cgltf_node_transform_world` within 1e-5 at rest: the node hierarchy only, without the
   skinned mesh node's transform, which glTF ignores for skinned vertices); apply the instance's transform as v2 does
   today. For heights in motion, `btbh_gpu_animation_pose_world_matrices` on the kaiju's pose.
4. **Check:** the masks built from the new heights are the ones v2 builds today (the same weight at every node of the
   kaiju and the army; the mecha's from its idle clip, not its bind pose), and v2's tests pass with the header's
   declarations.

### 0.30.0: pose layers (RFC 0027)

On `feature/0.30.0-pose-layers` (from master `0ff9583b`, v0.28.0, and RFC 0027's draft, `9066428e`), for Be The Bullet
Hell v2's owner ("when we dig and move, the legs mostly stand still"): masks by node on a pose and a layer over the
base, so a kaiju's legs walk while its body digs. Additive: five skeleton queries and one made public, two pose calls, a
capacity and a `HAS_` macro. No struct changed, no shader, nothing on the GPU; a pose that names no mask blends to the
bit as 0.28.0 (proofs below).

Why: v2's `KaijuAnimator` eases five channels (moving, three digs, hurt) and blends their clips with
`btbh_gpu_animation_pose_set_samples`, whose weights are normalised over the whole skeleton. While a kaiju digs, the dig
goes to 1 and the gait to 0 even when it moves: the legs play the dig clip, whose feet are planted.

#### Added
- **`BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY`** (8): a pose keeps masks 1 to 7; mask 0 is every node at 1 and can't be
  set.
- **`btbh_gpu_animation_pose_set_mask(pose, mask_id, node_weights, node_count)`:** a weight in [0, 1] for each of the
  library's nodes (by the glTF's node index; `node_count` the library's), copied onto the pose. `NULL` weights clear the
  mask. Refused (0, the mask as it was): a `NULL` pose, id 0 or 8 and up, another count than the library's, a weight
  that isn't finite or lies outside [0, 1].
- **`btbh_gpu_animation_pose_set_layered_samples(pose, indices, times, weights, mask_ids, sample_count)`:**
  `set_samples` with a mask id a sample (`NULL` ids: every sample on mask 0). Refuses what `set_samples` refuses, and an
  id of 8 or more or one the pose has no mask for; a refused call leaves the samples as they were.
- **The blend at node n** (RFC 0027's "The blend at a node"):
  - **the base:** mask 0's samples, each by its weight over theirs, blended as today; with none, or their weights
    summing to 0, every sample by its weight over all of them (the whole list, the masks ignored: no node falls back to
    its rest pose). **The base never fades:** normalised among its own samples, it poses the whole body at full
    strength at any weight above 0, and jumps to that fallback in the step its sum reaches 0 (or its last sample is
    dropped). A host keeps the base's weights summing above 0 while a layer plays; the fallback is for a host that sends
    only masked samples. (Measured on the rig: `[Walk w on mask 0, Dig 0.6 on the upper mask]` with `w` eased from 1
    to 0 is flat to the bit, then the step into `w = 0` moves the palette by 2.38.) ADOPT 4 gives v2 a composition
    that keeps it;
  - **the layer:** each masked sample weighs `w * mask[n]` there, `L` their sum; the layer blends them by
    `w * mask[n] / L`, in the samples' order and as the base blends (translations and scales summed, the rotation by
    the running shortest slerp);
  - **the node** moves from the base toward the layer by `min(1, L)`: translations and scales linearly, the rotation by
    `btbh_gpu_animation_slerp_shortest`. Where `L` is 0 it keeps the base's bits; where `L` is 1 or more it takes the
    layer's transform outright (not a slerp at 1).
  - So a masked sample's weight is a strength, not a share: a dig at 0.4 on the upper mask moves the upper body 0.4 of
    the way from the gait to the dig, and fades out with v2's ease. The animated nodes a skin reads are the base's
    samples' at every node and a masked sample's where the layer reaches (`L` above 0), so a node the layer doesn't
    reach is the base's, its mark included. (A mark matters only at a node with a matrix that a clip animates, which
    glTF forbids; `animation-samplers.gltf`'s arm is one.)
    One sample poses as its clip whatever its mask, under its library's, clip's and time's palette key, as before.
- **The skeleton queries:** `btbh_gpu_animation_library_node_count`, `_node_name` (the glTF's, `NULL` without one),
  `_node_parent` (-1 for a root), `_skin_count`, `_skin_joint_count` (internal until now, its definition unchanged) and
  `_skin_joint_node` (-1 past the counts). A `NULL` library gives 0, `NULL` or -1. Node indices are the file's, so the
  same in the model loaded from it.
- **`BTBH_GPU_HAS_ANIMATION_POSE_LAYERS`.**
- **Tests:** `btbh_gpu_animation_layers_test` (CPU; ctest, so in `check.ps1` and `check.sh`) and its fixture
  `Tests/Fixtures/layered-rig.gltf` (12.5 KB: a root, a pelvis with two legs of two joints, a spine and chest with two
  arms and a head, one triangle a joint; Walk and Dig rotate every joint by 35 to 90 degrees about other axes and move
  the root, the pelvis, the chest's and head's scales; Wave moves two joints; the skin's joints in another order than
  the nodes; the mesh node unnamed), written by `Tests/Fixtures/layered-rig.py`; and
  `Tests/Fixtures/layered-rig-negated-dig.gltf`, the same rig with each of Dig's rotation keys written as `-q`
  (`layered-rig.py --negate-dig`), so Walk and Dig's rotations meet at a dot product below 0 and the blends take the
  shortest slerp's flip.

#### Changed
- **`btbh_gpu_animation_pose_set_samples`** is `set_layered_samples` with `NULL` ids: the same checks, the same arrays
  kept. **`btbh_gpu_animation_pose_sample_skin`** runs the layered blend only for a pose with a masked sample and two or
  more samples; every other pose runs 0.28.0's `btbh_gpu_animation_library_sample_skin_blended`, unchanged.
- **The pose's serial** (its blends' key in the kept palettes) also moves when its samples' mask ids change, and when a
  mask its samples name changes its bits or is cleared. It stays when a mask is set to the same bits, when a mask no
  sample names changes, and between `NULL` ids and every id 0 (one blend).
- `btbh_gpu_animation_pose_destroy` frees the masks. `btbh_gpu_animation_library_skin_joint_count` left
  `btbh_gpu_internal.h` for the public header. Internal, for the tests:
  `btbh_gpu_animation_pose_sample_local_transforms` (a pose's blended local transforms, through the layered code).

#### Decisions where the RFC left room
- **A cleared mask that the samples still name** is 0 at every node: its samples leave the layer (they stay in a base
  of the whole list). Clearing it moves the serial when they name it, since the palette changes.
- **Every id 0 is kept as no ids,** so such a pose is `set_samples`'s to the bit, its serial included.
- **`set_mask` with `NULL` weights** doesn't read `node_count`; clearing an unset mask returns 1 and changes nothing. A
  count of 0 is refused (no library without nodes has a skin).
- **"The same bits"** is compared on the bits: -0 for +0 is a change and moves the serial.

#### Identity
- **Code:** a pose without a masked sample, or of one sample, runs 0.28.0's blend unchanged (above); the layered path
  is a function of its own.
- **The CPU test:** `set_samples`, `set_layered_samples` with `NULL` ids and with every id 0, and the last again after
  setting masks 1 to 7 that no sample names: 384 palettes bit for bit for blends of one to eight samples (a weight of 0
  among them) on the seven fixtures with clips, the same keys, the serial still; a pose of one sample is the library's
  palette. Those poses name no mask, so they run the plain blend: they pin the calls' routing.
- **Each palette compared is made:** every call in a comparison returns 1. `animation-samplers.gltf` refuses three of
  its eight clips and two of its four skins, so its blends use only the five clips and two skins it samples; the
  refusals are checked apart: 36 refused calls, set_samples, `NULL` ids, every id 0, no base and a base with a sample on
  a mask of 0 (both ways round) refusing alike, for a refused clip on every skin and for each refused skin.
- **Through the layered code** (a masked sample in a blend of two or more), with a mask of 0 at every node: every sample
  on it (no base, so the whole list; two to eight samples) is `set_samples`'s palette of the list, and one to eight
  samples on mask 0 with one more on it (in the middle of the list) is `set_samples`'s palette of the one to eight: 120
  palettes bit for bit on the seven fixtures. On the rig, a mask of 0 everywhere under a dig is the gait's palette to
  the bit, and the joints below the upper mask's seam (the node and its ancestors at 0) are the base's to the bit. On
  `animation-samplers.gltf`, a sample on mask 0 with the "step" clip on a mask of 0 is the first's palette to the bit
  though only "step" animates the arm, a node with a matrix (the mark rule above); with the mask at 1 on the arm, it
  differs.
- The renderer's 20-run identity check draws no layered pose; nothing it draws changes.

#### Cost
CPU only, in the palette sampling a present does once a skin each time a blended pose's serial moves: a layered blend
samples each clip once (as today), adds a pass over the nodes for the layer's samples, one for `L`, and a slerp at each
node where `0 < L < 1`; the layer's samples are summed only where `L` is above 0. Its scratch holds 12 floats a node
more (65 instead of 53). The CPU test's record on this desktop (layered-rig, 12 nodes, four samples, the palette of 11
joints, best of 10 rounds of 4,000, the two interleaved): plain 1.79 to 1.88 us, layered (two on mask 0, two on the
upper mask) 1.63 us over three runs. Layered is a little faster here because the upper mask reaches 5 of the 12 nodes,
so its two samples are summed at 5 nodes, not 12; a mask over most of a body costs the passes and slerps above. For a
kaiju of about 150 joints that is microseconds a frame.

#### Checks
On this branch (Windows 10, Vulkan, RTX 3070 Ti): `tools/check.ps1` **80 of 80** (0.28.0's 79 and the CPU test), 127
shaders with SPIR-V and MSL, the public headers C11 and C++17 with `/W4 /WX`; `swift build` complete (0 warnings).
The CPU test, **12,391 checks**:
- identity, plain and through the layered code (above);
- the rules: a mask of 1 at strength 1 is the layer's transform to the bit, a mask of 0 the base's; strength 0.5 at
  every node gives translations and scales `base + (layer - base) * 0.5` and rotations
  `slerp_shortest(base, layer, 0.5)` to the bit, every animated node through the slerp's sine branch; the upper mask's
  seam the same at the spine;
- the dig's weight eased from 1 to 0 in 256 steps: the largest palette step 0.0128 of a range 1.92, at 0 the base's
  bits, at 1e-6 within 2.4e-6 of the base and not its bits;
- the cap: strength 1.5 is the layer outright, 0.75 at the seam; two masked samples summing to 1.5 are their own blend's
  palette to the bit;
- no base: the whole list's blend, its bits where the mask is 0, no node at rest; the same with mask 0's weight at 0;
  one masked sample is the library's palette and key;
- the base rule: `[Walk w on mask 0, Dig 0.6 on the upper mask]` with `w` eased from 1 to 0 in 256 steps is flat to the
  bit, then the step into `w = 0` moves the palette by 2.38 (to the whole list's blend: its bits below the seam, within
  1e-5 above it), and 2.38 too with the walk dropped; ADOPT 4's composition with every channel eased linearly through
  nine states, 256 steps each (the gait channel to 0 while digging and moving among them): the largest palette step
  0.0220, under the bound of the dig's own ease, 4 x 1.92 / 256 = 0.0300;
- the hemisphere: `layered-rig-negated-dig.gltf`'s Dig at 0.7 is the first rig's with every rotation negated (by value;
  a 0's sign may differ) and meets Walk at a dot product below 0 at every animated node, where the first rig's is above
  0. Its palettes are the first rig's to the bit: the plain blend of the two, the dig over the gait on the upper and the
  half masks at strengths 1e-6, 0.25, 0.5, 0.999, 1 and 1.5, and three masked samples with no base (the dig in the
  middle, then first);
- 36 refused calls, each leaving the samples or the mask as they were (the palette and the serial the same, the old
  bits set again moving nothing);
- the serial stays for the same samples, the same mask bits, an unnamed mask set or cleared; it moves for a named mask's
  bits (-0 for +0 too), the ids, `NULL` ids after masked ones, clearing a named mask and setting it back;
- the queries against cgltf's reading of the seven fixtures (names, parents, skins, joints, past the counts) and the
  rig's own.

clang 19.1.5 (Swift 6.2.3's) with `-Wall -Wextra -Wpedantic -Werror`: `btbh_gpu_model.c` and the test clean, the
public header as C++17 clean. Not run here: the Mac (`check.sh`, Metal), the phone, v2.

#### v2: to adopt it (ADOPT)
1. **Pin and bindings:** `renderer.pin` to the release; regenerate for `btbh_gpu_animation_pose_set_mask`,
   `btbh_gpu_animation_pose_set_layered_samples`, the six skeleton queries, `BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY` and
   `BTBH_GPU_HAS_ANIMATION_POSE_LAYERS`. No struct changed, no shader.
2. **The upper mask** (`v2-platform/src/gpu.rs`, once a pose after `Gpu::own_pose`): from the skeleton queries
   (`node_count`, `node_parent`, `node_name`), 1 from the chest up (arms, head, jaw), 0 on the pelvis and legs, 0.5 on
   one or two joints at the seam (the lower spine); names for odd rigs (the centipede, the crab). Map skin joints to
   nodes with `skin_joint_node`. `set_mask(pose, 1, weights, node_count)`; a legs mask isn't needed (the base is the
   whole body).
3. **`Animations::blend`** (`v2-platform/src/gpu.rs`): take a mask id a sample and call `set_layered_samples`; with
   none, keep `set_samples` (the same palettes either way).
4. **`KaijuAnimator`** (`v2-render/src/bodies.rs`): with the eased channels `w0` (the gait), `d_i` (the digs, `d` their
   sum), `h` (the hurt) and moving `m`, send
   - **on mask 0 (the base):** the gait clips at `w0 + (d + h) * m`, each dig at `d_i * (1 - m)`, the hurt at
     `h * (1 - m)`;
   - **on the upper mask (the layer):** each dig at `d_i * m`, the hurt at `h * m`, not renormalised against the gait
     (a weight is the upper body's strength toward that clip; strengths summing past 1 are capped).

   Moving, the legs walk and the upper body digs at the dig's strength; standing, the dig plays on the whole body as
   today; `m` crosses between the two. **Keep the base's weights summing above 0 while a layer plays:** the base is
   normalised among its own samples, so it never fades, and a base whose sum reaches 0 (or whose last sample is
   dropped) jumps to the whole-list fallback in one step. This composition's base sums to `w0 + d + h`, so it never
   empties, even with the gait channel at 0 while a dig plays. The fallback is for a host that sends only masked
   samples.
5. **Check:** the kaiju and the army with the masks off, and with the masks set but every sample on mask 0: the same
   captures as before. Then the owner's case: a kaiju digging while it moves walks with its legs, and the dig eases in
   and out over `BLEND_TAU` with no snap.

### 0.30.0: glTF flat normals for a primitive without NORMAL

On `feature/0.30.0-gltf-flat-normals` (from master `0ff9583b`, v0.28.0; not on 0.29.0's candidate). glTF 2.0 (3.7.2.1,
Meshes): "When normals are not specified, client implementations MUST calculate flat normals and the provided tangents
(if present) MUST be ignored." The loader gave every vertex of such a primitive the normal (0, 1, 0), so each face was
lit as if it looked straight up (seen from behind, straight down), and it kept the primitive's `TANGENT`. No function,
struct or shader changed (the header's comments did). A primitive with `NORMAL` loads to the byte as before, except
under three kinds of node, all from the normal matrix's fix (below): one that mirrors scaled about 0.005 or less each
way (its normals pointed inward, now outward), one that doesn't mirror scaled about 0.0003 or less (its normals were
the scale squared long, now unit: the same pixels, as the shader normalises them, except where they were below its
1e-30 cutoff, which made them (0, 0, 1), now right), and one whose determinant overflows (scaled past about 7e12: its
normals were zero, now right). A frame without such a node or a glTF primitive lacking `NORMAL` draws as 0.28.0.

#### What changes

- **Flat normals** (`btbh_gpu_model.c`): each triangle of a triangle primitive without `NORMAL` takes, on its three
  vertices, the unit normal round which its corners turn counter-clockwise in the file (glTF's front face, so outward),
  computed in the file's space before 0.28.0's reversal and then put through the node's normal matrix as a file's
  `NORMAL` is (the identity for a skinned primitive; a mirroring node's turns it with the mirror). So it is outward for
  the renderer's clockwise front. A triangle without area, or with a corner not finite, keeps the loader's default:
  (0, 1, 0) through the node's normal matrix (and +x through its transform).
- **Split vertices:** an indexed primitive is expanded to one vertex a corner, each with its source vertex's uv, colour,
  joints and weights, and its indices become 0, 1, 2, ... (after a sparse accessor's fixup; reversed in threes as
  before). An index-less primitive has three vertices a triangle already and keeps its count.
  `btbh_gpu_model_mesh_info` gives the new vertex count (the index count is the file's);
  `btbh_gpu_model_mesh_copy_positions` and `btbh_gpu_model_mesh_copy_indices` give the vertices and indices drawn, each
  triangle clockwise round its outward normal as before. The model's bounds and each primitive's joint boxes (0.27.0's
  TAAU moving bodies) still come from the file's vertices. Memory: 96 bytes a corner, about six times a closed mesh's
  shared vertices; a primitive of more than 44,739,242 corners (a vertex range past 4 GiB) fails the load.
- **Tangents:** without `NORMAL` the file's `TANGENT` is ignored. Each triangle takes the tangent its uvs give
  (`TEXCOORD_0`), what MikkTSpace (glTF's SHOULD) gives a triangle whose vertices are its own: the direction in which u
  grows across it, perpendicular to its normal, w so that the bitangent, cross(normal, tangent) times w, points up the
  image (v shrinking: glTF's uvs run down an image and its normal textures' +Y is up). So a normal map's bumps follow
  the uvs. Where the uvs have no area (or the primitive has none), the loader's default tangent (+x, w 1) made
  perpendicular to the normal (+z where the normal lies within about 26 degrees of the x axis). Either goes through the
  node's transform as a `TANGENT` does. (A primitive with `NORMAL` and without `TANGENT` still takes +x, as before.)
- **A small mirroring node** (a fix for every glTF primitive, with `NORMAL` or without; the bug was older): where a
  node's transform has a determinant of at most `FLT_EPSILON` (scaled about 0.005 or less each way, a part in
  millimetres), the normal matrix took the cofactors as they are, which dropped the determinant's sign: under such a
  node that mirrors, the normals pointed inward (the triangles weren't reversed, as for any mirroring node). It now
  scales the cofactors by a power of two with the determinant's sign, so they turn with the mirror; the power of two
  leaves the normalised normals of a small node that doesn't mirror to the byte as before, and a tiny one's (0.0003
  and less) now normalise. A determinant that overflows to infinity (a node scaled past about 7e12) took 1/inf, a
  normal matrix of zeros; it now takes the same power of two, so its normals are right. Cofactors not finite give the
  identity.
- **Errors:** a primitive without `NORMAL` past the corner limit, or whose expansion finds no memory, fails the load
  with a message naming it (`glTF mesh 0 "name" primitive 0 has no NORMAL and ... corners`); before, the report kept a
  stale message.
- **The header:** `BTBHGPUModelMeshInfo`, `btbh_gpu_window_model_load` and the mesh copies say that a primitive without
  `NORMAL` gives a vertex a corner (a host that welds by index gets three vertices a triangle).
- **Unchanged:** primitives with `NORMAL`, custom meshes, and the Assimp path (its `aiProcess_GenSmoothNormals` already
  makes normals where a file has none: smooth ones, for the formats it loads and for a glTF cgltf can't parse).

#### What it does to a host's pictures

Only glTF primitives without `NORMAL` change: each face is lit by its own normal, as a glTF viewer lights it.
- **Be The Bullet Hell v2:** none of its 1,779 glTF and GLB files (`v2/assets`, `customModels`, `out`, `unityModels`,
  `tools`; each file's JSON read, nothing changed) has a drawn triangle primitive without `NORMAL`: no picture changes,
  nothing to adopt. (The 15 files without it in that repository are test models under `City Generator
  (r3d)/Vendor/BTBHRenderer`, an old vendored copy of this renderer.)
- **CHIMERA:** none of its 375 (`assets-cache/models`, `art/decor`): no picture changes.

#### Checks

On this PC (Windows, Vulkan, RTX 3070 Ti):
- **`check.ps1` 79/79** (the glTF winding smoke carries the new checks; 127 shaders, SPIR-V and MSL present).
- **The glTF winding smoke** (`Tests/Fixtures/flat-cube*.gltf`): four cubes without `NORMAL`, their triangles
  `winding-cube.gltf`'s: `flat-cube.gltf` (8 corners shared by 36 indices, a uv each, a `TANGENT` along +y to ignore),
  index-less, under a mirroring node with sparse positions and indices (the base data wrong where the sparse values
  right it), and skinned on two joints with its node mirrored (glTF ignores it). Each draws what its twin with the
  normals given draws, under the three sun filters and the three culls: 36 comparisons, 0 px each (and so the clockwise
  reference within its twin's bounds). Read back from the GPU: 36 vertices, three a triangle, each with its face's
  outward normal and the triangle clockwise round it, a unit tangent at right angles to it (glTF's from the uvs where
  they have area, else the default; w turned under the mirror), the uv, joints and weights of the corner it came from;
  the bounds and joint boxes the shared corners'. The 7 primitives with `NORMAL` (`winding-cube*.gltf`,
  `skinned-quad.gltf`, `skinned-two-part.gltf`), their vertices and indices on the GPU, hash to what 0.28.0's loader
  made (recorded with this smoke on master's loader, where the flat checks fail: 8 vertices).
- **Review 1** (an independent review: no blocker; one should-fix, five nits, all fixed). The smoke's new checks:
  - **S1, inward normals under a small mirroring node:** `winding-cube-small-mirror.gltf` (with `NORMAL`) and
    `flat-cube-small-mirror.gltf` (without), the cube 1000 times as large under a node scaled (-0.001, 0.001, 0.001)
    (a determinant of -1e-9), draw the cube under the mirror scaled 1 to the byte, under every filter and cull (18
    comparisons, 0 px). With the old normal matrix the flat one's +x face reads back (1, 0, 0), inward, and the smoke
    fails.
  - **The tangents along the uvs:** `flat-cube-uv.gltf` (no `NORMAL`; each face's uvs a quarter turn on from the last,
    two faces mirrored in u) takes, triangle by triangle, the `TANGENT` its twin `winding-cube-uv.gltf` gives as glTF
    has it, to the byte (all 12 differ from the default frame). Drawn with a normal map of ridges along v leaning up
    the image, culled back and none, it draws the twin to the byte; the ridges move 10,228 px (up to 37 levels) from
    the cube drawn without them.
  - **A transform that isn't its own inverse transpose** (`flat-transformed.gltf`: scaled (1.5, 0.6, 1) after a turn
    of 30 degrees about y and 20 about x): the cube without `NORMAL` and with it, every normal perpendicular to its
    baked face within 1.6e-7 (a normal through the transform itself would lean off it), outward, the flat one the
    given one's to the byte. Two triangles without area (collinear corners, a repeated corner) keep (0, 1, 0) and +x
    through the transforms (the given cube's top's to the byte), nothing not finite.
  - **A palette that isn't its own inverse transpose** (`cube-pose.gltf`, an animation library: scale (1.6, 0.7, 1)
    after a turn of -35 degrees about y): `flat-cube-skinned.gltf` skinned by it draws its twin to the byte and the
    cube posed on the CPU (each face's normal from its posed corners) to the byte (bounds 64 px, 2 levels); that cube
    with its normals through the palette itself is 8,694 px over 8 levels off.
  - **The corner limit** (`flat-corner-limit.gltf`: 44,739,243 indices without a buffer view on a triangle without
    `NORMAL`): the load fails with `glTF mesh 0 "limit" primitive 0 has no NORMAL and 44739243 corners: ...`.
  - The header's notes (N2), the errors (N4) and the default's wording (N6) as above.
  - After the fixes: `check.ps1` 79/79; the 7 hashes as 0.28.0's; identity as below, its 421 images each the same as
    before the review (0 px between the two runs, plain and runs verified); the Swift suite as below.
- **Review 2** (a delta review of review 1's fixes: clean; two nits, both fixed):
  - **The summary** above now names every node whose bytes change with `NORMAL` (a non-mirroring node scaled 0.0003 or
    less, a determinant that overflows) as well as the small mirror.
  - **The uv tangents through a node:** `flat-cube-uv-nodes.gltf` and its twin `winding-cube-uv-nodes.gltf`, the uv cube
    under a mirroring node (scaled (-0.6, 0.6, 0.6)) and under a non-uniform scale (0.9, 0.36, 0.6) after
    `flat-transformed.gltf`'s turn: each flat primitive's normals and tangents are the twin's to the byte (under the
    mirror each w the plain uv cube's turned, under the stretched turn kept), and drawn with the ridges, culled back
    and none, it draws the twin to the byte (the ridges move 9,738 px, up to 54 levels).
  - After the fixes: the winding smoke passes; `check.ps1` 79/79.
- **Identity** against the 0.28.0 build's images (`btbh-wt-0280-base`; this tree before the change matched them, 0 px
  in 421 images in the four modes), the four modes (plain, shared meshes, no runs, runs verified) and the same through
  `present_views`: 412 of 421 images 0 px different in every run, 0 run-verify mismatches. The 9 that differ are the
  runs smoke's, the same 384 px in every run: it draws `instanced-transformed-default-material.gltf`, a triangle
  (0, 0, 0), (1, 0, 0), (0, 1, 1) without `NORMAL` in two primitives, double-sided.
  - `runs-unshadowed`, `runs-sun`, `runs-sorted` (22 px each, at most 60 levels) and `runs-omni` (22 px, 115): the
    street's camera sees the triangle's back. Its flat normal is (0, -0.71, 0.71), which 0.28.0's rule turns toward the
    viewer, (0, 0.71, -0.71): it takes the sun (0.44 of it). The old (0, 1, 0) turned to (0, -1, 0) and took none. Its
    slivers are brighter: the changed pixels' mean red 130 before, 177-185 now.
  - `runs-cascades` (207 px, 8 levels): the slivers are faint under the radiance cascades; their low-resolution direct
    light and normal-weighted reconstruction spread the change into a faint halo.
  - `runs-waterfront-cascades-0` and `-1`, `runs-waterfront-rain-0` and `-1` (34, 6, 40 and 9 px; 86-97 levels): the
    same triangles at the waterfront, turned about y, wet, under the spot and the lamps: brighter (mean 89-104 before,
    106-145 now).
  - The same smoke with the fixture's flat normals written into it as `NORMAL` draws the new pictures to the byte (the
    nine, 0 px, plain and runs verified): the new pixels are what the triangle with its normal given draws.
  - After review 1 the same eight runs give the same DIFFERS list, and plain and runs verified are 0 px from the first
    branch's images in all 421 (no fixture the identity smokes draw has a node small enough for the normal matrix's
    fix, nor uvs on a primitive without `NORMAL`).
- **The Swift suite** (with the GPU tests): 309 tests, 2 skipped, 0 failures, as on this tree before the change; no
  expectation changed (the tests that draw `sparse-attributes-and-indices.gltf`, a triangle without `NORMAL`, pass).
  The same after review 1.
- **clang 19.1.5** `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`: `btbh_gpu_model.c` and the smoke
  clean (after review 1 too).
- Not run: macOS, Linux, v2 and CHIMERA themselves.

### 0.29.0: a heightfield anchor for volume fields (RFC 0019 phase 2)

On `feature/0.29.0-volume-height-anchor` (from master `0ff9583b`, v0.28.0), asked for by CHIMERA: an `ALONG_VIEW`
field can be read where the eye's ray meets the ground's heightfield instead of one plane. CHIMERA reads its fog of war
on the plane y = 0.35, which moves the sight edge about 4.0 m toward the camera on its terrain level 2 (0.15 m on level
0), and rewrites both field writes per camera on the CPU meanwhile (`fog_warp.rs`). New: one function, one field flag
bit and one `HAS_` macro; no struct changed. Shaders: 130 (three new, the anchor variants, with metallibs). A window
that never sets an anchor draws byte for byte as 0.28.0, and the 384 existing shader files compile to 0.28.0's bytes.
Design and alternatives: RFC 0019, "Phase 2: the heightfield anchor".

#### Added

- **`btbh_gpu_window_scene_set_volume_anchor(window, const BTBHGPUSceneHeightLift *anchor, report)`**: the window's
  volume anchor, RFC 0012's lift as a lifted batch takes it (a heightfield from `btbh_gpu_window_heightfield_create`,
  `world_to_uv`, `height_scale`, `height_offset`). Copied; the heightfield borrowed (destroying it clears the anchor);
  NULL or a NULL heightfield clears it. It stays across `btbh_gpu_window_scene_set_volumes` calls. Refused, keeping the
  anchor it had: a texture that isn't a heightfield or is another window's, and what the lift's own checks refuse
  (`KEEP_NORMALS` is taken and changes nothing).
- **`BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT`** (field flags bit 5, 32; refused without `ALONG_VIEW`): the field's plane
  y = `anchor_height` is lifted by the anchor, so the texture is read where the eye's ray first meets
  y = `anchor_height` + `height_scale` · h + `height_offset` (`anchor_height` 0 for a heightfield of world heights).
  Without an anchor set the field reads its plane, to the byte.
- **`BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR`.**
- **Three shaders:** `production_volume_froxel_anchor.comp`, `production_volume_froxel_global_cap_anchor.comp` and
  `production_volume_analytic_anchor.frag`, the froxel and analytic passes' sources with `BTBH_VOLUME_ANCHOR 1` and the
  new `production_volume_anchor.hlsli`. A frame with an anchored field (a density, `ALONG_VIEW`, the bit, an anchor set)
  runs them; every other frame runs what it ran. The prewarm makes them for the setting and anchor set when it runs.
- **The search:** within the part of each ray between the surface's lowest and highest heights (the heightfield's
  lowest and highest samples, kept at its creation), 16 even steps find the first one under the surface and 4 Illinois
  false-position steps refine the crossing: 21 bilinear reads of the heightfield a froxel (or an analytic pixel), the
  lift's own sampling. Two fields with the same `anchor_height` share one search. Off the heightfield its edges carry on
  (clamped); where the ray never meets the surface, the point's own x and z, as the plane's rule.
- **The CPU reference** (`btbh_gpu_volumes.h`): `btbh_volume_anchor_t`, `btbh_volume_anchor_field_point`,
  `btbh_volume_pack_anchor` and `btbh_volume_analytic_anchored`.
- **`btbh_gpu_volumes_bench`:** `BTBH_VOLUMES_BENCH_ANCHOR=[two][,lid][,pair]`.

#### Measured

This PC (RTX 3070 Ti, Vulkan), under the perf lock; `btbh_gpu_volumes_bench` with the full setting and
`BTBH_VOLUMES_BENCH_ANCHOR=two,lid,pair` (CHIMERA's two fields, both anchored, over a lid 31 units deep that nearly
every froxel reads; the "off" configurations draw the same volumes on their plane), 48 rounds, the renderer's cost log
(`volume_ms`, the volume group by itself; medians of 520 frames, off then on, ms):

| Setting | One view | Split |
| --- | --- | --- |
| `LOW`, the Deck preset (960 x 600 to 1280 x 800) | 0.228, 0.242 (+0.014) | 0.276, 0.282 (+0.006) |
| `MEDIUM`, 1440p (CHIMERA's High) | 0.357, 0.370 (+0.013) | 0.495, 0.496 (+0.001) |
| `HIGH`, 4K (CHIMERA's Ultra) | 0.729, 0.754 (+0.025) | 1.162, 1.186 (+0.025) |
| `ANALYTIC`, 1440p (every pixel searches) | 0.376, 0.480 (+0.104) | 0.364, 0.472 (+0.108) |

The grid pays about 0.01-0.03 ms; the whole frame (`gpu_ms`) moves within its noise. The bench's wall-clock pairs were
too noisy to use that hour (another job used the GPU in bursts outside the lock); a first `MEDIUM` cost-log run hit the
same bursts and was run again. CPU: the setter copies 40 bytes; a frame packs a 32-byte block; a heightfield's lowest
and highest samples are found once, at its creation.

#### Checks

On this PC (Windows, Vulkan, RTX 3070 Ti), with the core of `845497b8`:
- **`check.ps1` 80/80** (the new `btbh_gpu_volume_anchor_smoke`; 130 shaders, SPIR-V and MSL present).
- **The anchor smoke** (640 x 360, a terrain of two levels 2.5 units apart, CHIMERA's two fields): the sight edge
  against the CPU's projection of the line z = -2 on each level, worst over 228 columns on level 0 and 251 on level 2:
  `ANALYTIC` 0.06 and 0.09 px; `MEDIUM` 2.84 and 1.77 px (the grid's half froxel, 3.3 px, as the plane's on level 0);
  `MEDIUM` with the global cap the same. The same fields on the plane y = 0: level 0 the same, level 2 55.04 px lower,
  where the CPU puts it (55.62 px, 3 units nearer the camera). Two views (one over each level): 0.06 and 0.09 px at
  `ANALYTIC`, 2.84 and 1.77 at `MEDIUM`. Every `ANALYTIC` pixel against `btbh_volume_analytic_anchored`: 647,850 values,
  66 outside 1 % + 2e-3 (a thousandth allowed), worst 2.99 times it. The plane to the byte at `ANALYTIC` and
  `MEDIUM`: the bit without an anchor, an anchor no field takes, cleared, a lift without a heightfield, a destroyed
  heightfield: 0 px each (the anchor taken: 22,407 and 26,796 px). A flat heightfield reads the plane's picture (0
  values off by 0.01). The refusals; the prewarm (0 made after it at `ANALYTIC` and `MEDIUM`, one view and two; without
  it the log names the anchor variant); a shader directory without either variant fails a frame that needs it, naming
  it.
- **The volumes test:** the C search against fine steps, 2 µm (two levels, 200 rays) and 6 µm (a three-level envelope,
  400 rays), the plane's point from a flat heightfield within 1 µm (and at `anchor_height` -5e4, 5e4 and 1e5), the
  refusal of the bit without `ALONG_VIEW`.
- **Review 1** (an independent review: no blocker; one should-fix, five nits, all fixed):
  - **S1, the smoke couldn't tell a broken march from a right one** (its rays all met flat ground drawn as the
    heightfield). It now starts with a ridge in front of a valley: two steep ridges on a rolling floor (6,968 of 47,211
    sampled rays cross the surface more than once), drawn over a flat ground 2 units under it (every pixel's own point
    is off its crossing), two fields of smooth waves at anchor heights 0 and 0.75 (the second misses the first's
    search). Every `ANALYTIC` pixel against `btbh_volume_analytic_anchored`: 69 of 567,042 values outside 1 % + 2e-3;
    every `MEDIUM` froxel's extinction against the anchored read: 36 of 248,832; at most a thousandth each. The
    review's four broken copies of `production_volume_anchor.hlsli` now fail it at `ANALYTIC`: one step 118,933
    outliers, no refinement 56,542, the last crossing 98,857, no crossing 531,255 (the file restored byte for byte
    after, its SPIR-V as before). The edge tolerances follow the measures: a quarter pixel at `ANALYTIC` (0.06-0.09
    measured), half a froxel in the grid (3.4 px; 1.77-2.84 measured); level 0's edge on the anchor and on the plane
    agree to a twentieth of a pixel.
  - **N1:** the search's span also widens by a ten-thousandth of `anchor_height`, so a flat heightfield at any height
    keeps a span in float. Before it, the search lost its span from about 32,768 up (float's step there, 0.0039, past
    the 2 mm span) and read the point's own x, z; the volumes test's cases, -5e4, 5e4 and 1e5, all lie past it.
  - **N2-N5:** the anchor meets a lifted ground at its vertices and planar cells, not everywhere (the header, the RFC);
    ADOPT's prewarm line (CHIMERA calls no prewarm); `BY_HEIGHT`'s comment names `ANCHOR_LIFT`; the anchor variants'
    CMake regex escapes its dot as its neighbours do (`\\.`).
  - **After the fixes:** `check.ps1` 80/80; identity, plain and runs verified, 421 images each, 0 px different, 0
    run-verify mismatches; the 384 existing shader files still 0.28.0's bytes.
- **Review 2** (a delta review of review 1's fixes: no blocker; two should-fixes in the tests, two nits, all fixed):
  - **The C reference marches as the shader does**, so a fault in both would pass. The ridge now also checks the march
    against an independent one of 2,000 fine steps with no false position: field 0's anchored point lies within 1 cm
    of the first crossing on 46,848 of 47,211 sampled rays, field 1's on 46,901 (at least 99 % asserted; the rest pass
    over a crest thinner than a step). A last-crossing fault put in both the shader and the C copy passes the
    per-pixel check (4 outliers) and fails this one (40,273 and 40,331 of 47,211); both files restored byte for byte
    after.
  - **The plane's 0.58 px on level 2 was the measurement's:** three columns by the ramp have no contrast and took a
    noise crossing 54 px off. Columns with less than half their plateau's contrast are skipped; the plane's level-2
    edge is now measured per column where the CPU puts it and asserted as the rest: 0.16 px at `ANALYTIC`, 2.91 in
    the grid.
  - **The N1 cases** are -5e4, 5e4 and 1e5 (the old code lost its span from 32,768 up); "planar cell" for "flat
    cell".
- **Identity** against the 0.28.0 build's images (`btbh-wt-0280-base`), the four modes (plain, shared meshes, no runs,
  runs verified) and the same four through `present_views`: 421 images each, 0 px different, every DIFFERS list
  empty, 0 run-verify mismatches.
- **Shader bytes:** all 384 files (SPIR-V, MSL, reflection) of the 127 existing shaders match a 0.28.0 build's of this
  tree; nine files are new.
- **The volumes smoke** with `BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS` set to the 0.28.0 build's shaders: 0 px in its five
  frames and the five with `maximum_opacity` 0.25.
- **The Swift suite** (with the GPU tests): 309 tests, 2 skipped, 0 failures.
- **clang 19.1.5** (the Swift toolchain's) `-Wall -Wextra -Wpedantic -Werror`, natively and with `__APPLE__`: the core's
  two touched files, the anchor smoke, the volumes smoke and the bench clean; the volumes test natively.
- Not run: macOS, Linux, a Steam Deck, CHIMERA itself.

#### Known

- **On a general heightfield** a feature thinner than one of the 16 steps (a sixteenth of the ray's span between the
  lowest and highest heights) can be stepped over, and a later crossing taken. CHIMERA's sheet, never steeper than its
  lines of sight, has one crossing a ray.
- **The `IN_VOLUMES` variants at `QUALITY_ANALYTIC`** read an anchored field on its plane (no texture slot for the
  heightfield there); at `LOW` and up they take it from the grid, anchored.
- **In the grid** the edge is as sharp as a froxel, as before (within half a froxel of the CPU's projection in the
  smoke, the plane's too).
- **Run only on Windows (Vulkan, RTX 3070 Ti).** The Mac's part is below.

#### For the Mac (only it can check)

- **The three metallibs** (`tools/check.sh` builds and asks for them on Darwin, as every shader's): the froxel
  variant's MSL gives textures and samplers 0 to 6 and the records buffer 1, the analytic variant's 0 to 5; generated
  and read here, never compiled to a metallib. If one fails, an anchored frame on Metal fails naming it (the plane's
  frames don't need them): say so to the renderer.
- **`btbh_gpu_volume_anchor_smoke` on Metal:** the edges (Apple's bilinear filtering of the RGBA16F heightfield and the
  RGBA8 field: the per-pixel check allows 1 % and 2e-3, a thousandth of the values outside), the plane's frames to the
  byte, the prewarm (0 made), the missing-variant refusal.
- **`btbh_gpu_volumes_smoke` and the volumes test on Metal** (the shared shaders' bytes are unchanged; the C core's
  packing is).
- **The Swift suite on the Mac.**

#### CHIMERA: to adopt it (ADOPT)

- **Pin, bindings, shaders.** `renderer.pin` to the release (it is on v0.21.1). `crates/btbh-gpu-sys`'s bindgen
  allowlist (`btbh_gpu_.*`, `BTBHGPU.*`, `BTBH_GPU_.*`) takes `btbh_gpu_window_scene_set_volume_anchor`,
  `btbh_gpu_window_heightfield_create`, `BTBHGPUSceneHeightLift`, `BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT` (32) and
  `BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR` by itself; add the safe wrappers it wants (a heightfield handle, the anchor call,
  the flag in `chimera-platform`'s `gpu` re-exports). `tools/build_shaders.py` reads CMake's list, so it builds the
  three new files (`production_volume_froxel_anchor.comp`, `production_volume_froxel_global_cap_anchor.comp`,
  `production_volume_analytic_anchor.frag`), and their metallibs on the Mac.
- **The heightfield, once a map** (`chimera-render/src/fog.rs`, `Fog::new`, where the field's `Warp` is made): the
  warp's `sheet` is the surface it marches today (the sheet's heights `tops + LIFT`, a sample a texel of the field's
  texture with the warp's margin, and its collar down to `FRAME_Y` past the map). Give `Warp` a getter for it and make
  `btbh_gpu_window_heightfield_create(window, sheet, tw, th)` (`warp.size()`), kept with the field and destroyed with
  it (which clears the anchor).
- **The anchor** (in `chimera-platform/src/volumes.rs`, once when the field is made and again only if it is remade; it
  stays until changed, so not every frame): `btbh_gpu_window_scene_set_volume_anchor` with that heightfield,
  `world_to_uv` = `[1 / (rect[2] - rect[0]), 1 / (rect[3] - rect[1]), -rect[0] / (rect[2] - rect[0]),
  -rect[1] / (rect[3] - rect[1])]` (`rect` the fields' own from `fog.rs`, "a texel a vertex, its middle on the vertex":
  each sample then sits on its texel's middle), `height_scale` 1, `height_offset` 0. Clear it (NULL) when the map
  goes. CHIMERA calls no prewarm, so the first frame with an anchored field makes the variant it runs (one compute
  pipeline at `LOW` to `HIGH`: 1.6 ms here, in the lazy creation log). A prewarm makes the variants only for what is
  set when it runs: the anchor and an anchored field both.
- **The fields** (`chimera-render/src/fow.rs`, `Hymn::layers`): `flags | VOLUME_FIELD_ANCHOR_LIFT` on both the dusk
  and the deep dusk, and `anchor_height` 0 (the sheet holds world heights) instead of `plane` (`FRAME_Y`). Their two
  searches are one.
- **Drop the CPU remap** (`fog.rs`): no `warp.stale` / `remap` / `rewarp`. Each write goes to its texture as
  `Warp::put` lays the vertices' fog out (the same texels, `COPIED` past the edge, none further) without warping, and a
  camera move writes nothing. `Fog::along` (where the field takes the fog for what CHIMERA draws over it at one plan
  point) can keep `Warp::along` on the CPU, or follow the renderer's surface, which is now the same sheet.
- **A/B:** level 2 at normal and strategic zoom with the bit against today's warp: the sight edge on the same ground
  (the warp's own tolerance was about 0.1 m, `NEAR_ENOUGH`); `CHIMERA_FOG_LOG`'s write times lose the warp's share
  (the camera writes); the frame's GPU time per the cost above. With an older renderer (no
  `BTBH_GPU_SCENE_HAS_VOLUME_ANCHOR`) keep the warp.
- **Not affected:** `CHIMERA_VOLUMES=air` and `lit` (the sheet, not the field), and the qualities it uses (`LOW` to
  `HIGH`, the grid). At `QUALITY_ANALYTIC` an `IN_VOLUMES` batch reads the field on its plane (Known).

### 0.28.1: the stencil mask

The model pipelines bake the stencil's compare and write masks in (SDL takes them with the pipeline), and their slots
are keyed by the stencil's variant (off, writing a reference, kept where not equal) without the mask: a batch with the
stencil on and a mask other than its slot's pipeline's drew with that pipeline's mask, whichever batch made it first.
Every host draws with 0xff (v2, CHIMERA, Tyrian3D, the Swift layer's default), so none met it. Since 0.28.1 a batch with
the stencil on (anything but reference 0, `ALWAYS`, `KEEP`, `KEEP`, `REPLACE`) and a `stencil_mask` other than 0xff is
refused (`BTBH_GPU_INVALID_ARGUMENT`, "GPU scene batch N: stencil_mask: isn't 0xff with the stencil on ..."), by the
present and the prewarm; with the stencil off the mask isn't used and any value draws as before. The header documents
the field. A host that wants another mask asks for it (it would key the slots by the mask).

`btbh_gpu_scene_views_smoke` checks it on every backend: 0x3f with the stencil on refused, naming the field, no frame
left waiting; 0x3f with it off and 0xff writing it draw the default frame's pixels (0 px).

### 0.29.0: the cost log's GPU timings (no negative values)

On `feature/0.29.0-cost-log-timings` (from master `0ff9583b`, 0.28.0). The cost-log smoke
(`btbh_gpu_scene_prepass_smoke_cost_log`) once failed with another process's work on the GPU: a pass frame's `ao_ms`
or `ssr_ms` came out as exactly `-1.0000`, which its parser read as "not printed", and 190 of the run's 211 pass frame
lines held a time below 0.

- **The cause** (`btbh_gpu_scene.c`: `btbh_gpu_cost_step` and `btbh_gpu_cost_split` since 0.16.0, the pass frame line's
  `prepass_ms` since 0.20.0): a pass frame's step is its piece's submit-to-fence time less `floor_ms`, the median of
  three empty command buffers' submit-to-fence times at the frame's start. Neither is a GPU timestamp (SDL's GPU API has
  none): both are `SDL_GetTicksNS` readings round a fence wait, and each holds its own wait round the GPU's work (the
  submit, the GPU's scheduling, the fence's signal, the thread's wake). A step that costs less than that wait's spread
  reads below 0 about as often as above (0.16.0's note: "a hair below is possible"), and while another process's frames
  share the GPU the floor waits behind them (a median of 1.16-1.19 ms instead of 0.09) where a piece may not, so steps
  read down to -3.4 ms, many near -1. No other time in the log can go below 0: a split frame's groups, every `gpu_ms`,
  `floor_ms` and a render into a target's time are whole submit-to-fence times (a difference of a monotonic clock).
- **Measured before the fix** (RTX 3070 Ti, Vulkan; negative lines of the pass frame lines): the smoke's log on an idle
  GPU 158 of 211 (`output_ms` on 118, `fxaa_ms` 107, `composite_ms` 102, `prepass_ms` 60, `ao_ms` 34, `ssr_ms` 32,
  `bloom_ms` 31), the frame bench's (`BTBH_GPU_COST_PASSES=1`, 20 rounds) 23 of 42 (`output_ms`, `fsr1_rcas_ms`); with a
  second GPU job (the frame bench at 1920 x 1080, 6,000 draws, its warming at 60 ms, in a loop) 184, 172 and 185 of 211
  in three smoke runs and 35 of 42 in the bench's. The split and whole frames' lines: 0 negative in every run.
- **The fix:** a step one of whose pieces came back under the floor prints `n/a` instead of a number (its other pieces
  don't count either), and so does a pass frame's `prepass_ms` when its piece did. Every time printed is now a number at
  least 0 or `n/a`. (Every step is one piece a frame today, so a step's `n/a` is exactly where its time was negative;
  `prepass_ms` is also `n/a` on a pass frame that drew no prepass piece of its own.) Unchanged: the floor (still the
  median of three), the pieces, which frames are split or pass frames, every time that was at least 0 (the same number),
  the split frames', whole frames' and targets' lines, and every frame without the cost log.
- **After the fix**, the same runs: 0 negative lines. The smoke's log on an idle GPU has `n/a` on 113 and 143 of 211
  pass frame lines (two runs), the bench's on 16 of 42; with the second GPU job 187, 181 and 195 of 211 (the smoke
  passes all three) and 25 of 42.
- **The format** (for parsers): `n/a` appears only where 0.28.0 printed a negative number: on `BTBH_GPU_COST_PASSES`
  lines, as a step's `<step>_ms` or as `prepass_ms`. A line without it reads as before. `BTBH_GPU_COST` lines (the
  `split=1` groups v2's `tools/gpu_cost.py` reads: `shadow_ms`, `main_ms`, `ssao_ms`, `ssr_ms`, `transparent_ms`,
  `post_ms`, ...) and `BTBH_GPU_COST_TARGET` lines don't change. A parser of pass frame lines that converts every
  value with `float()` must take `n/a`; a pattern of `[\d.]+` (`tools/frame_bench_summary.py`, v2's `gpu_cost.py`,
  which read no pass lines) never matched the negative numbers either. For a median or a percentile over frames, rank
  `n/a` below every number, where the negative number stood: every percentile above the share of `n/a` stays what
  0.28.0's numbers gave. A mean can't use it. Expect `n/a` often for a step that costs about the floor's spread or less
  (the smoke's `output`, `fxaa` and `composite`, the bench's `output` and `fsr1_rcas`), on an idle GPU too, and on any
  step while the GPU is shared: the pass frames still want a quiet machine.
- **The smoke** (`btbh_gpu_scene_prepass_smoke`, its cost-log run) reads a field as absent, a number or `n/a` (no number
  means "missing" any more; it was -1) and checks every time on every frame and pass frame line: a finite number, at
  least 0 and at most the line's `gpu_ms` (but `floor_ms`), or `n/a` on a pass frame's line (not as `gpu_ms` or
  `floor_ms`). A negative, NaN, infinite or unreadable time fails, after it prints how many pass frame lines it read,
  how many held `n/a` and how many an impossible time, and the log stays beside the smoke. Its `ao_ms` and `ssr_ms`
  must be on every pass frame line, a number or `n/a`; `prepass_ms` on a flagged split frame a number above 0, on a
  flagged pass frame a number or `n/a`. Against 0.28.0's core it failed in all four runs (one idle, three shared).
- **Checks** (Windows, Vulkan, RTX 3070 Ti, on `49b8ce94`): `check.ps1` 79/79 (the cost-log smoke and the TAAU smoke's
  cost-log run among them), the Swift suite 309 tests (2 skipped, 0 failures); identity against 0.28.0's build, plain
  and with `BTBH_GPU_COST_LOG=1 BTBH_GPU_COST_PASSES=1`: 421 images, 19,113,856 px each, 0 px different.

## [0.28.0] — 2026-12-04

0.28.0: an FX card on the fast unlit pipeline for Be The Bullet Hell v2's effects style (RFC 0026), and two fixes its
Model Lab found: the glTF loader's winding (a glTF showed its inside under back-face culling) and the soft sun shadow's
receiver plane (stripes on a side grazing the sun). New: `BTBH_GPU_SCENE_SURFACE_FX_CARD` (13, the surfaces' count 14),
the post bit `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS` (64) and their `HAS_` macros; no struct changed. Shaders: 127 (eight
new, the FX card's, with metallibs). A frame without an FX card or glTF content and without the soft filter draws as
0.27.1; a glTF drawn with `CULL_BACK` shows its outside now, a static glTF drawn double-sided is lit from its right
side, and the soft filter's receiver plane changes a side grazing the sun.

The renderer's checks on the release (`87886c25`, on 0.27.1): on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 79/79 (the FX
card's smoke, its `_runs_verify` run and CPU test, the glTF winding smoke), the Swift suite 309 tests (2 skipped, 0
failures), and identity against 0.16.0's build in 20 runs (the four modes with and without `present_views`, the cost
log, SSR's half flag, uploads unbatched, the decode pool off, the patched SDL with the cache unset, cold and warm): each
exactly 437 px in the same 12 of 421 images (the glTF fixtures the winding fix relights and the receiver plane's 106
px), 0 run-verify mismatches. Each part had an independent review and delta reviews, all fixed before the release.

Be The Bullet Hell v2 adopted it (its branch `n59-renderer-028`) and ran the release's guards:
- The Mac (macOS, Metal, M4 Pro, Swift 6.4.2) on the candidate `87886c25`: `tools/check.sh` 79/79 in macOS's default
  `TMPDIR` (the TAAU smoke and its cost-log run skipped on Metal as on 0.27.1); the eight FX metallibs compile (7,675 to
  20,331 bytes); the FX card's smoke and its `_runs_verify` run pass on Metal, 105 checks each, 0 mismatches: the custom
  x and y infinities through the flat input (row +inf the last row, -inf row 0; a threshold of +inf draws nothing, -inf
  and NaN as 0), z and w's NaN and infinities as 0, the polar centre 0.29 levels from the CPU, the sRGB ramp at most
  0.94 levels off (tolerance 2.5), every comparison with the white fast unlit card 0 px, 0 pipelines made after the
  prewarm; the glTF winding smoke 0 px against the clockwise mesh under every filter (the mirrored cube culled front 1
  px, as on Vulkan); the Swift suite with GPU tests 309 tests, 0 failures, 1 skipped, with Swift 6.4's build system and
  with `--build-system native`.
- Windows (Vulkan, RTX 3070 Ti), v2 at `3c2a56e72` on the candidate (its branch `n59-renderer-028`): its 1,926 tests,
  its UI tour's 171 of 171; its 127 shaders, 107 of the 122 it shares with 0.27.1 byte for byte the same (the 15
  `production_model*.frag` carry the normal rule and the receiver plane). Its VFX style off against v2 on 0.27.1: the
  army drawn as boxes 0 px on the Deck preset and 1,659-20,679 px in the High scenes (19-1,457 of them over 8 levels, at
  most 132: the receiver plane on walls turned from the sun or grazing it); with the army every scene moves (the bodies'
  outsides, their shadows, the bloom and occlusion round them; the kaiju's pixels unchanged); v2 re-fit its body gain to
  0.27.1's brightness. The FX card against two cards a tail, `transparent_ms`: its 2,000-shot stress +0.016 ms at 4K
  High (bar 0.08) and +0.005 on the Deck preset (bar 0.03), a real fight +0.012 and -0.006; the prewarm makes the four
  full or the four lean FX pipelines, nothing made in a frame. No terminator bars on its smooth or low-poly bodies in
  High and Medium (the cocoon and five enemies close up): no sun-pass bit wanted.
- Xiaomi 12X (Android, Adreno 650; the lean tier, `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS` set), v2 at `3c2a56e72` with its
  VFX style on, 600 frames a run, `transparent_ms` normalised by `post_ms`, 90 % bootstrap: a real fight (lockstep) the
  lean FX card against two cards a tail +0.057 ms [+0.002, +0.123] (under v2's 0.1 ms phone bar), the full card against
  the lean -0.014; its 2,000-shot stress, past any fight, about +0.15 ms (0.4 % of a 39 ms GPU frame; the full card
  0.2-0.3 ms more there, so the lean cut is right). The prewarm makes the four lean FX pipelines (358 ms cold, 7 ms warm
  with the pipeline cache); nothing made after the first frame in any of 47 runs. Its bodies show their outsides on the
  phone too (v2 re-fits its body gain per tier).

### An FX card on the fast unlit pipeline

On `feature/0.28.0-fx-card` (from master `b5ad8d32`, 0.27.1 and a doc commit, with `rfc/0026-fx-card` merged), for Be
The Bullet Hell v2's effects style (its Request A): RFC 0026 as v2 accepted it on 2026-12-03. One surface variant, one
post bit and two `HAS_` macros are new; no struct grows (the batch keeps its 288 bytes, the post its 432); a host that
never draws variant 13 draws byte for byte as 0.27.1 and opens no new file (proofs below). Shaders: 8 new (127); the
fast unlit shader's source gained `#if BTBH_FX` parts, and the 119 existing shaders' outputs are 0.27.1's byte for byte.

Why: v2 builds its hits, statuses, zones, pads and shots today out of layers (a body card and a core card a shot for a
2-3 step ramp), erosion baked into four frames of noise (repeats in a crowd), flipbooks without a blend and scrolls on
the CPU. Request A asks for one card that does all of it, its palette as data (a texture row the balance pass edits),
every family in one texture and one batch, on the fast unlit shader it keeps its cards on for cost.

#### Added
- **`BTBH_GPU_SCENE_SURFACE_FX_CARD`** (13; `BTBH_GPU_SCENE_SURFACE_COUNT` 14) and `BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD`.
  An unlit see-through card (unlit 1 to 3, the transparent pass) drawn by `production_model_unlit_fx.frag`, wherever it
  draws (with or without the radiance cascades: it never takes their scene shader).
  - **Its texture:** r the shape, g an erosion noise, a the coverage (b unread). **Its ramp:** `orm_texture`, a row a
    palette, read at (r, row) at mip 0 through the renderer's clamped, linear sampler (the texture's own sampler and
    mips unused; sRGB decoded, linear as stored); `NULL` draws a grey ramp (r, r, r, 1).
  - **Colour** = ramp.rgb times the vertex's, instance's and material's colours; **alpha** = a times ramp.a times
    theirs, in the form the fast unlit shader's output takes for the blend (straight for `ALPHA` and `ADDITIVE` with
    transparency, the colour times the alpha for `PREMULTIPLIED_ALPHA` and `ADDITIVE` without, toward white for
    `MULTIPLIED`).
  - **The custom floats:** x the erosion threshold t (0 or less none, 1 or more nothing drawn), y the ramp's row
    (clamped; a fraction blends two rows), z the frame and its blend (to the nearest 1/4096; wrapped to the count; the
    last frame blends into frame 0), w the noise's offset ((w, frac(1.618 w)) texture widths; 0 none, and no noise tap
    on a batch without scroll or polar). They reach the FX files flat (the same at every vertex), so an infinity
    arrives as set: x a NaN as 0, +infinity as 1 or more (nothing drawn), -infinity as 0 or less (none); y a NaN row 0,
    +infinity the last row, -infinity row 0; z and w a NaN or an infinity 0.
  - **Erosion:** a fragment whose noise is below t is discarded; above it the card fades in over one pixel's change of
    the noise; within `surface_parameters0.y` of t its ramp coordinate walks to the hot end and its colour takes up to
    `surface_parameters0.z` (0 means 1).
  - **The flipbook:** one frame is `uv_scale`, the grid's corner `uv_offset`, frame k column k mod c and row k / c;
    `surface_parameters1.w` the columns and `surface_parameters0.w` the count (each 0: from `uv_scale`).
  - **The noise tap:** with `surface_parameters1.xy` (a scroll in texture widths a second, its offset frac(scroll x
    surface_time) worked out per batch in double), `surface_parameters1.z` 1 (the polar mapping on the frame's centre)
    or a custom w not 0, one more tap reads g over the whole texture at the card's own coordinate, with gradients from
    the frame coordinate's (through the polar mapping's chain rule: no seam).
  - **Refused** with `BTBH_GPU_INVALID_ARGUMENT`, by presents and prewarms, naming the batch and the field ("GPU scene
    batch N: surface_variant FX_CARD: ..."): lit, opaque, a `uv_scale` of 0 or less, a world detail with a texture, a
    table with `map_layers`, `INSTANCE_UV_RECT`, `INSTANCE_LIGHT_FACTOR`, `PARTICLE_SHADOW`, a band outside 0..1, a
    negative gain, a frame count or columns not a whole number 0..4096 (or from `uv_scale` not 1..4096), a polar mapping
    other than 0 or 1. (`orm_texture` as an array or a heightfield: the slots' own refusal and wording, "GPU scene
    batch N: orm_texture: ...".)
  - Honoured as on the fast unlit shader: `SOFT_FADE` (its `_soft` files), `IN_VOLUMES`, `BEFORE_VOLUMES`,
    `reactive_mode`, `alpha_cutoff` (on the coverage), dug cards, stencils, every depth compare, billboards, skinned and
    lifted cards. Ignored: the emission, the normal and ORM factors, `detail_parameters`, `rc_receiver`, `ssao_mode`,
    the cover bits, `KEEP_CASCADES_LOOK`. It casts no shadow and is never a cascades source.
- **`BTBH_GPU_SCENE_POST_LEAN_FX_CARDS`** (post bit 6; bit 7 stays free) and `BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS`: the
  frame's FX cards draw with `production_model_unlit_fx_lean.frag` and its siblings: the nearest frame, the frame's own
  noise (no scroll, polar or w), the ramp: the fast unlit shader's two reads. Every call that takes a post takes it; the
  prewarms then make the lean pipelines. Independent of `LEAN_SCENE_SHADERS`, allowed with the cascades. The debug
  switch `BTBH_GPU_SCENE_LEAN_FX` ("1", "0") overrides it. The cost log's line of a frame that drew a lean FX card ends
  with `fx=lean`.
- **Shaders:** `production_fx_card.hlsli` and eight files, `production_model_unlit_fx{,_soft,_volumes,_soft_volumes}`
  and the same with `_lean`, the fast unlit shader's source with `BTBH_FX` (and `BTBH_FX_LEAN`, `BTBH_SOFT_FADE`,
  `BTBH_IN_VOLUMES`). The ramp takes the emission's register (t1, s1) and the card's block follows the dig mask's in b1,
  so each has the samplers, blocks and Metal indices of the fast unlit file it mirrors: 3 and 2, 4 and 3, 8 and 3, 9 and
  4. All eight make metallibs (nothing new for `NO_METALLIB`).
- **Pipelines** of their own (`BTBHGPUSceneFxPipelines`, [static, skinned, lifted][plain, volumes][plain, soft], the
  soft fade's set shape: 108 KiB of pointers, a second set for the lean cut), the grey ramp (a 2 x 1 texture), made by a
  scene runtime's first FX card or a prewarm with one: a host without FX cards holds none of it.
- **Swift:** `GPUSceneSurfaceVariant.fxCard` (13) and an `fx_card` surface shader (`u_fadeDistance` with the soft fade's
  bit above 0, `u_bandWidth`, `u_bandGain`, `u_frames`, `u_scroll` (vec2), `u_polar`, `u_columns`; the ramp is the
  material's ORM texture). No Swift API for the post bit.
- **Tests:** `btbh_gpu_fx_card_test` (CPU: `src/gpu/btbh_gpu_fx_card.h`, the shader's arithmetic in C) and
  `btbh_gpu_scene_fx_card_smoke` (GPU, with its `_runs_verify` run; in `check.ps1`'s and `check.sh`'s GPU lists); the
  frame bench's `fx-off`, `fx-plain`, `fx-layers`, `fx`, `fx-polar`, `fx-lean` with `+near`.

#### Changed
- `BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE`'s doc: honoured where the fast unlit shader or the FX files draw. A frame with
  an FX card with the bit and x above 0 runs the distance pass.
- `btbh_gpu_scene_flags_smoke`: post bit 6 taken by the present and the prewarm (a frame without FX cards), bit 7
  refused. `btbh_gpu_scene_order_test`: the variant, the count, the bit, the macros, the batch's and the post's sizes,
  the run key parting an FX card and another ramp. `btbh_gpu_cover_test` and `btbh_gpu_particle_test`: the count 14. The
  shader test: the eight files' reflections and MSL indices. The smokes' presents take `BTBH_SMOKE_LEAN_FX=1` (the bit
  in every post), for identity runs.

#### Decisions where the RFC left room or was off
- **The ramp's sampler** is the runtime's existing clamped, linear sampler (the scene copy's, `scene_color_sampler`,
  made with every scene runtime), not a new one made with the FX sets: the same state, one object fewer, and nothing
  made for it. Mip 0 always, as the RFC says.
- **The custom floats are taken flat in the FX files** (`nointerpolation`, Metal's `[[flat]]`): they are the instance's,
  the same at every vertex, and interpolated an infinity became a NaN (review 1: a threshold of +infinity, ADOPT's age /
  life at life 0, drew the whole card). The shared vertex shaders are unchanged (they zero a NaN in x and pass the
  rest), so the 119 existing shaders' 360 outputs stay byte for byte; the FX files then take x and y on their bits (as
  Metal's fast math needs): x +infinity as 1 (nothing drawn), -infinity and a NaN as 0 (none); y +infinity the last row,
  -infinity and a NaN row 0, as the RFC says.
- **z:** an infinity counts as 0 as a NaN does (the RFC names a NaN; an infinity can't be wrapped), and a z beyond
  +-2^24, where every float is whole, is taken at that bound (no host gets there: it keeps z below 4,096). **w:** its x
  offset is taken as frac(w), the same wrap with w's size out of the sum; a NaN or an infinity 0, as the RFC says.
- **A grid from `uv_scale`** must come to 1..4096 columns and frames (the RFC refused 0; 4,096 is the explicit values'
  bound and z's step).
- **Every tap of the card's texture samples with explicit gradients** (`SampleGrad`, the frame coordinate's
  derivatives, worked out before any branch): the second frame's and the noise tap sit in branches, where implicit
  derivatives are undefined, and the first frame's would take its cell's offset into the quad's derivatives where z
  sits a rounding from a frame's edge (review 1). Each the frame coordinate's mip.
- **No shadow, ever:** the shadow pass's casters are batches without `transparency_enabled`, so an FX card with
  `ADDITIVE` and transparency 0 would have cast one; the pass now leaves FX cards out (a fast unlit card of that kind
  casts one as before).
- **The polar mapping's gradient at its exact centre** is 0 (at most one pixel takes the finest mip); round it the
  gradients grow toward the coarsest mip, as the RFC wants.
- **`fx=lean`** ends the line of a frame whose post (after `BTBH_GPU_SCENE_LEAN_FX`) takes the cut and that draws an FX
  card (one `scene_visibility` lets in). The switch prints nothing (the lean scene shaders' switch says what it does).
- **A missing FX file** fails the present or prewarm (`BTBH_GPU_INVALID_ARGUMENT`, "An FX card's fragment shader,
  production_model_unlit_fx.frag.spv, is missing (build the shaders from 0.28.0 or later): <path>"); a SPIR-V file must
  name `fx_ramp_texture`, as the lit particle's must name its distance.

#### Proofs (Windows, Vulkan, RTX 3070 Ti)
- **Identity against 0.27.1** (the release's references, `btbh-wt-0271-rel-id`: the eleven image smokes, their images
  compared pixel by pixel): **0 pixels differ** in all fourteen runs: plain, shared meshes, runs off and runs verify,
  each also through `present_views` with one view; the post bit in every present (`BTBH_SMOKE_LEAN_FX=1`) and
  `BTBH_GPU_SCENE_LEAN_FX=1`, each plain and verify; the cost log with its pass frames, plain and verify. 421 images,
  19,113,856 px a run, no image only on one side, every run-verify window 0 mismatches (3,646 run draws in the largest).
- **Shaders:** a build of this branch's base (`c7a57034`, 0.27.1's shaders) against the final build: all 360 outputs
  (119 shaders' SPIR-V, MSL and reflection, and the three assets) byte for byte, `production_model_unlit.frag` and its
  three siblings among them; 24 new outputs. (An intermediate build's `production_fsr3_shading_change_pyramid.comp.msl`
  differed in one `[[buffer(n)]]` index of its atomic counter, a value SPIRV-Cross leaves uninitialised from build to
  build: its SPIR-V was the same, another branch's build shows yet another value, and the pass makes no metallib. Not
  this change's.) The eight reflections: 3 samplers and 2 blocks, 4 and 3 (`_soft`), 8 and 3 (`_volumes`), 9 and 4
  (`_soft_volumes`), lean and full alike; their MSL gives every texture, sampler and buffer its own index, the ramp at
  `texture(1)`, `sampler(1)` (the shader test checks both).
- **The smoke** (`btbh_gpu_scene_fx_card_smoke`, 105 checks; an orthographic 64 x 64 render the card fills, each pixel
  reading one texel of a nearest-filtered 128 x 128 atlas, against the CPU's copy of the shader through the post's sRGB
  and dither, in the picture's 8-bit levels; the ramp's g and b step 120 and 180 levels from texel to texel and row to
  row, so that a ramp read half a texel or half a row off is 30 to 90 levels off): at most **0.72** levels off the CPU's
  over 4,096 pixels for ramp rows 0, 1, 15, 1.5 and 40 (clamped), 0.71 straight alpha, 0.91 additive with and without
  transparency, 0.99 multiplied over a light backdrop, 0.72 an instance colour of 3, 0.87 the grey ramp, 0.71 an sRGB
  ramp (its own bytes, g 150 and 200 and b 150 and 210: out of the dark end, where the filter's fixed-point weights,
  whose precision is each GPU's own, span the most levels; on the linear ramp's bytes it was 2.10; half a texel or half
  a row off, 27 levels off); the tolerance 2.5 levels, its reasons in the smoke. Rows +infinity and -infinity 0 px from
  rows 15 and 0; a `REPEAT` ramp 0 px from the clamped one with the band at r 1. Erosion at t 0.5: 2,112 pixels
  discarded exactly where the CPU's noise is below it (each the backdrop's to the byte), the other 1,984 within 0.68
  levels, with the band (0.25, gain 2.5) 0.79; t 0, a NaN t, t -0.5 and t -infinity 0 px from no custom floats; t 1 and
  t +infinity nothing drawn. **The edge's fade:** a frame over the whole atlas whose noise steps 4 levels from pixel to
  pixel inside every quad (fwidth 8/255), t 126/255: 124 faint pixels (a quarter of the card left) and the rest within
  0.89 levels of the CPU's edge from the quad's differences. The flipbook: z 0, 1, 1.5, 3.5 (frame 3 into 0), -1, a
  3-frame loop at z 2.5 and a 2 x 2 grid of quarter cells in the atlas's corner at z 3.25, within 0.82 levels; a NaN z 0
  px from z 0. The noise tap (scroll at 1.3 s and at 36,000.37 s, w 0.25, w 0.7 with and without the scroll, polar,
  polar with w, polar scrolled with w): 0 pixels kept or discarded against the CPU's tap (3,394 to 3,972 pixels compared
  each; those whose tap falls within 1/100 texel of a noise block's edge, or that the edge's fade leaves faint, left
  out); two cards at one threshold and frame, w 0.25 and 0.7, part on 2,279 pixels; **the polar mapping's exact centre**
  (the card shifted by (1/64, -1/64) so that pixel (32, 32)'s centre is the card's (0.5, 0.5), where the angle is taken
  as 0): every pixel kept or discarded as the CPU's says, the centre pixel 0.29 levels from the CPU's colour; custom w
  -0, NaN, +inf and -inf 0 px from w 0. **Against the white fast unlit card** (a solid card, no ramp): 0 px under each
  of the five blends, with the soft fade (the backdrop 0.1 behind, a fade of 0.5: every pixel fades), lifted and
  skinned, `IN_VOLUMES` and `BEFORE_VOLUMES` with analytic volumes (1,605 pixels changed by them), two views, additive
  cascades with `KEEP_HBAO`, FSR 3 and the phone TAAU (8 frames each); the FX card under cascades without `KEEP_HBAO`
  and not additive, with `KEEP_CASCADES_LOOK`, and with `COVER_0` under a cover: 0 px from it without them. **The lean
  cut:** its reference (z 1.6 as frame 2, rounded where floor would take frame 1; the frame's noise, the scroll, polar
  and w dropped) 0 misplaced and within 0.81 levels; a card using nothing it drops 0 px from the full card;
  `BTBH_GPU_SCENE_LEAN_FX=1` without the bit 0 px from the bit, `=0` with it 0 px from without; the bit on a frame
  without an FX card 0 px. A fast unlit card with an emission drawn after an FX card (a ramp left in its emission's
  entry would show), with the bit and without: 0 px of its half. 14 refusals, each by the present and the prewarm,
  naming the batch and the field. Prewarm: six FX templates into a target (every blend, soft, lean) made 12 pipelines
  and 24 shaders, then their renders 0 and 0; the window under FSR 3 with analytic volumes, `IN_VOLUMES` and the soft
  fade, full and lean, 0 and 0 after its prewarm; a frame and a prewarm without an FX card, the bit on, 0 and 0. A
  folder without the eight files (360 copies, removed before the checks' asserts, an earlier crashed run's first): the
  FX card's render fails naming `production_model_unlit_fx.frag.spv`, a frame without one 0 px from the full folder.
  Runs: two FX cards of one material and one with another ramp 0 px from each drawn alone; its `_runs_verify` run 0
  mismatches. Made to fail on purpose (then put back): the CPU's edge without the fade fails the edge's check (20 to 50
  levels off), the lean reference by floor fails (58 levels), the ramp's u off the texel centres fails the colour
  checks.
- **The CPU test** (`btbh_gpu_fx_card_test`): 227 checks (the threshold's and the row's infinities among them); the
  polar gradients against finite differences at most 9.6 % apart where they are tiny (within 2 % plus 2e-7), the angle's
  gradient the same across the seam; the scroll at 36,000.37 s in double against the float product: 0.55297 against
  0.55469 (1.7e-3 apart, a texel and a half of a 256-texel noise).
- **clang 19 `-Wall -Wextra -Wpedantic -Werror`, native and as `__APPLE__`:** `btbh_gpu_scene.c`, the smoke, the CPU
  test, the frame bench, the order test, the flags smoke and the shader test, 14 of 14 clean; MSVC `/W4 /WX` builds
  them.

#### Performance (this desktop; not a Deck's, not a phone's)
The frame bench's fx modes (above): the city of 2,001 draws with `+close` (v2's camera scale) and `+plaza` (no building
hides the cards), six hidden windows interleaved in one process (`fx-off`, `fx-plain`, `fx-layers`, `fx`, `fx-polar`,
`fx-lean`), 90 rounds of 8 frames, run twice (the second with the windows reversed), under the machine's perf lock on a
quiet GPU (RTX 3070 Ti, Vulkan). The cost log's `transparent_ms` from the split frames; each round's difference between
two windows, its median over the 180 rounds and a 90 % bootstrap interval. The FX cards: two frames blended (z with a
fraction on almost every card), the noise scrolled tailward and offset by a w per card (the noise tap on every card),
erosion at 0.1 to 0.4 with a band: the RFC's worst full card. v2's bars are the FX card's extra cost over the same cards
on the fast unlit shader (`fx` - `fx-plain`).

| `transparent_ms` | v2's 4K High: 3840 x 2160 from 2560 x 1440 (FSR 3) | the Deck preset: 1280 x 800 from 960 x 600 (FSR 1) |
| --- | ---: | ---: |
| **The crowd:** 1,500 cards, their quads before the depth test | 3.00 M fragments (2,001 a card) | 0.52 M (347 a card) |
| the cards on the fast unlit shader (`fx-plain` - `fx-off`) | 0.064 ms | 0.009 ms |
| **the FX card's extra (`fx` - `fx-plain`): v2's bar** | **+0.016 ms** [+0.015, +0.017] (bar 0.08) | **+0.009 ms** [+0.009, +0.010] (bar 0.03) |
| every card polar (`fx-polar` - `fx-plain`) | +0.066 ms [+0.065, +0.067] | +0.019 ms [+0.018, +0.019] |
| the lean cut (`fx-lean` - `fx-plain`) | +0.002 ms [+0.001, +0.003] | +0.001 ms [+0.000, +0.001] |
| against today's body and core cards (`fx` - `fx-layers`, 3.84 M and 0.67 M fragments) | -0.001 ms [-0.002, -0.001] | +0.008 ms [+0.007, +0.008] |
| the whole frame (`gpu_ms`, `fx` - `fx-plain`) | +0.024 ms [+0.022, +0.028] of 4.08 | +0.006 ms [+0.004, +0.008] of 1.17 |
| **`+near`:** 300 cards | 1.80 M fragments (5,999 a card) | 0.31 M (1,042 a card) |
| the cards on the fast unlit shader | 0.038 ms | 0.004 ms |
| **the FX card's extra: v2's bar** | **+0.030 ms** [+0.030, +0.031] (bar 0.08) | **+0.008 ms** [+0.007, +0.008] (bar 0.03) |
| every card polar / the lean cut / against the layers | +0.040 / +0.001 / +0.020 ms | +0.012 / +0.001 / +0.007 ms |

So both bars hold with the RFC's worst card on every card: at 4K High the crowd at a fifth of 0.08 ms and the near cards
at under two fifths; at the Deck preset under a third of 0.03 ms. The estimates were close for the crowd (+0.030
estimated, +0.016 measured) and low for the near cards (+0.018 estimated, +0.030): the extra per fragment grows with a
card's size (5 ps a fragment in the crowd, 17 near; most likely the frame and noise taps at finer mips, the texture
cache working harder), not with the fragments alone. Polar cards cost about four times the plain FX card's extra (the
angle's `atan2`, the chain rule's divisions): v2's few turning rings and sigils, not a crowd. The lean cut costs about
nothing over the fast unlit shader here (its two reads are the fast unlit shader's). Against today's layered look the FX
card is the same at 4K High (it drops the core card's 28 % of fragments) and +0.008 ms at the Deck preset. **Native 4K**
(`4k-native`, three windows, `fx-off`, `fx-plain`, `fx`; six windows of native 4K under FSR 3 exhausted the card's 8 GB
and lost the device, in the first two runs): 6.75 M fragments (4,500 a card), the cards on the fast unlit shader 0.134
ms, the FX card's extra **+0.149 ms** [+0.146, +0.151] (no bar; 22 ps a fragment, the larger cards again), the whole
frame +0.163 ms of 6.24. Not measured here: a real Deck (bar 0.15 ms) and the phone (bar 0.1 ms with the lean cut); v2's
to run.

**Not slower without it:** the same bench built from 0.27.1's tree (this branch's base, `c7a57034`) and this one, two
windows (`fire+close+plaza`, the 600 fast unlit fire cards, and the plain city), alternating three times at each preset
(30 rounds each): `transparent_ms` 0.0767 / 0.0778 and 0.0576 / 0.0589 ms (Deck), 0.2510 / 0.2508 and 0.0738 / 0.0713 ms
(4K); `gpu_ms` 1.171 / 1.168 and 1.316 / 1.317 (Deck), 4.141 / 4.142 and 5.119 / 5.124 (4K). The CPU's geometry encode
(`BTBH_FRAME_BENCH_CPU=1`, the Deck preset, alternating four times): the first cut was about 6 % slower (+0.010 to
+0.030 ms a run: the FX card's binding inlined in the geometry loop); with it out of line (`15cf6af7`) the medians are
0.2751 / 0.2790 and 0.2672 / 0.2712 ms (+0.004 ms, 1.5 %; 10th percentiles +0.006 and +0.009), the shadow encode the
same (0.2578 to 0.2710 either way) and the whole present 0.670 / 0.673 and 0.664 / 0.661. (The GPU runs above ran on
`a0c36c6d`, before that move, which changes no GPU work.)

#### Known
- **No mip test in the smoke:** its atlas has no mips (each pixel reads one texel exactly), so the noise tap's mip (its
  gradients through the polar mapping, unchanged by w) is checked on the CPU (the gradients against finite differences,
  across the seam) and not on the GPU.
- **The reactive mask** is the fast unlit shader's code on the final alpha; the smoke compares an FX card with the white
  fast unlit card under FSR 3 and the phone TAAU (0 px), not the mask read back.
- **An eroded or edge-faded fragment marks the mask less** (from the final alpha, as asked); a card that stopped
  covering a pixel leaves it unmarked. If FSR 3 trails show where cards erode fast, the RFC's later option (the mask
  from the coverage before erosion) applies.
- **Noise tap or not is an instance's choice** (custom w not 0) on a batch without scroll or polar: on a grid of several
  frames an instance with w 0 reads its frame's g, one with w the whole texture's. Give every instance of such a batch a
  w, or none.
- **The lean cut differs by design** from the full card where it drops something (the frames snapped, the noise still, w
  ignored); a card that uses none of that draws the same (the smoke: 0 levels apart).
- **Tested on NVIDIA (Vulkan) only;** Metal's fast math and the eight metallibs are the Mac's to check.

#### Left for later phases
The RFC's "Phases", each only if v2 asks: a noise scale (tiles of the noise across a card), FX cards in the particle
transmittance map (`PARTICLE_SHADOW` is refused on them), FX cards as cascade sources, a noise texture of its own (the
normal texture's field stays free on an FX card), the reactive mask from the coverage before erosion. Not built here and
not in the RFC's phase: a Swift API for the post bit (the RFC says none). The smoke's checks still to write: the
reactive mask read back, the noise tap's mip on a mipped atlas, the cascades' field the same with an FX card as without
it.

#### Run for the release

v2 ran the Mac's checks, the Windows gate and the phone's A/B for the release; the results are in 0.28.0's head above.
Untried: a real Steam Deck (v2 measured its Deck preset on the desktop).
- **The Mac:** `tools/check.sh` (the eight metallibs compile; the smoke and its `_runs_verify` run on Metal, which alone
  can prove: the x and y infinities, through the bit tests and the `[[flat]]` custom input (interpolated, an infinity
  would be a NaN); the NaN and infinity tests on z and w under fast math; the polar centre's guard on `atan2(0, 0)` (the
  RTX's is finite, so there a missing guard still passes); the sRGB ramp within the tolerance under Apple's filter
  weights; the MSL indices), and the Swift suite (the `fx_card` surface). The MSL was generated and checked here (every
  texture, sampler and buffer its own index, the ramp at `texture(1)` and `sampler(1)`), never compiled to a metallib.
- **v2:** its `tools/gpu_cost.py` on its fight and its 2,000-shot stress, the layered style against the FX style, at 4K
  High and the Deck preset here; on a real Steam Deck (bar 0.15 ms extra; over it, the Deck tier sets the lean bit); on
  the phone (Xiaomi 12X, Adreno 650) at phone lean with `BTBH_GPU_SCENE_LEAN_FX=0` and `=1`; the phone's compile times
  of an FX pipeline, full and lean, the pipeline cache cold and warm (and its registers, if the Mac session can).

#### v2: to adopt it (ADOPT)
1. **Pin and shaders:** `renderer.pin` to the release; `tools/build_shaders.py` reads CMake's list and builds the eight
   new files (`production_model_unlit_fx.frag`, `_fx_soft`, `_fx_volumes`, `_fx_soft_volumes` and the four `_fx_lean`
   ones) beside the others. **Nothing new for `NO_METALLIB`:** they are the fast unlit shader's source with defines, and
   their MSL gives every resource its own index; keep 0.27.0's three TAAU shaders there. If the Mac's metallib step
   fails on one, say so to the renderer: an FX card can't fall back (a present that draws one without its file fails,
   naming it). A phone package that never draws a soft or in-volume FX card may leave those files out (files are looked
   for only when a card needs one).
2. **Bindings:** regenerate for `BTBH_GPU_SCENE_SURFACE_FX_CARD` (13), `BTBH_GPU_SCENE_SURFACE_COUNT` (14),
   `BTBH_GPU_SCENE_POST_LEAN_FX_CARDS` (64), `BTBH_GPU_SCENE_HAS_SURFACE_FX_CARD`, `BTBH_GPU_SCENE_HAS_LEAN_FX_CARDS`.
   No struct changed. A table of surface variants that ends at `COUNT` gains a row.
3. **Atlases and ramps:** per family one linear RGBA8 atlas with mips and `REPEAT`: r a shape per cell, g one tiling
   noise over the whole texture at the cards' aspect (independent of the cells), a the coverage; and the palette ramp,
   64 x 16 linear RGBA8 without mips (a row an element; the balance pass edits it). Make no ramp sRGB unless it was
   picked in sRGB (it is decoded).
4. **`Material`** (`v2-platform/src/gpu.rs`): the FX fields beside `soft_fade`: the surface 13, the ramp
   (`orm_texture`), one frame's size and the grid's corner (`uv_scale`, `uv_offset`), the band's width and gain, the
   frame count, the scroll, the polar mapping, the columns (`surface_parameters0.yzw`, `surface_parameters1`), and the
   batch's `surface_time` (game seconds, wrapped). In `Material`'s run key and hash. Not with `INSTANCE_UV_RECT`,
   `INSTANCE_LIGHT_FACTOR` or `PARTICLE_SHADOW` (refused).
5. **Instances:** custom x the erosion threshold (age / life), y the palette row, z the frame and its blend (wrapped
   below 4,096), w a random offset in (0, 1] per card (crowds erode apart); the instance colour the light budget's
   factor (linear, may pass 1).
6. **Replace** each shot's body and core cards with one FX card (premultiplied for anything with a body).
7. **The phone tier:** `post.flags |= BTBH_GPU_SCENE_POST_LEAN_FX_CARDS` (and the Deck's if a real Deck measures over
   0.15 ms); `BTBH_GPU_SCENE_LEAN_FX=0` / `=1` for the A/B without a rebuild.
8. **Prewarm:** `PREWARM_EXTRA` gains the FX kinds (surface 13 with their blends, depth, cull and stencil; the soft
   fade's bit and a fade above 0 where the frames use it; `IN_VOLUMES` with the volumes' prewarm flag); prewarm with the
   tier's post (with the bit on the phone: the lean pipelines). Without it the first frame with an FX card makes its
   pipeline (and the grey ramp, when a card has no ramp).

#### Checks
On `1527e641` (review 1's fixes; Windows 10, Vulkan, RTX 3070 Ti): `tools/check.ps1` **78 of 78** (0.27.1's 75, the CPU
test, the smoke and its `_runs_verify` run), 127 shaders with SPIR-V and MSL, the public headers C11 and C++17; the
Swift suite **309 tests, 2 skipped, 0 failures**; identity against 0.27.1's release references **0 px in eight runs** of
421 images (the four modes, each through `present_views` too), every run-verify window 0 mismatches; the 119 existing
shaders' 360 outputs byte for byte; clang clean on the scene, the smoke and the CPU test (natively, and the first two as
`__APPLE__`); the smoke 105 checks (at most 0.99 levels off the CPU's against 2.5, the sRGB ramp 2.10; 0 px against the
fast unlit card everywhere it is compared), the CPU test 227. After review 2's fixes (the sRGB ramp's own bytes, the
text): the smoke and its `_runs_verify` run 105 checks each (the sRGB ramp 0.71 levels off; read half a texel or half a
row off, 27), the CPU test 227. On `15cf6af7`, before review 1's fixes: the same check, Swift and clang, identity in
fourteen runs (the post bit and `BTBH_GPU_SCENE_LEAN_FX=1` and the cost log too), all 0 px. The frame bench (on
`15cf6af7`, under the perf lock; the fixes change only the FX files' interpolation of the custom floats and their first
tap's gradients): the FX card's extra over the same cards on the fast unlit shader **+0.016 ms** (1,500 cards) and
**+0.030 ms** (300 near ones) at 4K High against v2's 0.08 ms bar, **+0.009** and **+0.008 ms** at the Deck preset
against 0.03; the lean cut +0.001 to +0.002 ms; native 4K +0.149 ms (no bar). Without FX cards: the GPU the same as
0.27.1 (`transparent_ms` and `gpu_ms` within a few microseconds both ways), the CPU's geometry encode +0.004 ms (1.5 %)
after the binding went out of line. Not run here: the Mac (`check.sh`, the eight metallibs, the Swift suite on Metal), a
real Steam Deck and the phone (v2's: above).

### glTF winding

A glTF's primitives showed their insides: the renderer's front faces wind clockwise round their outward normal (the
model pipelines' `SDL_GPU_FRONTFACE_CLOCKWISE`; custom meshes and the Assimp path are made so), a glTF's
counter-clockwise, and the glTF path kept the file's order. Under `BTBH_GPU_SCENE_CULL_BACK` every glTF primitive,
skinned or not, was culled from outside and drew its far faces' inner sides. Be The Bullet Hell v2's Model Lab found it
(a plain cube showed its inside) and confirmed it in RenderDoc on 0.27.0: its single-sided enemy bodies and the cocoon
were hollow under the cull and solid under `CULL_FRONT`. The fragment shader's normal rule hid it on skinned draws: it
turned a skinned draw's front faces' normals (a static draw's back faces'), so an inside-out body's visible inner walls
faced the viewer and shaded like a darker solid body, lit from the mirrored side.

#### What changes

- **The loader** (`btbh_gpu_model.c`): each glTF triangle's second and third corners swap at load, in the index buffer
  (after a sparse accessor's fixup) or, for a primitive without indices, in its vertex order. Not for an unskinned
  primitive under a node whose global transform mirrors (a negative determinant): its vertices are baked with that
  transform, which already turns it clockwise (glTF's rule for such a node). A skinned primitive is always reversed
  (glTF ignores its node's transform). `btbh_gpu_model_mesh_copy_indices` gives the reversed order;
  `btbh_gpu_model_mesh_copy_positions` an index-less primitive's vertices reversed in threes. The Assimp path is
  unchanged (it reversed already).
- **The normal rule** (`production_model.frag.hlsl`): one rule for static and skinned draws, a back face turns its
  normal toward the viewer (`flip_normal = !input.is_front_face`). Skinned draws used the opposite, which fitted only
  their inside-out triangles.
- **Not followed:** a mirror applied at draw time (a joint palette whose determinant is below 0, an instance transform
  that mirrors) turns a draw counter-clockwise on screen again: `CULL_BACK` shows its inside, and drawn with the other
  cull or double-sided it is lit from inside. As before 0.28.0 for custom meshes; such parts want geometry with their
  triangles reversed (the header's note above `btbh_gpu_window_model_load`).

#### What it does to a host's pictures

- **Skinned glTF drawn double-sided** (`CULL_NONE`: v2's kaiju, CHIMERA's units, the smokes' `skinned-quad.gltf`): the
  same pixels. The visible faces turn from back to front and the rule turns with them.
- **Skinned glTF with `CULL_BACK`** (v2's enemy bodies, the cocoon): they show their outsides, lit from the right side:
  brighter than before. Their shadows are cast by their sunlit faces now, as a custom mesh's always were.
- **Unskinned glTF**: with `CULL_BACK` the outside shows; drawn double-sided its outer faces are front faces now and
  keep their normals, so a part that rendered dark (a cube's top lit as if it faced down) is lit right. A part under a
  mirrored node looked right before and still does.
- **Custom meshes, Assimp loads**: unchanged.

#### Checks

On Windows (Vulkan, RTX 3070 Ti): `check.ps1` 76/76 (the new `btbh_gpu_gltf_winding_smoke`), the Swift suite 309 tests
(2 skipped, 0 failures), identity against 0.16.0's build in four modes, with and without `present_views`: 410 of 421
images 0 px different in every mode, 0 run-verify mismatches. The 11 that differ draw a glTF fixture double-sided
through the static path: the world detail smoke's `skinned-omni` and `skinned-unshadowed` (89 px each, at the frame's
left edge: its still `skinned-quad`, no animation, is lit from its front now) and the runs smoke's nine (6-26 px each:
`instanced-transformed-default-material.gltf`'s small triangles, which have no `NORMAL`, so the loader's default (0, 1,
0), seen from their back: that normal turns toward the viewer now, as glTF asks of a double-sided back face, and they
are darker). The new smoke draws a unit cube loaded four ways (plain, under a mirrored node, without indices, skinned
with its node mirrored, which glTF ignores) against the same cube as a clockwise custom mesh, with `CULL_BACK`,
`CULL_NONE` and `CULL_FRONT`, under the tent, soft and PCF sun filters: every glTF picture is the custom cube's (0 px;
the mirrored cube with `CULL_FRONT` 1 px), and each cube's inside view differs from it (14,466-14,695 px). With the
loader from before 0.28.0 it fails. Two Swift tests looked at `sparse-attributes-and-indices.gltf` from behind its front
(they passed because of the bug): their cameras look from its front now.

#### v2: to adopt it (ADOPT)

- **Drop, in the same change:** the Model Lab's stopgap (on v2's main: its unskinned parts turned and its skinned
  materials double-sided; before it, a double-sided step for unskinned primitives and a turn for rigid parts under a
  mirrored node): each would correct twice now.
- **Keep:** the turn for parts whose joints mirror them (the renderer doesn't follow a palette's handedness), the
  inside-out mesh check and the normal repair (asset problems either way).
- **Re-baseline** the bodies' and the cocoon's captures: their outsides, brighter (v2 re-fit its body gain to 0.27.1's
  brightness). Look at their sunlit sides close up for shadow acne (n39's `sheet_stripes`; v2 found none in High and
  Medium).

#### CHIMERA

CHIMERA draws everything with `CULL_NONE`: its skinned units keep their pixels; an unskinned glTF part it loads is lit
from its outside now (it was lit as if its faces turned inward). Nothing to change; compare a capture with static glTF
props.

### The soft sun shadow's receiver plane (stripes on a grazing side)

v2's Model Lab drew vertical stripes, one a shadow texel, on a cube's side close up with the soft filter
(`BTBH_GPU_SCENE_SHADOW_FILTER_SOFT`, v2's High). A RenderDoc capture of the lab frame showed the side 4.4 degrees past
grazing, turned from the sun, lit through a normal turned in (0.27.0's glTF faces), and the sun map holding the side
itself: v2's sun matrix turns the camera's winding round, so its single-sided draws leave in the map the faces turned
from the sun (as its city's custom meshes have for months). The soft filter compares each tap against the receiver's
plane (`shadow_receiver_gradient`), which came from the face's own normal: turned from the light it sloped the wrong
way, and past 73 degrees the clamp left a fraction of its slope, so the side's own texels shadowed it.

- **The plane** takes the face normal turned to the light (the plane is the same either way; only the clamp's side
  changed), and **the clamp** moves from 73 degrees to 87 (`-0.05`). A face turned to the light within 73 degrees
  computes what it did. One function, one caller; the normal it gets is the triangle's own (screen derivatives), not a
  mapped one.
- **Measured** (`btbh_gpu_gltf_winding_smoke`'s lab close up: 640 x 360, v2's sun and matrix, a 2048 map over 19.5
  units): the inside-out cube culled back (n39's panels) 7.07 stripes a row, a spread of 19 levels -> 0 and 6; a lit
  side 4.4 degrees past grazing in the map 7.29, 12 -> 0, 3; smooth normals culled back 3.52 -> 2.10 (not asserted).
  `TENT` and `TENT_PCF` had none on flat faces. The checked cases assert none now.
- **Checks** (Windows, Vulkan, RTX 3070 Ti, with the glTF winding fix): `check.ps1` 76/76, the Swift suite 309 tests (2
  skipped, 0 failures); identity against 0.16.0's build: this change alone 106 px in 9 images (the runs smoke's 2-20 px
  each, at most 7 levels; `world/unset-details-dry` 4 px, 11 levels), all brighter; with the winding fix 12 of 421
  images differ, the same in all four modes with and without `present_views`, 0 run-verify mismatches.
- **Known:** a face between 87 and 90 degrees whose shading normal still faces the sun keeps some stripes: smooth-normal
  terminators on low-poly meshes (2.10 a row above, `TENT_PCF` 2.11). At a softness of 3 or more a grazing receiver's
  shadow core is slightly lighter than before (the outer taps reach further along its steeper plane).

#### v2

- **Keep the sun matrix as it is** (v2's choice, 2026-12-04): its single-sided draws cast from their faces turned from
  the sun, the city's and, after 0.28.0, the bodies' too; one rule for both. v2 pins it with a comment and a test in
  `sun_shadow_view_projection`.
- **Look** at the re-baselined bodies (the army, the kaiju, the Model Lab) in High and Medium for terminator bars on
  smooth low-poly bodies. If they show, ask for a batch bit that draws a batch with `CULL_NONE` in the sun pass alone
  (the shadow pipelines per cull exist already: no new pipeline).

## [0.27.1] — 2026-12-03

0.27.1: a soft fade on the fast unlit pipeline for Be The Bullet Hell v2's fire, and the test fixes the Mac found. One
batch bit (`BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE`, flags2 bit 6, the fade's distance in `surface_parameters0.x`, on an
unlit see-through batch of surface 0) and its `HAS_` macro are new; no struct changed; a host that doesn't set the bit
draws byte for byte as 0.27.0. Shaders: 119 (two new, the soft fade's, with metallibs). The renderer's own refusals that
name a file by its path now name the file first, so that a message cut at 255 characters still names it (texts only; v2
matches none of the changed ones). The Swift package's tests link with Swift 6.4's default build system.

The renderer's checks on the merged release (`3b782121`, on 0.27.0): on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 75/75,
the Swift suite 309 tests (2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode,
0 px different, 0 run-verify mismatches, the same through `present_views` with one view. With the patched SDL:
`check.ps1` 75/75 and identity 0 px with the cache unset, cold and warm (a 15.3 MB file). On the candidate (`ab62b4aa`:
the last review's nits, one warning's text, a smoke's cleanup and docs) `check.ps1` 75/75 again. Each part had an
independent review and delta reviews (the soft fade three), all fixed before the release.

Be The Bullet Hell v2 adopted it (its branch `n49-renderer-0271`) and ran the release's guards:
- The Mac (macOS, Metal, M4 Pro, Swift 6.4.2) on the candidate `ab62b4aa`: `tools/check.sh` 75/75 in macOS's default
  `TMPDIR` build folder (a fresh Ninja build; the lean smoke and its `_runs_verify` run pass there, which failed on
  0.27.0's `441444d8`; the two phone upscale smokes skipped on Metal as on 0.27.0); the Swift suite with GPU tests on,
  309 tests, 0 failures, 1 skipped (`testProductionFileDialogCancellationSmoke`, which needs its own environment), both
  with Swift 6.4's default build system (it now links) and with `--build-system native`, the radiance cascades test and
  the handle pool's generation tests passing in both; the soft fade's two metallibs compile (7,771 and 18,251 bytes;
  nothing new for `NO_METALLIB`), and its smoke and `_runs_verify` run pass on Metal: all 8 blends, the fading pixels at
  most 0.0230 from the CPU's share, the whole pixels and those off the card 0 different from an unflagged card.
- Windows (Vulkan, RTX 3070 Ti), v2 at `94d82a142` on the candidate: v2's 1,857 tests, its UI tour's 170 of 170, nothing
  made after the fire scene's prewarm and no RENDER warning; its 119 shaders, the 117 it shares with 0.27.0 byte for
  byte the same. The fade off (`BTBH_SOFT_FADE=0`) against v2 on 0.27.0: 0 px stable change in five scenes (fire by day,
  heat by night, smoke by day, stage 3 by night, dusk on the Deck preset). The fade on: changes only where fire, soot
  and the VFX style's standing cards meet the scene (4,991 to 35,372 px a scene). The cost log's `transparent_ms`, the
  fire scene interleaved (an upper bound, with the dust's fade on): native 4K +0.050 ms with the lit smoke and +0.031
  without (v2's bar 0.05 ms); 4K High (a 2560x1440 render) and the Deck preset about 0 (-0.002 to +0.002), the jets'
  heat shimmer (a refraction) already running the distance pass; a fight without fire at native 4K +0.040, about 0.027
  of it the dust's.
- Xiaomi 12X (Android, Adreno 650; the lean tier, the GPU capped at 490 MHz, 37.1-38.6 °C), v2 at `94d82a142`: the
  shipped game (the lit smoke on), 6 runs each interleaved, the fade on against `BTBH_SOFT_FADE=0`: `transparent_ms`
  3.71 against 3.65 ms raw (+0.06, the clock wandering about 10 % between runs), -0.02 ± 0.04 ms normalised by `post_ms`
  (which the fade doesn't touch): under v2's 0.1 ms phone bar, so its lean tier keeps the fade. The frame 60.7-65.0 ms
  either way. With the lit smoke off (a dev switch the game never ships) +0.30 ms normalised: the distance pass there
  runs for the fade alone. The prewarm makes the soft pipelines; no graphics pipeline made after the first frame in any
  of 16 runs.
- v2's fades: the flames 0.4 render units, the soot 0.6, the VFX style's standing cards 0.3, the unlit dust off by
  default (its specks would start the distance pass in nearly every fight; `BTBH_SOFT_FADE=dust=0.3` turns it on); the
  bit only on see-through unlit draws of surface 0, and a fade of 0 adds nothing to its run and order keys.

### Test fixes from the Mac

On `feature/0.27.1-mac-tests` (from `441444d8`, the 0.27.0 candidate): three test failures the Mac found (macOS,
Metal, Xcode 27.2, Swift 6.4.2). None is a regression: 0.26.0 fails them the same way. No public struct, call or header
changed; shaders unchanged. The library changes only messages (the GPU core) and makes the handle pool's generation rule
a static inline function (the Swift package's core; the same code). Hosts change nothing.

#### 1. The lean smoke in macOS's long TMPDIR
- **Cause:** a report's message holds 255 characters (`message[256]` in the public report structs, kept for the ABI).
  The lean refusal said `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: the lean scene shader is missing (build the shaders
  from 0.24.0 or later): <path>`, about 115 characters before the path, so in a build folder under
  `/var/folders/60/<28 characters>/T/` the message reached 255 and lost the file's name, which
  `btbh_gpu_scene_lean_smoke` (and its `_runs_verify` run) looked for at its end (line 2555). Other smokes asserted a
  file's name or path at the end of such a message too; earlier releases shortened their folders' names instead
  (`lift_old`, `table_old`, `views_old`), which only moved the limit.
- **The library's messages (decided here, completed after three reviews): every refusal the renderer words itself that
  names a file by its path names the file first**, as 0.25.0's lean detail messages already did, so that a cut message
  still names the file for a host too. The path stays whole after it. One form, `<subject>, <file name>, <problem>:
  <path>`, through a helper in `btbh_gpu_scene.c` (`btbh_gpu_scene_file_error`), and the same in `btbh_gpu_canvas.c`,
  `btbh_gpu_radiance_cascades.c`, `btbh_gpu_texture.c` and `btbh_gpu_fsr3.c`; the name comes from one helper,
  `btbh_gpu_path_name` in `btbh_gpu_internal.h` (after the last `/` or `\`, separators at the end kept with it, the
  whole path when it is only separators, `(no path)` for NULL), FSR 3's from the file name it builds itself:
  - the files the core picks beside the host's: `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: production_model_lean.frag.spv,
    the lean scene shader, is missing (build the shaders from 0.24.0 or later): <path>` (also `doesn't sample the dig
    mask`); `A batch has a height_lift, and its vertex shader, <name>, is missing (...)` (also `doesn't read a
    heightfield`); `A lit particle's fragment shader, <name>, is missing (...)` (also `doesn't draw lit particles`); `A
    covered or still-ice batch's cover shader, <name>, is missing (...)` (also `doesn't name the cover's block`); `A
    particle shadow's map shader, <name>, is missing (...)` (also `doesn't draw the map`); `FSR3 shader, <name>, is
    missing: <path>`; `The scene views' vertex shader beside the post vertex shader, <name>, is missing (...)`;
  - a capability a shader lacks: `A batch has dug_by, and a scene shader, <name>, doesn't sample the dig mask (build the
    shaders from 0.5.0 or later): <path>` (was "the scene shaders don't ... (build them from ...)"), and the same for
    `world_detail` (0.6.0) and the table (0.8.0); `A batch has a UV rect (INSTANCE_UV_RECT), and its vertex shader,
    <name>, doesn't read it (...)`; `particle_shadow is set, and a lit particle shader, <name>, doesn't read its map
    (...)`; `particle_shadow is 2, and a scene shader, <name>, ...`; `radiance_cascades.source_tops is on, and the
    radiance cascades' trace shader, <name>, doesn't read the sources' tops (...)`; `Scene views need vertex shaders
    that write the clip distance, and the vertex shader, <name>, doesn't write it (...)`;
  - a shader that can't be read, which was its path alone: `A shader file, <name>, is missing or empty: <path>` (the
    scene's shaders and compute shaders, the canvas's, the radiance cascades'). The canvas's HDR encode passes it on:
    `BTBHGPUWindowHDRState.message` (`hdr_encode_error`, 96 bytes) now reads `The HDR encode is unavailable (A shader
    file, production_hdr_encode.frag.spv, ...`, where it used to hold the folder's start. The canvas's coverage shader,
    which replaced that message with its own, path last: `A one-channel texture (an R8 font atlas) needs the coverage
    shader, <name>, and it is missing or empty: <path>`. The scene's two lookup tables beside the shaders (SMAA's, the
    BRDF's): `A lookup table's file, <name>, is missing or not its size: <path>`;
  - a texture array's layer, a file the host names: `Texture array: layer <n>, <name>, can't be read: <path> (<SDL's
    error>)`, or `... is empty: <path>` and `... can't be read whole: <path>` when SDL gives no reason (SDL's error is
    cleared for the read and put back when the layer reads, so a stale one isn't given), `... can't be decoded: <path>
    (<why>)`, and `Texture array: layer <n>, <name>, is <w>x<h>, and the first layer, <name>, is <w>x<h>: <path> (the
    first: <path>)` (was the path second and the reason or the first layer after it).

  Not the renderer's words, and not changed: SDL's own `Couldn't open <path>`, which a single texture's or a font's
  read passes on unchanged as its report's message, still ends with the path.
- **The smokes hold at any path length:** `Tests/btbh_gpu_smoke_message.h`'s `smoke_message_names(message, capacity,
  path)` is true when the message holds the path whole; or when the message filled its capacity (255 characters of 256),
  names the file (the part of `path` after its last separator, taken as `btbh_gpu_path_name` takes it, anywhere in the
  message: the refusal names it first) and ends with the path's first characters (at least 32: every such message says
  what it is about in fewer than 223). So a cut message must name the right file and the folder as far as it kept it;
  one without the file's name fails, and says on stderr whether it names another file or was cut before the name; an
  empty path fails. A smoke checks the file's name where the message puts it first, and the path with the helper: the
  lean smoke (its three refusals), the height lift smoke (2), the lit particle smoke (8), the cover smoke (its two
  folders, and the missing shader's text without "cover shader is"), the world detail smoke (4, the texture array's two
  among them), the prewarm smoke (2), the SSR half smoke, the distortion smoke, the volumes smoke (2), the views smoke
  (its refusal helper; the clip distance by `old.paths[0]`), the SDF terrain smoke and the RC tops smoke's old-shader
  run (now given its folder). The font smoke's canvas refusal names a fixed relative path and is unaffected.
- **Proof (Windows, Vulkan):** a build folder named for it,
  `%LOCALAPPDATA%\btbh-wt-0271-mac-long-build-folder-pad-0123`, where the lean refusal is 255 characters as on the
  Mac. At `441444d8`: 64 of 73 tests pass; the lean smoke fails at line 2555 exactly as on the Mac, and so do the
  cover, world detail, height lift and lit particle smokes, each with its `_runs_verify` run (9 failures). With the
  fix: 73 of 73, the refusals cut at 255 and naming the file (`...: production_model_lean.frag.spv, the lean scene
  shader, is missing (build the shaders from 0.24.0 or later):
  C:/Users/.../btbh-wt-0271-mac-long-build-folder-pad-0123/generated/btbh_gpu/shaders/../btb`). `check.ps1` in
  `btbh-wt-0271-mac`: 73/73.
- **The helper refuses a wrong file (after the review):** the long folder's real cut refusals (10 of them:
  the lean, lift, lit particle, particle shadow, UV rect and table ones), each checked against its own path and a
  sibling's in the same folder: every own path named, every sibling refused. A harness of the cases the review raised
  (built against the helper of `3c1fa634` and the new one): a cut name-first message against a wrong file of its
  folder, a path-last message cut before the name (against its own file and a wrong one), an empty path, and a path
  alone cut at 255. The old helper took all six; the new one refuses them, and still takes the right file, a
  255-character path held whole and a name-first message cut in a 262-character path. A 254-character message (not
  cut) still has to hold the whole path.
- **The Mac reruns** `tools/check.sh` in a build folder under its TMPDIR (the one that failed): every smoke, the lean
  smoke and its `_runs_verify` run among them.

#### 2. swiftbuild can't link BTBHRendererTests
- **Cause:** `HandlePoolTests.swift` declared `btbh_handle_generation_advance` itself (`@_silgen_name`) and called it;
  the core defines it with `visibility("hidden")` (since `a6029dc1`). SwiftPM's native build links the core's objects
  into the test bundle, where a hidden symbol still resolves; swiftbuild, Swift 6.4's default, links the bundle against
  the core across an image boundary, where it doesn't.
- **Fix (decided here: no export to hosts):** the rule moves to the core's private header
  `Sources/BTBHRendererCore/btbh_handle_generation.h` as a static inline function, which `btbh_renderer_core.c`
  includes (the core exports no symbol for it; the code is the same). A new C target,
  `BTBHRendererCoreTestSupport` (`Tests/BTBHRendererCoreTestSupport`, in no product, a dependency of
  `BTBHRendererTests` only), compiles the same header into `btbh_renderer_core_test_generation_advance`, which the two
  generation tests call. Nothing a host links exports it. One test more, through the public calls alone: a released
  slot comes back with its generation one higher.
- **Proof here, the native build only:** the handle tests 9 of 9 and the suite (below). This machine's Swift (6.2.3,
  Windows) takes `--build-system swiftbuild` but can't build this package with it at all: it loses the backslashes of
  the module maps' paths (`module map file 'C:Usersduke4e...BTBHRendererCore.modulemap' not found`), drops the GPU
  core's header search paths (`'SDL3/SDL.h' file not found`), and its build service crashed (0xC0000374); and the
  Windows core never hid the symbol (`visibility` is under `__GNUC__`), so the failure can't be reproduced here either.
- **The Mac reruns** `swift test` with Swift 6.4's default build system (swiftbuild) and with `--build-system native`.

#### 3. The radiance cascades' blocked-light test on Metal
- **Cause:** `testRadianceCascadesReuseRegisteredLightForIndirectColor` checks that a red omni light reaches the slab
  through the radiance cascades (the centre's indirect red above 20 and twice green and blue), and that a caster
  between the light and the slab dims it (`cubeBlockedRed < red - 12`). The caster takes about 5 % of the light at the
  centre on both backends: 243 to 230 on Vulkan here (four runs, the same each time: both frames invalidate the
  cascades' history), 243 to 231 on Metal. A margin of 12 sat on Metal's drop and a level under Vulkan's.
- **Fix:** the margin is half the smaller drop, 6 levels (`blockedMargin`): clear of both backends and of a level of
  rounding between them, while a caster that blocks nothing (two identical frames) still fails it. The first frame's
  checks are unchanged.
- **Proof:** on Vulkan it passes (243, 230). The Mac must run it (`swift test`) to see 231 pass.

#### Checks
On Windows 10 (Vulkan, RTX 3070 Ti):
- `check.ps1` in `btbh-wt-0271-mac`: 73/73, 117 shaders (SPIR-V and MSL), the public headers C11 and C++17; again
  after the review's fixes and after the delta review's: 73/73, 117 shaders, the headers.
- The long build folder (item 1): 64/73 at `441444d8`, 73/73 with the fix, 73/73 after the review's fixes and 73/73
  after the delta review's (each run in two parts: it paused while another session held the perf lock), with no "cut
  before the file's name" line from any smoke. The texture array's and the canvas coverage shader's refusals there
  name the file first (`Texture array: layer 3, world_detail_table_layer_3.png, is 16x16, and the first layer,
  world_detail_table_layer_0.png, is 32x32: C:/...`); `btbh_gpu_path_name` and the smokes' helper on a separator at
  the end, a path of separators only, NULL and a texture array's refusal cut in a 201-character folder: as wanted.
- The Swift suite (GPU tests on, the native build system): 309 tests, 2 skipped, 0 failures, before the review's fixes
  and again after each review's.
- clang 19.1.5 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__` (a wrapper that includes `SDL3/SDL.h`
  first), with `-D_CRT_SECURE_NO_WARNINGS -Wno-language-extension-token` for this host's MSVC headers and the scene's
  `__forceinline` (its `_MSC_VER` branch, which no Apple build takes), and `-Wno-unused-function` for the canvas's
  `stb_image_write.h` as before: `btbh_gpu_scene.c`, `btbh_gpu_fsr3.c`, `btbh_gpu_canvas.c`,
  `btbh_gpu_radiance_cascades.c`, `btbh_gpu_texture.c` (with `btbh_gpu_internal.h`), the twelve changed smokes,
  `btbh_renderer_core.c` and the test support's file, 38 of 38 clean; MSVC `/W4 /WX` builds the CMake ones.
- After the second delta review (the texture array's empty layer, the smokes' helper's stderr, wording): `check.ps1`
  73/73, 117 shaders, the headers; the world detail smoke (now with an empty layer file, refused as `Texture array:
  layer 1, empty_layer.png, is empty: <path>` with no stale SDL error, and SDL's error put back after a load that
  reads) and the font smoke again, both passing; strict clang on the changed files, 16 of 16 clean.
- Pixel identity on `3c1fa634` (the coordinator's): 0 px in all 4 modes, 0 run-verify mismatches; both reviews' fixes
  change messages and tests only.
- Not run: anything on Metal, and swiftbuild (item 2).

The Mac ran them for the release, on the candidate: `tools/check.sh` 75/75 in its default `TMPDIR`, and the Swift suite
309 tests with 0 failures with swiftbuild and with `--build-system native` (0.27.1's head above).

### A soft fade on the unlit pipeline

On `feature/0.27.1-soft-fade` (from `release/0.27.0`'s `441444d8`, the 0.27.0 candidate), for Be The Bullet Hell v2's
fire pass: a batch bit that gives the fast unlit shader the lit particle's soft fade. One flags2 bit and one `HAS_`
macro are new; no struct changed (the batch keeps its 288 bytes); a host that doesn't set the bit draws byte for byte as
0.27.0 (proofs below). Shaders: 2 new (119). The fast unlit shader's source changed (the new variants are its source
with a define); the 117 existing shaders' compiled outputs (SPIR-V, MSL, reflection) are 0.27.0's byte for byte.

Why: v2's flames, smoke and dust cards (unlit premultiplied or added sprites on the fast unlit shader,
`production_model_unlit.frag`) cut a straight line where they stand in the street or a wall. The renderer's soft fades
were a surface variant's (`SOFT_PARTICLE`, which takes the batch off the fast unlit shader onto the full scene shader)
and the lit particle's (lit). v2's bar: one depth read a pixel, at most 0.05 ms at 4K for about 600 fire cards, at most
0.02 ms on the Deck preset.

#### The decision: a new bit, not `SOFT_PARTICLE` on the fast unlit shader
- `SOFT_PARTICLE` (surface variant 6, its fade in `surface_parameters0.x`) is the existing flag and parameter. Honouring
  it on the fast unlit path would move every existing unlit see-through `SOFT_PARTICLE` batch from the full scene shader
  to the fast one, which changes its pixels: the full shader's unlit path adds the point lights and flashes, the dark
  scene's darkening and spot, unlit 2 and 3's sun shadow (v2's soft smoke is unlit 3) and the texture LOD bias under the
  temporal upscalers, none of which the fast shader has. It would also change, for those batches, what
  `IN_VOLUMES`, the cover bits and `KEEP_CASCADES_LOOK` do: each is defined on the batches the fast unlit shader draws
  (no surface variant). So it isn't "simply honoured": it is a new look for an old flag, on batches drawn today (v2's
  soft smoke; CHIMERA draws `SOFT_PARTICLE` too).
- So a new bit, `BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE` (flags2 bit 6, the first free one; bit 7 stays free), with the
  fade's distance in `surface_parameters0.x`: on a batch of surface `NONE` that field is unused, and it is the field and
  unit `SOFT_PARTICLE`'s and `LIT_PARTICLE`'s fades take. `BTBH_GPU_SCENE_HAS_SOFT_FADE`; Swift's `soft_fade` surface.
- The curve is `LIT_PARTICLE`'s: f = saturate((s - d) / x), d the fragment's distance from the camera from its pixel and
  depth through the inverse view-projection (the world as drawn, bent by `world_curvature`), s the distance pass's at
  that pixel, measured the same way. `SOFT_PARTICLE`'s d is the flat world position's, which drifts under a bend
  (measured below).
- The depth source is the existing distance pass (`production_scene_distance.frag`, an R32F target at the render size,
  one depth read a pixel, a view each): the transparent pass holds the depth as its depth attachment, so it can't sample
  it, and the pass is what soft and lit particles and refraction already share. Each faded fragment reads it once.

#### Added
- **`BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE`** (64). Where the batch draws with the fast unlit shader (unlit, drawn in the
  transparent pass, surface `NONE`, no world detail with a texture, no table with `map_layers`; without the radiance
  cascades, or under additive cascades with `KEEP_HBAO` and without `KEEP_CASCADES_LOOK`), it fades over
  `surface_parameters0.x` render units where it meets the opaque scene behind it.
  - **By the blend:** `ALPHA`, and `ADDITIVE` with `transparency_enabled` (both weigh the colour by the alpha), fade the
    alpha; `PREMULTIPLIED_ALPHA`, and `ADDITIVE` without `transparency_enabled`, the colour and the alpha; `MULTIPLIED`
    takes the colour toward white (c f + 1 - f). `alpha_cutoff` is taken before the fade, as without the bit. The
    reactive mask of FSR 3 and the phone TAAU comes from the faded alpha: it falls with the fade for every blend but
    `MULTIPLIED`, whose alpha goes toward 1 with its colour, so a multiplied card is marked more reactive (up to fully)
    where it fades out (its colour is right; v2's fire is premultiplied).
  - **Where f is 1** (x or more in front of the scene, over the background) the fragment is as without the bit, to the
    byte (a branch: the fade's arithmetic runs only on the band). `x` 0 or less: no fade, the pixels as without the bit.
  - **Views** (`present_views`, target views): each view's camera and distance. **FSR 3 and the phone TAAU:** the jitter
    is in the fragment's depth and in the distance alike. **Fog:** as without the bit. **`IN_VOLUMES`** on a frame with
    volumes: the fade, then the media in front of the card; **`BEFORE_VOLUMES`:** it fades in that pass. The scene has
    no multisampling (one depth a pixel).
  - **Ignored, never refused**, where the fast unlit shader doesn't draw the batch: a lit batch, any surface variant
    (`SOFT_PARTICLE` and `LIT_PARTICLE` keep their own fades), the opaque pass, a textured world detail or a table with
    maps, and under cascades that take the scene shader. The batch then draws, and prewarms, as without it. The run key
    compares the bit (as `IN_VOLUMES`'s): a flagged batch never continues an unflagged one's run.
- **Shaders:** `production_model_unlit_soft.frag` and `production_model_unlit_soft_volumes.frag`, the fast unlit
  shader's source with `BTBH_SOFT_FADE` (and `BTBH_IN_VOLUMES`): the scene's distance after its textures (t3; t8 with the
  volumes'), read at the pixel through the fallback's nearest, clamped sampler (`SampleLevel`, not `Load`: a texture only
  loaded is reflected as a storage texture), and the fade's block after its blocks (b2; b3): the view's inverse
  view-projection and camera, 1 / the render size, the fade, whether it fades, and the blend's way. The fast unlit
  shader's source gained the `#if BTBH_SOFT_FADE` parts; its own outputs and its `_volumes` sibling's (SPIR-V, MSL,
  reflection) are byte for byte 0.27.0's.
- **Pipelines** of their own (`BTBHGPUSceneSoftFadePipelines`: [static, skinned, lifted][plain, volumes][temporal or
  not], the transparent pass's targets alone, 54 KiB of pointers a scene runtime that draws a flagged batch), made by
  the first flagged batch the fast unlit shader draws, or a prewarm with one. Such a batch takes the soft pipeline alone
  (nothing else draws it). The distance pass's pipeline (and its views' one) is made by a present or prewarm with a
  flagged batch whose `x` is above 0: prewarm with the fade the frames use.
- **The distance pass runs** on a frame with a flagged batch the fast unlit shader draws, `x` above 0, that the call's
  `scene_visibility` lets in and whose file is there (as before, also for soft and lit particles and refraction: a frame
  with one of them pays it once). Without a distance (its pipeline couldn't be made) the batch draws unfaded, as a soft
  particle does.
- **A host without the files** (shaders from before 0.27.1, a build that leaves them out, or a shader folder whose path
  is too long to name them): the flagged batch draws as without the bit, to the byte (its fast unlit pipeline), **with
  no distance pass for it** and nothing else made, and one warning in SDL's log names the file (category RENDER at WARN,
  which SDL leaves out by default: `SDL_LOGGING=render=warn` shows it); SDL's error is left as the host set it. Each
  scene runtime (the window's frames, its renders into targets, each kept target view) looks for both files with its
  first frame (or prewarm) that draws a flagged batch, and counts its batches again after the look, so that frame runs
  no distance pass for a batch whose file is missing either; it looks for each file again before it makes a pipeline
  from it, so a file removed later falls back too (a file found missing stays so for the runtime). A present never fails
  for it.
- **Swift:** a surface shader named `soft_fade` (`u_fadeDistance`, default 0.5) gives a material no surface variant and
  the bit (`GPUSceneSurfaceProjection.batchFlags2`), so an unlit see-through material keeps the fast unlit shader and
  fades; `soft_particle` is unchanged. The scene backend writes the batch's `flags2` from it (0 for every other
  surface, as before).
- **The smoke** `btbh_gpu_scene_soft_fade_smoke` (and its `_runs_verify` run; in `check.ps1`'s and `check.sh`'s GPU
  lists) and **the frame bench's** `fire-off`, `fire`, `fire-soft` modes with `+dist` and `+plaza` (below).

#### Changed
- `btbh_gpu_scene_flags_smoke`: flags2 bit 6 is no longer an unknown bit (the present and the prewarm take it on its
  opaque batch, where it is ignored); bits 1 and 7 stay refused. `btbh_gpu_scene_order_test`: the bit's value, that it
  is its own, the batch's 288 bytes and `flags2`'s offset 254 (64-bit), and the run key parting a flagged batch.

#### Proofs (Windows, Vulkan, RTX 3070 Ti)
- **Identity against `441444d8`** (the same tooling as 0.27.0's: the eleven image smokes, their images compared pixel by
  pixel against a build of `441444d8`): **0 pixels differ** in all ten runs (plain, shared meshes, runs off, runs
  verify, each also through `present_views`; plain and verify with the cost log and its pass frames): 421 images,
  19,113,856 px each, every run-verify window 0 mismatches; after each of the two reviews' fixes the eight runs
  without the cost log again, 0 px each.
- **Shaders:** `441444d8`'s 354 outputs (117 shaders' SPIR-V, MSL and reflection) byte for byte, `production_model_unlit.frag`
  and its `_volumes` sibling among them; 6 new files. The new reflections: 4 samplers and 3 blocks (`_soft`), 9 and 4
  (`_soft_volumes`); their MSL gives every texture, sampler and buffer its own index (0-3 / 0-8, 0-2 / 0-3).
- **The smoke** (`btbh_gpu_scene_soft_fade_smoke`, 33 checks; a card of 1 unit standing 0.6 into a floor, a fade of 0.5,
  128 x 128): the fade against the CPU's over 200 fading pixels, at most **0.0118** (premultiplied), 0.0079 (additive),
  0.0121 (additive without transparency), 0.0138 (straight alpha), 0.0109 (multiplied, over a light floor), and with the
  card's alpha at 0.5: 0.0206 (straight alpha), 0.0146 (additive), 0.0113 (premultiplied); the 1,800 pixels it leaves
  whole and every pixel off the card the same to the byte as unflagged, each blend. **Lifted** (0.3 by a heightfield,
  `production_model_lift.vert`) and **skinned** (the fixture's quad at its clip's end, its joint raised:
  `production_animated_model.vert`), each standing where only its own vertex shader puts it: 144 fading pixels each,
  0.0125, the rest 0 px (a soft pipeline given `production_model.vert` for the lifted card fails it). **Against the lit
  particle's fade** (the same card as a `LIT_PARTICLE`, the same `x`): at most 0.0172 flat, **0.0192 with the world bent
  at 1/30** (`SOFT_PARTICLE`'s 0.0434 there, from the flat position). To the byte as without the bit: `x` 0, a lit
  particle, a `SOFT_PARTICLE`, a lit see-through card, an opaque unlit card, non-additive cascades, `KEEP_CASCADES_LOOK`
  under additive cascades with `KEEP_HBAO` (0 px each); additive cascades with `KEEP_HBAO` fade (0.0118). Fog 0.0177;
  `IN_VOLUMES` 0.0180 and `BEFORE_VOLUMES` 0.0188 (analytic volumes, window frames); two views through `present_views`,
  a low and a high camera, 0.0112 and 0.0117, each half against its own camera. Over 8 still frames: **the phone TAAU
  0.0366**, 0 px elsewhere; **FSR 3 0.1036** (its RCAS sharpens the ramp's ends, as any gradient's), 48 whole pixels and
  2 off the card within 2 levels (RCAS's taps). Prewarm: into a target, 13 pipelines and 26 shaders, then the renders 0
  and 0; the window under FSR 3, its frames after its prewarm 0 and 0. **Without the files** (a copy of the 354 other
  outputs in a folder of the run's own, removed after): into a target and in the window's frames with analytic volumes
  and `IN_VOLUMES`, the flagged card's frames make **0 pipelines and 0 shaders** more than the unflagged card's
  (0.27.1's first cut made the distance pass's pipeline there, 1 and 2, and ran the pass every frame: the check fails on
  it), draw as unflagged (0 px), and leave the host's SDL error as it was; with the plain file alone missing, a fresh
  runtime's first flagged render makes 0 and 0 more too (the fix's first cut made the distance pass's pipeline there
  once). Runs: two flagged cards in one run and an unflagged one after them, each flagged card's fade counted on its own
  (160 and 200 px, 0 outside their bands), 0 px differ on the unflagged one; its `_runs_verify` run 0 mismatches.
- **`tools/check.ps1`: 75 of 75** (`441444d8`'s 73, the smoke and its `_runs_verify` run), **119 shaders**, SPIR-V and
  MSL present, the public headers C11 and C++17.
- **The Swift suite:** 308 tests, 2 skipped, 0 failures.
- **clang 19 `-Wall -Wextra -Wpedantic -Werror`, native and as `__APPLE__`:** `btbh_gpu_scene.c`, the smoke, the frame
  bench, the order test and the flags smoke, 10 of 10 clean; MSVC `/W4 /WX` builds them.

#### Performance (this desktop; not the Deck's, not a phone's)
The frame bench's fire (`btbh_gpu_frame_bench`, above): the city of 2,001 draws, with `+close` (v2's camera scale) and
`+plaza` (no building hides the fire), and 600 premultiplied unlit cards in 12 fires, five hidden windows interleaved in
one process (`fire-off`, `fire`, `fire-soft`, and the last two with `+dist`), 90 rounds of 8 frames, run twice (the
second with the windows reversed), under the machine's perf lock on a quiet GPU (RTX 3070 Ti, Vulkan). The cost log's
`transparent_ms` (the distance pass and the transparent pass) from the split frames; each round's difference between two
windows, its median over the rounds and a 90 % bootstrap interval:

| | v2's 4K High: 3840 x 2160 from 2560 x 1440 (FSR 3) | the Deck preset: 1280 x 800 from 960 x 600 (FSR 1) |
| --- | ---: | ---: |
| the cards' quads (before the depth test) | 10.8 M fragments, 2.9 a render pixel | 1.9 M, 3.3 a render pixel |
| the 600 cards, unflagged (`fire` - `fire-off`) | 0.184 ms | 0.022 ms |
| **the bit on** (`fire-soft` - `fire`): the distance pass and the fade | **+0.036 ms** [+0.033, +0.041] (budget 0.05) | **+0.010 ms** [+0.007, +0.013] (budget 0.02) |
| the bit on with the distance pass already in the frame (`+dist` both) | -0.002 ms [-0.005, +0.003] | +0.002 ms [0.000, +0.003] |
| the distance pass and `+dist`'s one soft card (`fire+dist` - `fire`) | +0.044 ms | +0.015 ms |
| the whole frame (`gpu_ms`, `fire-soft` - `fire`) | +0.032 ms of 4.36 | +0.011 ms of 1.22 |

So the bit's cost is the distance pass where nothing else runs it; the fade itself doesn't show beside the cards' own
blending (most likely hidden under it: 600 cards at about 3 fragments a render pixel, blended into RGBA16F, against one
R32F read and a matrix a fragment). At **native 4K** (3840 x 2160 rendered, `4k-native`, 24.1 M card fragments; 30
rounds, the reversed run alone: the forward one was disturbed) the bit costs **+0.085 ms** [+0.078, +0.097], **about 70
% over v2's 0.05 ms bar**: the distance pass is a fixed cost of the render size, 2.25 times 1440p's pixels. On frames
that already run it (v2's lit smoke) the bit costs about nothing there too (-0.003 ms); a native 4K frame with fire and
no smoke pays the 0.085 ms. (Measured on `18fb76be`; the later fixes change no draw on a frame whose files are there.)
**Not slower without the bit:** the same bench source built against `441444d8`'s library and this one, two windows
(`fire` and the plain city), alternating three times at each preset (30 rounds each, the cost log): `transparent_ms`
0.1077 / 0.1061 ms (Deck) and 0.2772 / 0.2763 ms (4K), `gpu_ms` 1.213 / 1.202 and 4.162 / 4.185 (10th percentiles 4.132
/ 4.138); the CPU's geometry encode (`BTBH_FRAME_BENCH_CPU=1`, six alternating runs a build at the Deck preset) 10th
percentiles 0.360 / 0.361 ms with the cards and 0.354 / 0.363 ms without (this machine's process-to-process medians move
between 0.37 and 0.64 ms with its clocks). Without the bit the GPU runs the same shaders, pipelines and bindings; the
CPU adds one bit test a batch in the frame's setup and its pipelines' pass.

#### Known
- **The distance pass is the fade's fixed cost** on a frame where nothing else runs it (no soft or lit particle, no
  refraction): one fullscreen pass a view at the render size (above). In v2's burning frames the lit smoke already runs
  it; a fire without smoke (a jet) pays it alone.
- **The fade is against the opaque depth only:** see-through layers write no depth, so a card in front of water, a
  decal or another card fades against what lies behind them, as `SOFT_PARTICLE` and `LIT_PARTICLE` do.
- **Under the radiance cascades without `KEEP_HBAO`** (or not additive), and on a batch with `KEEP_CASCADES_LOOK`, the
  cascades' scene shader draws the batch and the bit is ignored: a hard edge there. v2's post sets `KEEP_HBAO`.
- **FSR 3's RCAS** sharpens the ramp's ends as it does any gradient (the smoke test: up to 0.10 off the curve, against
  0.04 under the phone TAAU and 0.012 without a temporal upscaler).
- **The run key compares the bit everywhere:** on an opaque batch (where it is ignored) a flagged batch still parts a
  run of unflagged ones in the opaque, shadow and cascades' source passes, costing a draw's binds. Set it on the
  see-through cards only.
- **Tested on NVIDIA only:** "to the byte" for the pixels the fade leaves whole is the soft variant's own compiled
  program matching the fast unlit one's there (a branch skips the fade); other GPUs are still to run.
- **The bit's pipelines** take a set of their own (54 KiB of pointers per scene runtime that draws a flagged batch:
  the window's, its renders into targets', each kept target view's; made by the first flagged batch); a prewarm that
  leaves the bit (or a fade above 0) off its fire kind leaves them, and the distance pass's, to the first burning frame.
- **`MULTIPLIED` raises the reactive mask as it fades** (its alpha goes toward 1 with its colour): under FSR 3 or the
  phone TAAU a multiplied card's fading edge is marked up to fully reactive. Its colour is right; no consumer fades a
  multiplied card today.
- **One file there and the other missing** (a broken install, not a build that leaves both out): a batch with
  `IN_VOLUMES` counts for the distance pass if either file is there (the recount doesn't look at the frame's volumes),
  so on a frame where it takes the missing one the pass runs for nothing: with the plain file missing, every render into
  a target and every window frame without volumes; with the volumes file missing, a window frame with volumes. A batch
  without `IN_VOLUMES` counts only with the plain file there, from the runtime's first frame on (the smoke checks it).
  With both missing, or both there, the pass runs exactly when something fades.
- **The curve is the lit particle's, not `SOFT_PARTICLE`'s:** where both are used on one effect under a bend (v2's soft
  smoke beside the fire), they differ by a few hundredths at the line (the smoke test: 0.04 at a bend of 1/30).

#### Run for the release

v2 ran the Mac's checks, the Windows gate and the phone's A/B for the release, and picked its distances; the results are
in 0.27.1's head above. Untried: iOS (the fire's fade on an iPhone) and a real Steam Deck (v2 measured its Deck preset
on the desktop).

- **v2, the Deck preset on a real Steam Deck** (its fire pass with the bit, the Deck's frame and the cost log's
  `transparent_ms` with and without it, with and without smoke): this desktop's numbers can't stand for its APU.
- **v2, the phone (Xiaomi 12X, Adreno 650):** the same A/B; the distance pass is a full-screen R32F write and read on a
  tile GPU, its cost there unmeasured (the lit smoke already pays it where it burns).
- **v2, the Mac and iOS:** `tools/check.sh` on the Mac (the two new metallibs, the smoke's Metal path) and the Swift
  suite there; the fire's fade on Metal. The MSL was generated and read here, never compiled to a metallib.
- **v2's look:** the fade's distance for its flames, soot and dust (0.3 to 0.6 render units as a start), at its camera
  heights.

#### v2: to adopt it (ADOPT)
- **Pin and shaders:** `renderer.pin` to the release; `tools/build_shaders.py` reads CMake's list and builds the two new
  files (`production_model_unlit_soft.frag`, `production_model_unlit_soft_volumes.frag`) beside the others. **Nothing
  new for `NO_METALLIB`:** they are the fast unlit shader's source with a define, using only what
  `production_model_unlit_volumes.frag` and the lit particles already compile to metallib (a 2D texture through a
  sampler with `SampleLevel`, one more block), and their MSL gives every resource its own index. Keep 0.27.0's three
  TAAU shaders (`production_taau_resolve_mask.frag`, `_resolve_boxes.frag`, `production_taau_silhouette.frag`) in
  `NO_METALLIB`. If the Mac's metallib step fails on the two new files, add both names there: the flagged cards then
  draw with their hard edge on Metal (one warning in SDL's log, shown with `SDL_LOGGING=render=warn`; no distance pass
  for them; nothing else changes: the smoke's missing-files check counts what is made), and say so to the renderer.
  Leave out both or neither: with one of them there, an `IN_VOLUMES` batch may still run the pass for nothing (Known).
- **Bindings:** regenerate for `BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE` (64) and `BTBH_GPU_SCENE_HAS_SOFT_FADE`; no struct
  changed (`flags2` is the byte v2 already writes).
- **`Material`** (`v2-platform/src/gpu.rs`): a `soft_fade: f32` (0: off). Where v2 builds the batch: with it above 0 and
  `surface` 0, `flags2 |= BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE` and `surface_parameters0[0] = soft_fade`. Put it in
  `Material`'s run key and hash (the two `last`/`mix` words beside `keep_look` and `in_volumes`), so a flagged draw
  never merges with an unflagged one in v2's own lists.
- **Fire** (`v2-render/src/fire.rs`): `FireTex::sprite` (and so `flat`) sets `soft_fade` (a start: 0.3 to 0.5 render
  units for the flames, 0.6 for the soot, the lit smoke's `SOFT_FADE`); the smoke's and dust's unlit cards likewise.
  Under v2's additive cascades the fire keeps the fast unlit shader (`POST_FLAGS` has `KEEP_HBAO`, and the fire sets no
  `keep_look`), so it fades there too; a draw with `keep_look` takes the cascades' scene shader and ignores the bit.
- **Prewarm:** `PREWARM_EXTRA`'s fire kind (blend 3, unlit, no culling) must carry the bit and a fade above 0 for the
  prewarm to make the soft pipeline and the distance pass's (the kind's template then needs `flags2` and
  `surface_parameters0[0]`, or the fire's own draws in the prewarm's batches). Without it the first burning frame makes
  them lazily (a pipeline or two, the hitch v2's fire kind had before it was prewarmed).
- **A/B:** the bit off draws 0.27.0's fire to the byte; the cost log's `transparent_ms` holds the fade and, on a frame
  with no smoke, the distance pass.

## [0.27.0] — 2026-12-03

0.27.0: Be The Bullet Hell v2's Android start, and a temporal upscale for phones. Three parts: the start (a process-wide
pool for a load's texture decodes, NEON for stb's JPEGs on arm64, and the canvas's pipelines in the scene prewarm); a
temporal upscale at the render size for phones (`BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE`); and a Vulkan pipeline cache in a
file the host names, with an SDL patch the repository carries (`patches/sdl-vk-pipeline-cache.patch`,
`-DBTBH_SDL_PATCH_PIPELINE_CACHE=ON`) until SDL has its own (libsdl-org/SDL#11629). On v2's Xiaomi 12X the bodies step
goes from 790 ms (0.26.1) to 596 ms, and the title prewarm from 5.0 s to 1.53 s with an empty cache file and 0.13 s with
a warm one (tap-to-menu 4.1 s and 2.7 s). New: one upscale mode, one struct byte (`BTBHGPUScenePost.taau_flags`, the old
reserved byte; the struct stays 432 bytes) and its two flags, one prewarm flag (`BTBH_GPU_SCENE_PREWARM_NO_CANVAS`),
`btbh_gpu_device_create_ex` with `BTBHGPUDeviceOptions` and the cache's status and save calls, and their `HAS_` macros.
A host that uses none of them renders as before; a window's first prewarm makes 8 more pipelines (the canvas's).
Shaders: 117 (three new, the phone upscale's; no metallib for them, so on Metal that mode runs as LINEAR).

The renderer's checks on the merged release (`441444d8`, on 0.26.1): on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 73/73,
the Swift suite 308 tests (2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode,
0 px different, 0 run-verify mismatches, the same through `present_views` with one view; on the candidate before the
smokes' test-only fixes (`aadc6a8c`) also with the cost log and its pass frames, the SSR half flag,
`BTBH_GPU_UPLOAD_BATCH=0` and `BTBH_GPU_DECODE_THREADS=0`. With the patched SDL: `check.ps1` 73/73 and identity 0 px
with the cache unset, cold and warm (a 15.3 MB file). Each part had an independent review and delta reviews, all fixed
before the release. Under heavy machine load the release check found two smokes timing what they shouldn't (the decode
pool's and the pipeline cache's; fixed in the tests, the cache's with a test-only clock), and an NVIDIA driver crash
(`nvoglv64.dll` 32.0.16.2114, on a thread of its own) when one process makes and ends some 40 devices, which the cache
smoke now avoids by keeping one alive.

Be The Bullet Hell v2 adopted it (its branch `n34-renderer-027`) and ran the release's guards:
- Xiaomi 12X (Android, Adreno 650; on the charger, 31 °C, the GPU capped at 525 MHz, not rebooted), on the candidate
  `aadc6a8c` (the smokes' fixes since change no library behaviour): no error line, and no pipeline or shader made after
  frame 0 in any run. **The start** (no cache file), three cold starts each, alternating: the bodies 587-630 ms with the
  default 2 decode workers (median 596; Round 11's diagnostic ~606, 0.26.1's 790), 704 ms with
  `BTBH_GPU_DECODE_THREADS=0`, 596 with 4; the JPEGs through NEON on the calling thread 157-161 ms against Round 11's
  235.7 on stb's C path; the share cache 72 decodes of 72 distinct images, none twice; frame 0 makes no canvas pipeline,
  and the prewarm makes 138 in 4.96-5.03 s. **The pipeline cache**, on the patched `libSDL3.so`: empty, the prewarm 1.53
  s and tap-to-menu 4.1 s, then saved (482,222 bytes, about 1 ms); warm, loaded in 0.9-1.9 ms, the prewarm 0.13 s,
  tap-to-menu 2.7 s, and not written again (the cold and warm files byte for byte the same); a simulated driver update
  and a file from another renderer version rejected, then cold and saved again; v2's own file through
  `btbh_gpu_device_create_ex` the same, its save on going to the background "unchanged". The save at quit is untried
  (MIUI blocks adb's input).
- Xiaomi 12X, **the phone upscale** (stage 2 by day, phone Low, render scale 0.5, HBAO and SSR off; LINEAR 33.3 ms in
  the stage's fast state): the upscale's own passes 3.35-3.39 ms for the largest moving body's silhouette, 2.16-2.22 ms
  for its boxes, 3.52-3.55 ms for every moving body's silhouette and 2.23-2.28 ms for their boxes, all under v2's 4-5 ms
  bar. Over LINEAR: the largest body's silhouette +5.0 ms in the fast state and +3.0 in the slow one, its boxes +1.9-2.1
  ms in the slow one (the frame bar of about 36 ms isn't met in the fast state, where LINEAR is already 33.3). The kaiju
  solid with no ghost in all four, standing and moving; the glass grid and the far plaza smooth where LINEAR is jagged.
  The prewarm makes 137 (silhouette) or 134 (boxes) against LINEAR's 128. The 2,000-shot sandbox, the silhouette over
  LINEAR: the GPU +2.5-3.0 ms, the CPU's rest (the pick with it) about 1 ms at most, within the runs' noise. v2's phones
  default to the largest body's boxes (`BTBH_GPU_SCENE_TAAU_MOVING_BOXES`).
- The Mac (Metal; Xcode 27.2, Swift 6.4.2): `check.sh` 73/73 on `441444d8` (in a short build folder: in macOS's long
  `TMPDIR` a message of 255 characters cuts the file name the lean smoke looks for, a test fix in 0.27.1), the Swift
  suite 306 of 308 with `--build-system native` (the one failure, a radiance cascades margin, the same on 0.26.0; Swift
  6.4's default build system can't link the tests, also since before 0.27.0; both fixed in 0.27.1); v2's JPEGs through
  NEON against stb's C path: 18 files and 1 embedded, 0 differ (`STBI_NEON` stays); v2 to its menu: the bodies in 147
  ms, the prewarm 177 pipelines in 33.7 ms, nothing made at frame 0.
- Windows: v2's 1,759 tests, its pixel comparison against 0.26.1 with no difference that holds across runs, and the
  phone upscale forced on: nothing made after frame 0, the same world, the kaiju solid. v2 leaves the pipeline cache off
  on Windows (NVIDIA's own disk cache: a 61 ms prewarm, against 55 ms warm and 231 ms cold with the file).
- The iPhone Air (Metal), v2's release build on `aadc6a8c` to its menu: the bodies in 203 ms (72 decodes of 72 distinct
  images), the prewarm 197 (131 graphics pipelines) in 36.7 ms, nothing made at frame 0 or after, no error line. Still
  to run: the NEON check's test binary on the phone (below).

### The start

On `feature/0.27.0-start` (from master's `96d691f8`: v0.26.1 and a CONSUMERS commit), for Be The Bullet Hell v2's
Android start: the production form of Round 11's diagnostic (`diag/start-bodies-round11`, `fcf50220`) and what its
phone runs asked for, plus the canvas's pipelines in the prewarm. One prewarm flag added
(`BTBH_GPU_SCENE_PREWARM_NO_CANVAS`, after the review); no struct or call changed; hosts change nothing. Shaders:
unchanged (0.25.0's, 114).

Why: on v2's Xiaomi 12X (Adreno 650) with 0.26.1 the bodies step (`BodyLibrary::load`: 122 models, 45 animation
libraries, 2 textures) took 790 ms, half of it stb_image's decodes on v2's thread. Round 11's per-call decode on 2
threads took it to ~606 ms (4 threads the same); about 320 ms of decodes stayed on the calling thread (PNG ~220, JPEG
~110 across the start's libraries), the JPEGs on stb's generic C path (no NEON asked for). And 16 canvas entries were
still made lazily at frame 0 (73 ms; 41-57 with a warm pipeline cache): the scene prewarm never touches the canvas.

#### Changed
- **A model load's images are decoded on worker threads** (`btbh_gpu_texture.c`, `btbh_gpu_model.c`; the rules in
  `btbh_gpu_internal.h`). `btbh_gpu_window_model_load_ex` walks its materials as its material loop will
  (`btbh_gpu_model_decode_queue`) and queues every image source the loop would read and decode: an external file by its
  resolved path, an embedded image by its bytes, but not what the window's share cache will give it, nor what the loop
  would refuse. The workers only read the file and call stb_image (RGBA8); they touch no window, device or texture. The
  loop then takes each image's pixels where it would have decoded it (running a job no worker has started itself,
  else waiting for it) and makes every texture, its upload, its mips and every ORM composition on the calling thread
  in the same order with the same calls (`btbh_gpu_window_texture_load_decoded` is `_load_format`'s work after its
  decode): the textures are the same to the byte, 0.26.1's upload batch is unchanged, and a failure gives the message
  it gave (SDL's error taken on the worker, stb_image's reason), with `SDL_GetError()` after the failed load as 0.26.1
  left it (the worker's error set again on the calling thread). A source a model reads for several slots (an albedo
  that is also an ORM's occlusion) is decoded once: a file by its resolved path, an embedded image by its bytes'
  address and length.
  - **A persistent pool:** SDL threads made with the first model load that has jobs, joined when the process's last
    device shuts down (`btbh_gpu_device_shutdown`), made again by a later device's first load. The workers hold
    nothing of a device, so the pool is the process's: loads on several threads or devices share it, each load's
    calling thread running any of its own jobs no worker has started, so no load waits for another's images.
  - **Lifetimes:** every job of a load has run or been cancelled before the load returns, and before `cgltf_free` on
    every path (embedded jobs point into cgltf's buffers). A load's end cancels every job no worker has started at once
    and only then waits for the running ones, so a load that fails early doesn't decode its later images for nothing. A
    job's pixels are freed once the loop has used them as often as the walk counted, or earlier while the load is past
    the bound (a later use decodes again, as 0.26.1 decoded each use: a source read for several slots is decoded once
    only while it fits under the bound).
  - **The bound** (`BTBH_GPU_DECODE_AHEAD_BYTES`, 64 MiB a load): the pixels a load holds and its reads and decodes in
    flight, each counted by its need (`btbh_gpu_decode_need`): the RGBA8 output and stb_image's working memory beside
    it, by format from the image's header (the factors, 2.25x to 7.25x, from stb 2.30's allocations as read from its
    code and measured: 2.25x the output for a baseline JPEG and a PNG of 8 bits, 3.75x interlaced; 4.25x for a
    progressive JPEG, a PNG of 16 bits and every other format; 5.25x for HDR; 7.25x for an interlaced PNG of 16 bits,
    whose 7 passes overflow stb's inflate buffer, sized for one filter byte a row, so that it doubles), its padded
    planes and row buffers, a PNG's IDAT copy, the encoded file, and stb's fixed state. A worker reads a file's first
    64 KiB, sizes the run from the
    header, and reserves it under the pool's lock before it reads the rest (the file stays open: each byte is read
    once); a run that wouldn't fit goes back to the front of the queue with only its head read, for a worker once the
    load has used some pixels or for the calling thread, and an image whose header stb can't read from the head (or a
    PNG whose chunks don't reach IDAT inside it: stb's scan would write a shared static) goes to the calling thread.
    The calling thread reads and decodes what it needs whatever the bound, as 0.26.1 did (one image at a time, two for
    an ORM), its need counted too. So a load's images take at most 0.26.1's memory plus 64 MiB, and a 64 KiB head a
    worker reading one (by those allocations; `btbh_gpu_stb_decode_test` weighs stb's allocations against the need).
    An image bigger than the bound is only ever decoded by the calling thread (a worker reads its head once).
  - **`BTBH_GPU_DECODE_THREADS`**, read once (at the first model load with material textures): unset or empty 2, `0`
    0.26.1's inline reads and decodes, `1` to `8` that many workers; anything else prints one error line (`SDL_Log`) and
    takes 2. Texture loads (`btbh_gpu_window_texture_load*`) still decode on the calling thread: one image a call.
- **An ORM of one image decodes it once:** when an ORM's occlusion and metallic-roughness are the same glTF image, the
  same buffer view or the same resolved path, the composition reads one decode as both (it reads them read only, so
  the texels are the same). Always on. v2's cocoon decoded its embedded ORM image (1024 x 1024) twice.
- **stb_image's NEON paths on arm64:** `STBI_NEON` is defined where stb_image's implementation is compiled
  (`btbh_gpu_texture.c`) for `__aarch64__` and `_M_ARM64` (Android arm64-v8a, Apple Silicon, iOS), as stb takes SSE2
  on x86 by itself. stb documents its NEON IDCT and its reduced-precision colour conversion as giving its C path's
  bytes; `btbh_gpu_stb_decode_test` (below) compares the renderer's decode with stb's C path byte for byte, on its
  fixture and on every JPEG in a folder. Here (SSE2) all of v2's JPEGs give the C path's bytes; the Mac's and the
  phone's runs (NEON) are below, and if one differs the define goes. Round 11 measured the generic C path at about
  twice SSE2's time for v2's JPEGs.
- **The scene prewarm makes the canvas's pipelines** (`btbh_gpu_canvas_prewarm`, from `btbh_gpu_window_scene_prewarm`
  and `_prewarm_views` when they succeed). Why they were missed: the canvas's pipelines are made by its first
  `btbh_gpu_window_canvas_present` (a call of its own, with its own shader paths), and the lazy creation log marked
  them `prewarm_covers=0` ("everything the canvas makes"); on v2's desktop frame 0 its canvas made 3 shaders, 8
  pipelines (solid and textured, four blend modes, in the swapchain's format) and 2 buffers. Now, when the window has
  no canvas yet and the canvas's production shaders sit beside the post fragment shader (`production_canvas.vert`,
  `production_canvas.frag`, `production_canvas_textured.frag`, each with `shader_format`'s extension, `.spv` or
  `.metallib`: the way the HDR passes find theirs), the prewarm makes the solid and textured pipelines for each blend
  mode in the window's target format, the coverage ones when the window holds an R8 texture (a font atlas), and the
  RGBA16F ones while HDR is on, through the same calls. `prewarm_created_count` counts the pipelines, not the 3
  shaders: 8 at a window's first prewarm, 4 more with an R8 atlas held, 8 more while HDR is on (12 with the atlas). The
  first canvas present keeps them when it is given those very paths and shader format and its target format is
  theirs; otherwise it releases them, never drawn with, and makes its own as before. v2 passes its canvas the shaders
  by the same spellings as its scene's and needs nothing.
  - **`BTBH_GPU_SCENE_PREWARM_NO_CANVAS`** (after the review; `BTBH_GPU_SCENE_HAS_PREWARM_NO_CANVAS`): bit 1 of the
    post's `prewarm_flags` leaves the canvas out of both scene prewarms, for a host that prewarms a window it never
    finishes with a canvas present (it finishes by copies or into targets) or whose canvas runs other shaders: no canvas
    is made, 8 objects fewer (up to 24 with an atlas and HDR), and the first canvas present makes them as in 0.26.1.
    The default (0) is the canvas included. Bit 2 and up are still refused; a renderer before 0.27.0 refuses bit 1.
- Every pipeline is still made in `btbh_gpu_create_graphics_pipeline_at` and `btbh_gpu_create_compute_pipeline_from`,
  through the device's pipeline cache when it has one (`### 0.27.0: a pipeline cache`, below, with the SDL patch). Round
  10's threaded prewarm isn't ported: on the Adreno its threads contend (5.5 s of creations summed at 2
  threads, 7.4 s at 4, against 4.9 s serial), and with a warm cache they gain nothing (2.9 s either way).

#### Added
- **`BTBH_GPU_LOG_LOADS=1`**, read once (as `BTBH_GPU_LOG_UPLOADS`; anything but `1` or `2` is off): Round 11's load-time
  breakdown for hosts' perf runs, with its lines and their `BTBH_GPU_LOAD_TIMES` prefix (v2's scripts read them), on
  stdout, at the first frame's start after loads and at a device's shutdown: the calls and their wall time; model and
  image file reads; glTF parse, buffers and validation; decodes by format (PNG, JPEG, other) on the calling thread and
  on the decode workers, with pixels and encoded bytes; CPU conversions; textures' creation, upload recording and mips;
  geometry unpacking and uploads; animations' decode; the upload batch's submits inside the loads; `parallel decode:
  N jobs (U decoded but not used; up to W workers); queueing, the calling thread waiting, stopping` (stopping is now
  a load's set's end: its running jobs waited for, no thread joined); the share cache's hits and misses with the
  sources decoded more than once; and the calls by asset folder. `=2` adds a line a call (`BTBH_GPU_LOAD_TIMES
  call=model ok path=... ms=...`). Off (the variable read once, at the first load call), each hook reads one atomic and
  no clock: 3-5 ns each here.
- **Tests:** `btbh_gpu_decode_pool_smoke` (CTest): 15 model loads (images
  shared across calls, ORMs of one image by one image, two textures, two spellings and embedded, the fixtures' nested
  model, then failures: an image that doesn't decode, one that isn't there, the same as an ORM's sources, a corrupt
  embedded image, a first slot that fails with embedded jobs queued after it) with 1, 2, 4 and 8 workers, the log at
  0, 1 and 2, and a decoded-ahead bound of one byte, each against no workers: every slot's sharing, size, mips, format
  and texels (every level read back), every failure's message and `SDL_GetError()` after it, the window's textures
  after the destroys, the decodes (30 inline, 22 used with workers); the bound: a model of 18 images of 4 MiB (a run's
  need 9.97 MiB), each used twice, with 4 and 8 workers held to 1 byte, 16 MiB, 32 MiB and the default 64 MiB, the
  pixels held and the runs in flight never past the bound and two runs, each file read whole once a run (a re-decode
  after an early free reads it again), the textures the inline load's; the workers against the bound
  deterministically, through the decode set's own calls with 1 worker and nothing taken until it settles: at 1 byte no
  run, 18 jobs given back after their head and no file read whole; at one held image and one run exactly 2 runs and
  16 give-backs, never past the bound, then every job taken with the reference pixels; a load that fails at its first
  slot with 16 images behind it: every job run once or cancelled, none read for nothing, its message and
  `SDL_GetError()` the inline load's; a model of three interlaced PNGs (8 bits RGBA, 16 bits RGBA, 8 bits RGB) through
  2 workers, its textures the inline load's; three loads at once on two devices (two threads
  off the devices' thread and the main thread), each as the single-threaded run; the pool joined with the last device
  and made again; a refused `BTBH_GPU_DECODE_THREADS`. It skips itself (77) with no device or no window, so the
  `SKIP_GPU_TESTS` lists of `check.ps1` and `check.sh` don't name it (left for the merge with
  `feature/0.27.0-phone-taau`, which edits the same lines). Its `BTBH_DECODE_SMOKE_MODE=bench` and `texels` run v2's
  bodies calls from a list.
  `btbh_gpu_stb_decode_test` (no GPU): `Fixtures/decode-check.jpg` (100 x 60, baseline, 4:2:0, made for it with Pillow:
  stb's three SIMD kernels and their scalar tails) through the renderer's decode and through a copy of stb_image built
  with `STBI_NO_SIMD`, both against a hash made here with SSE2 (`ce875dc7be9273f2`); on an arm64 build it also checks
  that the renderer's decode is the NEON one. Given folders (arguments, or `BTBH_STB_DECODE_DIR`, `;`-separated), it
  also compares the two decodes byte for byte on every `.jpg`/`.jpeg` under them and every JPEG embedded in a `.glb`
  (links and junctions not followed), prints each that differs and the counts, and fails on a difference, an entry it
  can't read, nothing compared, or fewer files or embedded JPEGs than `--expect-files N` and `--expect-embedded M` ask.
  Its generic copy counts its allocations: every image it decodes (the fixture, three interlaced PNG fixtures made to
  compress well, every folder JPEG) must allocate at most the need a decode worker reserves for it; and a PNG whose
  64 KiB head ends inside its metadata, or with a critical chunk stb doesn't know, is left to the calling thread.
  `Tests/btbh_gpu_stb_neon_check.c`: the same folder check, options and failures without SDL or the renderer
  (stb_image as `btbh_gpu_texture.c` compiles it, against its C path), for the phone, which this repository's CMake
  doesn't build for; its header has the NDK's build. The lazy creation smoke now checks that a prewarmed window's
  frame 0 (a scene, then a canvas drawing every blend mode solid, textured and as coverage) makes no shader and no
  pipeline, by
  the creation counts and by the log, with the canvas's picture of a window not prewarmed; that a canvas given its
  shaders from another folder makes its own; and that with `BTBH_GPU_SCENE_PREWARM_NO_CANVAS` the prewarm makes no
  canvas and 8 objects fewer (74 against 82) and frame 0's canvas makes its 3 shaders and 8 pipelines, with the same
  picture. The prewarm smoke counts the canvas's 3 shaders and 8 pipelines among the prewarm's creations.

#### Numbers (desktop: Windows 10, Ryzen 9 9950X, RTX 3070 Ti, Vulkan)
v2's bodies: its 169 calls in its order with its flag, on a device and window made as v2 makes them (a 128 MB staging
budget), reading its assets in place (`btbh_gpu_decode_pool_smoke`, `BTBH_DECODE_SMOKE_MODE=bench`); two passes a
process (the first the process's first loads, the second after everything was destroyed; the files in the OS cache
both times); each configuration a fresh process, 7 rounds interleaved, every other round reversed, under the machine's
perf lock with no other heavy process and the CPU at 0.6 % when it started. Medians, ms of the 169 calls:

| configuration | pass 1 | vs 0 workers | models | pass 2 | vs 0 workers |
| --- | ---: | ---: | ---: | ---: | ---: |
| `BTBH_GPU_DECODE_THREADS=0` (0.26.1's inline decode, with the ORM pair) | 299.2 | 1.000 | 254.4 | 299.2 | 1.000 |
| **the defaults (2 workers)** | **230.9** | **0.772** | 185.9 | 227.8 | 0.761 |
| the defaults with `BTBH_GPU_LOG_LOADS=1` | 229.9 | 0.768 | 184.6 | 228.5 | 0.764 |
| `BTBH_GPU_DECODE_THREADS=4` | 219.2 | 0.733 | 173.9 | 217.3 | 0.726 |

- With the defaults the calling thread decodes 22-25 ms of the bodies' 40 images (the 2 texture calls' ~18 ms of it:
  one image a call, on the calling thread as before) against ~175 ms inline; the workers decode 133-137 ms meanwhile and
  the calling thread waits 62-65 ms for them. Queueing 0.5 ms and the sets' ends 0.0 ms in all, against Round 11's
  per-call threads' 3.2 and 6.5 ms. "40 decodes of 40 distinct, 0 decoded more than once."
- `BTBH_GPU_LOG_LOADS=1` costs nothing measurable (229.9 against 230.9); off, a load call's scope costs 3.7 ns and a
  step's hook 2.5 ns here (`BTBH_DECODE_SMOKE_MODE=hooks`), a few microseconds for the 169 calls.
- More workers help a little on 16 idle cores (4: 0.733); the phone asked for 2 (4 gave nothing more there).

#### Checks
On the branch's code commit (Windows 10, Vulkan, RTX 3070 Ti):
- `check.ps1` 69/69 (0.26.1's 67, `btbh_gpu_decode_pool_smoke` and `btbh_gpu_stb_decode`), 114 shaders, the public
  headers C11/C++17; the Swift suite 306 tests (2 skipped, 0 failures).
- Identity against 0.16.x's build: plain, shared, noruns and verify, each also through `present_views`, and plain and
  verify with the cost log and its pass frames, with the defaults (2 workers) and with `BTBH_GPU_DECODE_THREADS=0`
  (20 runs), and plain and verify with `BTBH_GPU_LOG_LOADS=2` and 4 workers: 421 images a run, 0 px different, every
  run-verify window "found 0 mismatches", every smoke exiting 0.
- v2's bodies (its 169 calls, its assets read in place), every texture's every level read back (1,070 material slots,
  40 textures): the same with the defaults, `BTBH_GPU_DECODE_THREADS` 0, 1, 2, 4 and 8, and `BTBH_GPU_LOG_LOADS` 1 and
  2, and the same as 0.26.1's code (Round 11's run with its switches unset). With the log on: "40 decodes of 40
  distinct, 0 decoded more than once" (0.26.1 decoded the cocoon's ORM image twice).
- The failure messages (the decode pool smoke's 7 failing loads): the same in every configuration as with no workers,
  and those 0.26.1 gave (Round 11's unset run) for the six it has.
- clang 19 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`: `btbh_gpu_texture`, `_model`, `_device`,
  `_scene`, `_canvas` (with `-Wno-unused-function` for `stb_image_write.h`, as before) and the four changed or new tests;
  `btbh_gpu_texture.c` also for `aarch64-pc-windows-msvc`, where its stb NEON code is compiled: clean.

After the review's fixes (the same machine):
- `check.ps1` 69/69 (the counts above; the decode pool smoke now with the bound's model), 114 shaders, the public
  headers; the Swift suite 306 tests (2 skipped, 0 failures).
- Identity against 0.16.x's build: plain, shared, noruns and verify, each also through `present_views`, and plain and
  verify with the cost log and its pass frames, with the defaults and with `BTBH_GPU_DECODE_THREADS=0` (20 runs): 421
  images a run, 0 px different, every run-verify line "found 0 mismatches", every smoke exiting 0.
- v2's bodies, every texture's every level read back: 1,070 slots and 40 textures the same with the defaults, 0, 1, 2,
  4 and 8 workers and the log at 1 and 2, and as 0.26.1's code's. The pool on them: 38 jobs, 0 given back, 0 waits for
  the bound, at most 24 MiB held and in flight (16 with one worker): the bound never binds on v2's bodies, so the
  default path only adds a header read a job (`stbi_info_from_memory`) and a lock round trip; not benched again.
- The decode pool smoke 10 times in a row more: every run passed; the most held and in flight, by bound: 4 MiB (1
  byte), 8 MiB (6 MiB), 20 MiB (16 MiB, 8 workers), 44-56 MiB (64 MiB, 4 workers).
- v2's JPEGs, the renderer's decode (SSE2) against stb's generic C, byte for byte (`btbh_gpu_stb_decode_test
  <Be-The-Bullet-Hell>/v2/assets`): 18 files (12.9 MB) and 1 JPEG embedded in 1,550 glbs, 34.6 Mpx, 0 differ. Both
  game repositories whole (Be The Bullet Hell and RTS, read only): 1,557 files (576.6 MB) and 43 embedded in 4,744
  glbs, 2,198 Mpx, 0 differ (4 files both refuse: copies of an assimp test JPEG stb doesn't read; 2 folders past
  Windows' path length unread). `btbh_gpu_stb_neon_check` (MSVC x64) on v2's assets: the same 18 and 1, 0 differ.
- clang 19 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`: the five library files and the five
  changed tests, 20/20 clean; `btbh_gpu_texture.c` for `aarch64-pc-windows-msvc`, NEON in, clean;
  `btbh_gpu_stb_neon_check.c`'s three parts for `aarch64-pc-windows-msvc`, clean. MSVC ARM64 (`/W4 /WX`): the five
  library files and the check's three parts, clean.

After the delta review's fixes (the same machine):
- `check.ps1` 69/69, 114 shaders, the public headers; the Swift suite 306 tests (2 skipped, 0 failures).
- Identity against 0.16.x's build, the same 20 runs (the defaults and `BTBH_GPU_DECODE_THREADS=0`): 0 px different,
  every run-verify line "found 0 mismatches", every smoke exiting 0.
- v2's bodies, every texture's every level read back: 1,070 slots and 40 textures the same in the 8 configurations and
  as 0.26.1's code's; "40 decodes of 40 distinct, 0 decoded more than once". The pool, the needs now with stb's working
  memory: 0 given back, 0 waits for the bound, 0 decoded again; at most 47.7 MiB held and in flight with 2 workers
  (27.9 with 1, 59.0 with 4 and 8): the bound still never binds on v2's bodies.
- One quick paired run under the perf lock (5 rounds each, interleaved): the defaults 226.8 ms, inline 296.1 ms, 0.766
  (before the fixes 230.9 and 299.2, 0.772): the header-first read and the larger reservations cost nothing measurable;
  not benched again.
- The decode pool smoke 10 times in a row: every run passed. The most held and in flight, by bound (a run's need
  9.46 MiB): 9.46 MiB (1 byte), 22.93 MiB (16 MiB), 38.9-40.4 MiB (32 MiB, 8 workers), 61.9-62.9 MiB (64 MiB);
  whole-file reads one a run (18, or 36 with 18 re-decodes at 1 byte); the load failing at its first slot: 1-2 of its
  17 jobs run, 15-16 cancelled.
- Both JPEG tools on v2's assets with `--expect-files 18 --expect-embedded 1`: 18 files and 1 embedded, 0 differ, exit
  0; 19 files or 2 embedded expected, an empty folder, a folder of glbs without JPEGs (`v2/assets/enemies`), a missing
  folder: exit 1; a bad count: exit 2; a folder with a junction loop and a junction to its own JPEGs: 2 links not
  followed, each JPEG compared once.
- clang 19 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`: the five library files and six tests (the
  order test with them), 22/22 clean; `btbh_gpu_texture.c` for `aarch64-pc-windows-msvc`, NEON in, clean; the NEON
  check's three parts for `aarch64-pc-windows-msvc`, clean. MSVC ARM64 (`/W4 /WX`): the five library files and the
  check's three parts, clean.

After the third review's fixes (the same machine):
- `check.ps1` 69/69, 114 shaders, the public headers.
- Identity, the same 20 runs (the defaults and `BTBH_GPU_DECODE_THREADS=0`): 0 px different, every run-verify line
  "found 0 mismatches", every smoke exiting 0.
- v2's bodies, every level read back: 1,070 slots and 40 textures the same in the 8 configurations and as 0.26.1's
  code's; 0 given back, 0 waits for the bound, 0 decoded again, at most 49.2 MiB held and in flight with 2 workers
  (61.3 with 4 and 8): the default path decides as before; not benched again.
- stb's allocations, counted (`btbh_gpu_stb_decode_test`): the interlaced fixtures RGBA8 3.506x the output (the need
  4.386x), RGBA16 7.023x (8.716x), RGB8 3.007x (5.018x); with the old factors the first two needs were short. Over
  the test's 23 decodes (its fixtures, v2's 18 JPEGs and the embedded one) at most 0.806 of the need. A PNG whose
  64 KiB head ends inside a 70,000-byte tEXt chunk, and one with an unknown critical chunk: the calling thread's.
- The decode pool smoke 5 times: every run passed; the interlaced model through 2 workers the inline load's.

The release check's fix (the decode pool smoke failed once under heavy load, "no worker waited for the bound", its
calling thread having taken every job before a worker woke): the smoke now asserts nothing that depends on which thread
gets a job first. Three checks went: the 1-byte configuration's "a worker waited for the bound", the bound runs'
"the bound held a worker back", and the failed load's "at most the workers' runs ran"; the bound's worker side is
checked deterministically instead (above). Test changes only.
- The decode pool smoke 10 times in a row under a CPU hog on every logical core (32 busy processes, the CPU at 100 %)
  and 10 times without: every run passed.
- Both JPEG tools on v2's assets with `--expect-files 18 --expect-embedded 1`: 0 differ, exit 0; the failing cases as
  before (16 of 16).
- clang 19, natively and as `__APPLE__`: 22/22 clean; aarch64 and MSVC ARM64 as before, clean. The phone tool's
  POSIX branch (with `_POSIX_C_SOURCE`) is still compiled only on the Mac or the phone: no POSIX toolchain here.

#### Run for the release

v2 ran the first two for the release; the results are in 0.27.0's head above. The third, the test binary on the phone,
is still to run.

- **The phone (v2, Xiaomi 12X):** three cold starts each, alternating, with `BTBH_GPU_LOG_LOADS=1` in every run: the
  defaults; `BTBH_GPU_DECODE_THREADS=0`; `BTBH_GPU_DECODE_THREADS=4`. Record v2's "bodies" and tap-to-menu, the
  `by folder` line (enemies + kaiju + cocoon is the renderer's part of the bodies), the decode lines (how much stays on
  the calling thread; JPEG's time against Round 11's ~110 ms with NEON now), the `parallel decode` line (its waiting),
  the share cache line ("0 decoded more than once" for the bodies), and with `BTBH_GPU_LOG_LAZY_CREATION=1` that frame
  0 has no `call=canvas kind=graphics_pipeline` or `kind=shader` line. Expected: the bodies at or under Round 11's
  ~606 ms (no thread made or joined per call; NEON on the JPEGs), the canvas's 73 ms out of frame 0 and into the
  prewarm.
- **The Mac:** `check.sh` (the decode pool smoke on Metal, and `btbh_gpu_stb_decode` on arm64: the NEON decode
  against the x86 hash), and v2 to its menu with `BTBH_GPU_LOG_LOADS=1`. Then v2's JPEGs through NEON against stb's C
  path, byte for byte, with v2's counts so that a wrong or partial folder fails (here, SSE2: 18 files and 1 embedded,
  0 differ):
  `"${TMPDIR:-/tmp}/btbh-renderer-check/bin/btbh_gpu_stb_decode_test" --expect-files 18 --expect-embedded 1 <Be-The-Bullet-Hell>/v2/assets`
  (check.sh's default build folder). Expected: `18 JPEG files (12.9 MB) and 1 JPEGs embedded in 1550 glb files
  compared ... the renderer's decode (NEON) against stb's generic C: 0 differ` and `stb decode test passed` (exit 0).
  If any differs, `STBI_NEON` goes (`btbh_gpu_texture.c`) before the release.
- **The phone (a test binary, not v2):** `Tests/btbh_gpu_stb_neon_check.c` with the NDK's clang from the Mac, its
  header's commands: build its three parts with `aarch64-linux-android26-clang -O2 -std=c11`, link them with `-lm`
  (stb's `pow` and `ldexp`; bionic keeps them in libm; the NDK's clang makes a PIE by default), then
  `adb push /tmp/btbh_stb_check /data/local/tmp/`, `adb shell chmod 755 /data/local/tmp/btbh_stb_check`,
  `adb push <Be-The-Bullet-Hell>/v2/assets /data/local/tmp/v2-assets` (200 MB),
  `adb shell /data/local/tmp/btbh_stb_check --expect-files 18 --expect-embedded 1 /data/local/tmp/v2-assets`.
  Expected: the same counts, `(NEON) ... 0 differ` and `stb check passed` (exit 0). Built here only with MSVC (x64,
  run on v2's JPEGs: 0 differ) and compiled for ARM64 by MSVC and clang; its POSIX folder walk and the NDK link are
  untried until the Mac (`cc`, the same three parts, `-lm`) or the phone runs it.

#### Limits
- The decode is per model load: a load's images decode beside its own material loop only, so a model of one image, a
  texture load and the models whose every image the share cache gives gain nothing. Decoding across models (and the
  animation libraries from the same parse) is RFC 0025's batch load (draft).
- An image whose header lies past its first 64 KiB is never decoded ahead: a JPEG with large EXIF, XMP or ICC data
  before its frame header, a PNG with large `iCCP`, `iTXt` or private chunks before its pixels (or an unknown critical
  chunk). The calling thread reads and decodes it as 0.26.1 did. (Both games' largest offsets: a JPEG frame at 33.6 KB
  in RTS, 28.2 KB in Be The Bullet Hell, 158 bytes in v2; PNG headers within 21.6 KB.)
- The bound counts stb's allocations by format; one case is short: a PNG whose zlib stream runs on past its image's
  bytes (trailing data, which stb accepts) doubles stb's inflate buffer, up to 3x (8 bits) or 6x (16 bits) the output
  where 2.25x or 4.25x is counted. Neither game has one.
- A job a worker gives back while its load is ending can be picked again by a worker before the end's next pass
  cancels it, and then read and decoded for nothing: cost only, and bounded (a job is given back at most once).
- The canvas prewarm needs the canvas's production shaders beside the post shader, under their names, and the first
  canvas present to pass them by the same spellings; a host whose canvas shaders are elsewhere keeps the lazy
  creation. It can't foresee a pass into an RGBA16F target without HDR, nor an R8 atlas made after the prewarm.
- `STBI_NEON` with MSVC for Windows on ARM (`_M_ARM64`): compiled by clang (`--target=aarch64-pc-windows-msvc`,
  `-Wall -Wextra -Wpedantic -Werror`) and, after the review, by MSVC's ARM64 compiler with the library's flags (`/W4
  /WX`, C11, `/O2`; the changed files): clean, the object ARM64 with the NEON branch. Never linked or run (no ARM64
  SDL or machine here).

### A temporal upscale for phones

On `feature/0.27.0-phone-taau` (from master's `96d691f8`: v0.26.1 and a CONSUMERS commit), for Be The Bullet Hell v2's
Xiaomi 12X (Adreno 650): the production form of the diagnostic `diag/phone-upscale-round9` (Rounds 8, 9 and 9b, tip
`5340d5b4`), with only the paths v2's phone runs chose. One enum value and one struct byte are new; every existing
configuration renders as before.

Why: at render scale 0.5 v2's LINEAR upscale is jagged (the glass grid, the far plaza, thin lines broken into dots), and
FSR 3 costs the phone far over its frame. Round 9b measured the renderer's own temporal anti-aliasing at the render size
on the phone (frame ms, the upscale's steps ms; v2's runs, stage 2, phone Low, render scale 0.5, HBAO and SSR off):

| Run | Setting (`BTBH_GPU_DIAG_TAAU`) | Frame / steps | Notes |
| --- | --- | --- | --- |
| 1 | LINEAR | 33.2 | |
| 2 | `size=render,sharpen=none` | 38.5 / 3.98 | the kaiju ghosts (no moving mask) |
| 3 | + `moving=mask` | 37.8 / 6.23 | |
| 4 | + RCAS | 38.5 / 8.07 | |
| 5 | the cheapest render-size resolve, `moving=mask`, `output=direct` | 37.9 / 3.99 | moving 2.21, resolve 1.78 |
| 6 | run 5 with `moving=box` | 35.0 / 1.74 | the glass grid and far plaza as jagged as LINEAR (a) |
| 7 | run 5 with `moving_draws=largest` | 36.4 / 3.36 | moving 1.65, resolve 1.71; the kaiju solid (b) |
| 8 | run 5 with `moving=silhouette` | 37.5 / 3.38 | moving 1.66 against the mask's 2.14 |

(a) With every moving draw the boxes cover most of the frame; `box` with `moving_draws=largest` was refused. (b) No
ghosting on the units in view. Runs 3-8 keep the kaiju solid; without sharpening the far roof props blur.

**v2's bar: a frame of at most about 36 ms and upscale steps of at most about 4-5 ms.** Run 7 meets it. Turnip on the
Adreno 650: the silhouette with
`production_model.vert` 9 registers, 14 waves; with `production_animated_model.vert` 32 registers, 4 waves; the mask's
vertex stage 1,384 instructions. v2 proposed the silhouette with the heaviest draw (run 7's pick) as the phone's
default, and a box mode that works with it: the boxes are the only path under 2 ms. 0.27.0 keeps the largest moving
body on the screen instead of the heaviest draw (below): on v2's kaiju the heaviest draw is one primitive of the body,
and a group of enemies can outweigh it.

**Measured on the phone for the release** (0.27.0's head above): this mode's default (the silhouette of the largest
moving body) and the boxes of the largest body (Round 9b refused the boxes with one body). The desktop costs below don't
stand for the Adreno's.

#### Added
- **`BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE` (4)**, a `BTBHGPUScenePost.upscale_mode` (`BTBH_GPU_SCENE_HAS_TAAU_PHONE`): a
  cheap temporal anti-aliasing at the render size, then the window's LINEAR upscale, unsharpened. It is Round 9b's
  run 5 resolve family (`size=render,sharpen=none,history=rgba8,history_taps=1,neighbours=5,pass=fragment,
  output=direct`): an RGBA8 history at the render size (its weight in alpha at 1/32, its colour dithered by a level),
  one bilinear history tap, a YCoCg clamp of the cross of 5 render texels, the camera's motion from the nearest depth
  of the 2 x 2 and the previous view-projection, and the frame's composite written by the resolve beside the history (a
  fullscreen fragment pass, the cost log's `taau_resolve` step; no output pass). The scene renders with a jitter of 8
  phases and the texture LOD bias for a render-size output (-1; `BTBH_FSR3_MIP_BIAS` overrides it, as FSR 3's), with no
  motion vectors and no reactive mask: one colour target, so a lean frame keeps `production_model_lean_spot.frag`. It
  replaces the anti-aliasing. The composite, at the render size in the frame's format, is what the window's present
  scales (as a LINEAR frame's) and what captures and copies read.
- **The moving draws lose their history** (Round 9's kaiju smeared through a history that follows the camera alone).
  The CPU finds the moving instances: a transient instance whose `temporal_instance_motions` entry carries its centre,
  or whose skinned pose moves a point of its bounds, past half an output pixel under the frame's camera (a surface
  motion, w, always), and whose box (below) reaches the screen in front of the near plane: one wholly off the screen or
  behind the camera doesn't count. By default it groups them into **bodies** (every moving draw of one instance across
  batches: a posed model's pose, whatever material slots its batches draw, or an unposed model or custom mesh, at one
  instance transform, bit for bit) and keeps **the body whose box covers the most render pixels, every primitive of
  it** (the first of equals). So a kaiju larger on the screen than any one member of an army is the one kept, however
  many draws, indices or instances the army has; an army of small bodies keeps its largest member alone. **The body
  kept last frame by its pose** (its `BTBHGPUAnimationPose`) stays kept unless another covers 1.25 times its pixels.
  **A rigid body** (an instance of an unposed model or custom mesh, neither billboarded nor lifted) **is bounded
  first**, cheaply, once its motion is found not 0 (a still one is skipped at once): a sphere round its box, its radius
  the box's half diagonal times the instance matrix's largest stretch (a Gershgorin bound, right for shears and scales
  after the rotation), grown under a bend by the bend's most stretch over it (which grows with its distance from the
  bend's centre), projected, **never smaller than its clipped box** (`Tests/btbh_gpu_taau_bound_test.c` holds it to
  that). One that can't beat the body kept so far isn't looked at further. **One whose bound covers fewer than 64
  render texels is looked at only when no other moving body with bounds is kept** (no posed, billboarded or lifted
  one with bounds, no rigid one looked at whole): then the one with the largest bound that moves is kept (after 9 that
  don't, the first of the rest that moves, in the prepared order). **A body without bounds** (a custom mesh with a
  non-finite vertex, a skinned one whose palette is missing) counts 0: it ranks below every moving body with bounds,
  tiny ones included, and is kept only when nothing with bounds moves (with the boxes, then, the whole screen at every
  depth loses its history). Or it keeps every moving draw (`BTBH_GPU_SCENE_TAAU_MOVING_ALL`). Then either:
  - **the silhouette pass** (the default; the cost log's `taau_moving` step): those draws again after the opaque pass
    (the kept body's own instance alone), each with its own vertex shader, vertex input and resources (so the depth is
    the opaque pass's to the bit), depth EQUAL without writes, into an R8 mask, with no previous pose and no motion, by
    `production_taau_silhouette.frag`, which reads none of the vertex stage's outputs (the driver may strip the stage
    to its position); the resolve drops the history where the mask is marked (`production_taau_resolve_mask.frag`); or
  - **the boxes** (`BTBH_GPU_SCENE_TAAU_MOVING_BOXES`): no pass; the kept draws' boxes, at most 16, binned into 16 x 8
    screen tiles in the resolve's block (`production_taau_resolve_boxes.frag`), which drops the history inside them at
    their depths. The ground round a moving body (in its box, at its depths) loses its anti-aliasing while the body
    moves.

  A draw's box is its bounds, bent, projected, **clipped to the screen and to the near plane** (a body from in front of
  the camera to behind it gets the part in front; the renderer's standard depth, 0 near and 1 far: a reversed-depth
  projection would under-cover), grown by 1.5 render texels, with its depth range: a skinned draw's
  bounds are **each joint's own vertices' box** (made at load) under that joint's palette, so every vertex is inside; a
  billboard's, the sphere it sweeps (its radius under the instance matrix's largest stretch, as the rigid bound's); a
  lifted one's, its lift's range. A custom mesh made without bounds gets the whole screen at every depth (and counts 0
  for the largest body). The skinned boxes are still loose: on v2's kaiju, each
  framed to fill the screen with its first animation playing, they cover 23.5-37 % of the screen where the silhouette's
  own rectangle covers 16.5-23 % (the model's whole box under every joint, as Round 9b took it: 41-100 %).
- **`BTBHGPUScenePost.taau_flags`**, in the byte that was `temporal_reserved[0]` (the struct keeps its 432 bytes and
  every other field its place; `temporal_reserved` keeps one byte), read only in this mode:
  `BTBH_GPU_SCENE_TAAU_MOVING_ALL` (1) keeps every moving draw instead of the largest body;
  `BTBH_GPU_SCENE_TAAU_MOVING_BOXES` (2) takes the boxes instead of the silhouette pass. 0 is the mode's default: the
  silhouette of the largest body. **An unknown bit fails whatever asks for the mode with it** with
  `BTBH_GPU_INVALID_ARGUMENT`: a window's present (and `present_views`) and prewarm, and a render into a target and its
  prewarm, which run the mode as LINEAR but refuse the byte as a window's frame would. Any other mode ignores the byte,
  as before.
- **The boxes with one body**, which Round 9b refused: it picked the heaviest among the moving pass's draws, and the
  boxes run no pass. The body is now picked on the CPU, among the instances found moving, before any pass, so the
  silhouette pass and the boxes keep the same body. With one body the boxes cover it alone, not an army.
- **The prewarm makes all of it** for a post with the mode (`btbh_gpu_window_scene_prewarm` and `_prewarm_views`): the
  resolve's pipeline of the post's variant, the history (two textures) and its samplers, the composite, and with the
  silhouette pass its mask and its pipeline for each vertex kind the batches draw with (static, skinned, with a
  world-detail table, lifted, lifted with a table). A frame after it makes nothing (the smoke counts it); prewarm with
  each `taau_flags` the frames use, at their render size (a frame at another size makes its history, composite and mask
  again: textures, no pipeline). The prewarm's report says `BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE`.
- **Where it doesn't run, the frame is LINEAR's**, with its anti-aliasing, and the report says
  `BTBH_GPU_SCENE_UPSCALE_LINEAR`: a render into a target or a target view, a present of clipped views, a radiance
  cascades debug view, an HDR frame (its RGBA8 history can't hold one), and a device or build without its resources (an
  RGBA8 colour target, its shaders). **A variant whose resolve shader is missing or whose resolve pipeline can't be
  made runs as LINEAR** (the other resolve's variants can still run); **a silhouette pipeline that can't be made turns
  the two silhouette variants off** for the window (the boxes still run); **a silhouette pass that can't begin, or a
  resolve that fails, turns the mode off** for the window. Each from that frame on: nothing is tried again (a missing
  shader is looked for once, before any history is made), and one warning in SDL's log, once a window, says the first.
  **On Metal** its shaders are not
  built (they were never compiled on a Mac): CMake makes no metallib of `production_taau_*`, as of Round 8's and 9's,
  and `tools/check.sh` asks a Mac for none, so the build and the release check pass there and the mode runs as LINEAR.
- **Swift:** `UpscaleMode.taauPhone` and `FrameDescriptor.phoneTAAU` (`PhoneTAAUOptions`: `movingDraws` `.largest` or
  `.all`, `movingMask` `.silhouette` or `.boxes`); the scene backend runs it where it would run FSR 3 (a perspective
  camera over the whole viewport; `.linear` elsewhere) and gives it the draws' motions. An exhaustive `switch` over
  `UpscaleMode` needs the case.
- **The cost log** prints `taau_moving_ms` and `taau_resolve_ms` on a pass frame that ran them (every other line keeps
  its fields).
- **The frame bench:** `BTBH_FRAME_BENCH_PRESET=4k-half` and `deck-half` (render scale 50 % through FSR 3, the HBAO off:
  Round 8's diagnostic presets), and the window options `+linear`, `+taau`, `+taau_all`, `+taau_box` and
  `+taau_box_all`.

#### Fixed
- **A frame dropped before it was submitted no longer leaves a history the GPU never wrote** (FSR 3's too, a gap as old
  as it): a scene frame presented and then refused by the next present before its canvas, or cancelled by a failed
  acquire or canvas, recorded its resolve's history (and FSR 3's) as written; the next frame now starts the history
  anew, as after a reset.

#### Known limits
- **World curvature:** the history is reprojected by the camera alone, from the depth as the world is drawn. With
  `world_curvature` whose centre moves between frames (a top-down camera's: the Swift layer's default centre is the
  camera's target), the ground's bend moves under the history, which lands a little off (more the farther from the
  centre: the review's estimate is sub-pixel, about a pixel at v2's map edge at walking speed); the clamp holds it to a
  slight blur while the centre moves. FSR 3's motion vectors bend both frames.
- **The boxes' other approximations:** the bend is applied to a box's corners, the lift sampled under them along world
  y, and a surface's displacement (dissolve, shatter) isn't bounded: under a strong bend, a tilted lifted instance or a
  shattering surface, a part can fall outside its box and keep its history.
- **Bodies without a pose can trade places:** only a pose (`BTBHGPUAnimationPose`) gives a body an identity that lasts
  from frame to frame (the other bodies' keys hold their transforms), so the 1.25 times hysteresis keeps a posed body
  alone; two rigid bodies, or two driven by an animation library's time, close in size can trade places from frame to
  frame, the one not kept smearing those frames.
- **The pick's CPU time with no larger body moving:** a rigid body's bound (a sphere round its box, with the box's
  margin and, under a bend, the bend's most stretch) is loose, so a crowd of bodies of a similar size, none of which the
  bound can rule out, is mostly looked at whole: about 0.22 ms for 500 on this desktop with the kaiju-sized body still
  (below).
- **The silhouette pass's EQUAL test** relies on a second pipeline producing the opaque pass's depth to the bit (the
  same vertex shader, input and block); a driver that doesn't would leave the mask empty, and the body would smear as
  without the mode's mask. Check it on each new GPU.

Hosts (v2):
- **Rust bindings:** regenerate for the enum value, `taau_flags` and the macro. A post zeroed whole has `taau_flags` 0.
- **Shaders:** 3 new files beside the others (117 shaders, 0.26.1's 114): `production_taau_resolve_mask.frag`,
  `production_taau_resolve_boxes.frag` (each `production_taau.hlsli` with a define) and
  `production_taau_silhouette.frag`. v2's `build_shaders.py` reads CMake's list; on iOS and the Mac leave the three out
  of the metallibs (its `NO_METALLIB`), as Round 8's and 9's.
- **To run it:** `upscale_mode = BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE` (and `taau_flags`), the transient instances'
  motions in `temporal_instance_motions` as for FSR 3, `temporal_reset` on a camera cut; prewarm with that post at the
  frames' render size. A kaiju drawn as one batch per material slot is one body as long as its batches share its pose
  (or library, animation and time) and its instance transform; drive it with a `BTBHGPUAnimationPose` for the
  hysteresis. A part drawn as a draw of its own (a weapon or prop as another model or mesh, at its own transform) is a
  body of its own, and smears while the kaiju is kept.

#### What Round 9b's diagnostic keeps and what goes
- Kept, to the bit: the resolve's maths for its RGBA8, one-tap, cross, fragment, `output=direct` paths with the mask or
  the boxes (the three new SPIR-V files are byte for byte Round 9b's `production_taau_r9_resolve_t1_n5_mask_direct.frag`,
  `_box_direct.frag` and `production_taau_r9_moving_silhouette.frag`), the jitter, the LOD bias, the boxes' tiles, the
  silhouette pass's pipelines and draws.
- Gone: `BTBH_GPU_DIAG_UPSCALE`, `BTBH_GPU_DIAG_TAAU` and its other values (the output-size history, RGBA16F,
  Catmull-Rom, the 3 x 3, the compute resolve, RCAS, the output pass, the velocity and the mask's own pass,
  `moving_draws=skinned` and `transient`), FSR 3 lite, and 69 of the diagnostic's 72 shaders (its 186 against 0.26.0's
  114).
- Changed: the pick is the largest moving body on the screen, every primitive of it, on the CPU before any pass (Round
  9b: the heaviest moving draw, its indices times its batch's instances, from the moving pass), a rigid instance bounded
  first so a crowd costs little, a posed body kept with a hysteresis; an instance wholly off the screen or behind the
  camera isn't moving; a box is clipped at the near plane (Round 9b's took the whole screen at every depth once a corner
  was behind the camera); a skinned bound is each joint's own vertices' box under its palette (Round 9b: the model's
  whole box under every joint), each taken as its axis-aligned box from its middle and half extents, and its pose motion
  as an upper bound from the palette's change (Round 9b: 8 corners under each palette and the previous one, about three
  times the CPU's work); the silhouette pass uploads no motions (it reads none), and a frame of the mode uploads no
  previous palettes (its pick reads them on the CPU); the history continues only after a frame that ran the mode (Round
  8's continued across an FSR 3 frame), and not after a dropped one; the composite isn't cleared before the resolve
  writes it whole; the opaque pass's frame state is the mode's own (`taau_previous_valid`), so FSR 3's history isn't
  kept across a TAAU frame either.

#### CPU cost of the pick (this desktop's CPU, not the phone's)
The pick's time a frame (`BTBHGPUTAAUState.pick_nanoseconds`) grows with the transient instances of the frame's visible
opaque batches, less what their bounds rule out. With the largest body (the default), a still rigid instance costs a
look at its motion; a moving one that can't beat the body kept so far, or is off the screen, a few tens of nanoseconds
(its bound); one that is looked at whole (its motion, its clipped box) about half a microsecond; a skinned body its
primitives' joints (below).
- **v2's perf gate** (the smoke's `check_pick_cost`, timed by a scratch bench of the same frames against this build,
  `bd31822f`'s (the delta review's) and `0270757f`'s, the median of 128 frames, three times each in turn, under the
  machine's perf lock): 2,000 moving shots and 500 moving enemies (rigid transient instances with their motions; 1,200
  x 540 from 600 x 270) under a top-down camera with the world bent at 1/160 round its target, and a kaiju-sized
  two-part skinned body (in brackets, `bd31822f`'s; `0270757f`'s):

  | the pick | the body walking | the body still (an enemy kept) |
  | --- | ---: | ---: |
  | largest body, bent at 1/160 | 42-43 us (35-37; 958-1,059) | 218-220 us (206-209; 963-1,113) |
  | largest body, flat | 34-35 us (27; 726-728) | 121 us (118-119; 726-732) |
  | `MOVING_ALL`, silhouette | 5 us (5; 5) | 4 us (4; 4) |
  | `MOVING_ALL`, boxes | 1.39-1.40 ms (1.40-1.41; 1.39-1.41) | 1.37-1.38 ms (1.39-1.41; 1.40) |

  The third review's true bound costs about 7 us a frame against `bd31822f` with the body walking (about 3 ns for each
  of the 2,500 rigid movers: its motion read before its bound, and the Gershgorin stretch) and 3 to 6 % with it still
  (bent, 403 enemies looked at whole instead of 396, as the bend's stretch grows the bound; flat, 340 both).

  The boxes and the silhouette pass with `MOVING_ALL` are unchanged: the boxes look at every moving instance's box
  (about 0.54 us each), the silhouette pass at a geometry's instances until one moves.
- **v2's kaiju** (read from its assets, unchanged), each its own pose and transform, all walking (the mean of 32
  frames): one crab (6 skinned primitives, up to 24 joints) 6.2 us with the largest body, 5.3 us with all; 16 crabs
  66 / 58 us; 64 crabs 251 / 218 us; one mecha (2 primitives, 123 joints) 5.5 / 4.7 us, 16 mechas 56 / 49 us. Before
  the first review's fix (the 8-corner loop under each palette and the previous one, as in Round 9b): one crab 19.6 us,
  64 crabs 1,088 us. A skinned body's cost grows with its primitives and their joints, not with their vertices.

A phone's CPU is several times slower; the pick wasn't timed on one.

#### Desktop cost (not the phone's)
The frame bench (`btbh_gpu_frame_bench`: its city of 2,001 draws panning, HBAO and SSR off, the anti-aliasing off;
`+kaiju`'s 32 moving cubes, transient instances with their motions, so the moving draws are there; no skinned draw),
six hidden windows interleaved in one process, each preset run twice, the second with the windows reversed (30 rounds
of 8 frames, each turn's first 2 dropped), under the machine's perf lock on a quiet GPU (RTX 3070 Ti, Vulkan), on the
review's fixes. Medians in ms; the steps from 87-93 pass frames a window (`BTBH_GPU_COST_PASSES`), post and main from
the split frames; "steps" is the upscale's own steps summed (FSR 3's eight, the TAAU's two). 4K-class, 3840 x 2160 from
1920 x 1080 (`4k-half`):

| window | taau_moving | taau_resolve | steps | post | main | gpu |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| LINEAR | | | | 0.095 | 1.412 | 2.039 |
| FSR 3 (the existing temporal upscale) | | | 1.779 | 1.906 | 1.804 | 4.274 |
| TAAU, silhouette, largest body (the default) | 0.012 | 0.091 | 0.105 | 0.201 | 1.419 | 2.155 |
| TAAU, silhouette, all | 0.011 | 0.091 | 0.101 | 0.196 | 1.428 | 2.135 |
| TAAU, boxes, largest body | | 0.093 | 0.093 | 0.188 | 1.431 | 2.145 |
| TAAU, boxes, all | | 0.093 | 0.093 | 0.191 | 1.417 | 2.134 |

Deck-class, 1280 x 800 from 640 x 400 (`deck-half`): every TAAU variant's steps 0.009-0.017 ms (at the floor
subtraction's noise), FSR 3's 0.249; post 0.075-0.085 against LINEAR's 0.061 and FSR 3's 0.325; main 0.70-0.71
throughout. Before the review's fixes (`7fa8ce31`, the same bench) the TAAU's 4K steps were 0.092-0.101 and its post
0.196-0.212: the same within the runs' spread (this run's LINEAR is 0.13 ms faster in gpu_ms, the machine's own drift).
The TAAU's steps are Round 9b's for the same resolves (its `RENDER_CHEAP` with the mask, the box and the silhouette,
`output=direct`: 0.102, 0.093, 0.101), and `main_ms` doesn't move with the mode. The bench's moving draws are 32 small
cubes of one mesh: the largest body is one cube, the silhouette pass's vertex work is near nothing, and the skinned
vertex stage the silhouette was made to cut isn't there. **These numbers rank the variants on a desktop GPU; they can't
stand for the Adreno 650's**, whose ratios Round 9 measured at 15-19 times the desktop's per pass, and whose silhouette
pass cost 1.66 ms for v2's army and kaiju.

#### Checks (Windows, Vulkan, RTX 3070 Ti; on the review's fixes)
- **`tools/check.ps1`: 70 of 70** (0.26.1's 67, `btbh_gpu_scene_taau_smoke` and its `_cost_log` run, and
  `btbh_gpu_taau_bound`), **117 shaders**, SPIR-V and MSL present, the public headers in C11 and C++17.
- **The rigid bound against its box** (`btbh_gpu_taau_bound`, CPU only): 15 scenarios at 600 x 270 and 1,200 x 540
  (flat; bent at +1/160 round the camera's target and 64, 100, 150 and 250 units from it; bent at -1/160; TRS, S x R
  and v2's slope tilt; partly off the screen; third person; the near plane under a 2.0 field of view), 12,000 random
  instances and a 4,000-step hill climb from the worst each, and two of the third review's cases: 0 instances whose box
  is larger than its bound, called off the screen while on it, or ruled out by the coarse bound against a body just
  under it; the matrices' largest stretch against 768,000 random directions: never exceeded. Built against the delta
  review's stretch (the largest column, and 1 + (|y| + r) k under a bend), the test fails: 39,414 instances in 16 of
  its 30 scenario runs, the S x R case's stretch (1.58 for 2), 70,380 of the directions.
- **Identity against 0.16.0's references:** 0 px in all ten runs (plain, shared meshes, runs off, runs verify, each
  also through `present_views`; plain and verify with the cost log and its pass frames): 421 images, 19,113,856 px each,
  every run-verify window 0 mismatches, no TAAU step or line in any log.
- **Shaders:** 0.26.1's 342 outputs (114 shaders' SPIR-V, MSL and reflection) byte for byte; the three new files'
  SPIR-V, MSL and reflection byte for byte Round 9b's (`production_taau_r9_resolve_t1_n5_mask_direct.frag`,
  `_box_direct.frag`, `production_taau_r9_moving_silhouette.frag`), the same bytes as on `7fa8ce31` (where
  `spirv-val --target-env vulkan1.0` passed 3 of 3).
- **Against the diagnostic build** (`diag/phone-upscale-round9` at `5340d5b4`, its knob): one program, built against
  each, runs 56 frames (16 still, the striped body crossing for 24 and standing for 8 with the skinned quad bobbing,
  8 of a pan) and reads each composite back. Byte for byte, 56 of 56 frames each: LINEAR; the silhouette with every
  moving draw (Round 9b's run 8 knob), and against run 5's mask with every draw; the boxes with every moving draw
  (run 6's). With one body the pick differs from Round 9b's on purpose: from frame 17, where the striped body (300
  indices, the heaviest) and the quad (1.2 units, the larger on the screen) both move, this build keeps the quad and
  the diagnostic the striped body, so the silhouette of the largest body matches the diagnostic's run 7 and run 8
  knobs (`moving_draws=largest`) on frames 0-16 alone (17 of 56; frames 17-55 differ, the later ones through the
  history), and the boxes of one body match neither the diagnostic's transient draws' boxes nor this build's boxes of
  every draw after frame 16 (17 of 56 each). The delta review's cheaper pick and the third review's fixes change none
  of it: all eight configurations' 56 frames are byte for byte those of `0270757f` and `bd31822f`.
- **The smoke** (`btbh_gpu_scene_taau_smoke`): a prewarm with the mode's post after LINEAR's makes exactly 9 objects
  (the silhouette variants) or 6 (the boxes), 10 frames after it make 0 (the counters and the lazy creation log); with
  the box and the quad moving the largest pick keeps the quad (721 texels marked, 969 boxed; the quad alone 756, 988)
  and all keeps both (1,247, 1,663), none when nothing moves; the largest pick's texels are the quad-alone frame's
  within a quarter, and largest and all keep each body moving alone alike, texel for texel. The two-part body against 12
  moving cubes (3,600 indices x instances against its 12), with a big mover behind the camera and one off the screen:
  the body's 2 primitives kept (both quads marked or boxed), no cube, the crowd bounded and never looked at whole (2
  geometries moving, in 1 body); all keeps the crowd too; with the body still, the crowd's nearest member alone (one
  instance of its batch: 25 of 25 texels round it marked, 0 round another). The box from z 4 to 9 through the camera's
  plane: u 0.599-1.000, depth 0-0.977 (7fa8ce31: the whole screen, 0-1). A dropped frame: the resolve blends 1, 1, then
  0 on the frame after it, then 1. The hysteresis: the quad (by its pose) stays kept against a box 1.06 times its
  texels, which a fresh window keeps; a box 1.96 times it is kept; that box, kept, shrunk to 0.90 of the quad (over 1 /
  1.25 of it), the quad is kept at once (no hysteresis for a rigid body); between two posed bodies, the kept quad stays
  against the two-part body at 1.19 times it, the body at 1.62 times is kept, the kept body stays against the quad at
  1.06 times it (fresh windows keep the larger each time). A moving body without bounds yields to a tiny moving cube
  (boxed alone, 19 texels); alone moving, it is kept (with the boxes, the whole screen). v2's perf gate (above): the
  walking body kept and no rigid instance looked at whole; the body still, an enemy kept, enemies looked at whole and no
  shot. The lean frame keeps `_lean_spot`; the fallbacks report LINEAR; 0x4 is refused by the present, the prewarm, a
  render into a target and its prewarm; LINEAR with `taau_flags` 0xff is LINEAR's frames byte for byte; each variant 56
  of 56 frames byte for byte in two windows; the still scene 5.68 levels from TAA at the render size's target (LINEAR
  9.31), the striped body's inside 17.28 moving and 16.34 four frames after it stops (LINEAR 13.70; Round 9's unmasked
  36.6). The cost-log run: every line `tier=lean`, `taau_resolve_ms` on every pass line, `taau_moving_ms` with the
  silhouette alone.
- **The Swift suite:** 307 tests, 2 skipped, 0 failures.
- **clang 19 `-Wall -Wextra -Wpedantic -Werror`, native and as `__APPLE__`:** `btbh_gpu_scene.c`, `btbh_gpu_fsr3.c`,
  `btbh_gpu_model.c`, the smoke, the frame bench, the order test and the bound test, 14 of 14 clean; MSVC `/W4 /WX`
  builds them.
- **Merge with `feature/0.27.0-start`** (`947f6685`, a trial `git merge-tree` of this tree): everything merges
  cleanly (of the files both change: the scene, the model loader, the internal and public headers, CMake, the order
  test) but `CHANGELOG.md` on `[Unreleased]`, where each adds its 0.27.0 section: keep both.
- **Not run:** nothing on an Adreno, on Android or on Metal (`tools/check.sh`'s Darwin branch was read, not run); no
  Vulkan validation layers on this machine.

### A pipeline cache

On `feature/0.27.0-pipeline-cache` (from `feature/0.27.0-start`'s `053d0f98`), for Be The Bullet Hell v2's Android start:
the production form of Round 10's diagnostic Vulkan pipeline cache (`diag/start-prewarm-round10`, `e928e11a`; its
threaded prewarm and `BTBH_GPU_DIAG_UNIQUE_SHADERS` aren't ported), with an SDL patch the repository carries. New calls,
types and a CMake option; no struct or call changed. A host that names no file changes nothing, and an unpatched SDL,
Metal or any other backend runs as before. Shaders: unchanged.

Why: on v2's Xiaomi 12X (Adreno 650) Round 10 measured its title prewarm at 4.9 s without a pipeline cache, 1.45 s with an
empty one (the Adreno reuses compiled stages within one `VkPipelineCache`) and 0.12 s with a warm one; tap-to-menu 7.7 s,
4.3 s and 2.9 s. The Adreno kept the data (the file 431,251 bytes, its driver data all there after the load), the save
took 1.4 ms, and an unchanged cache wasn't written again.

#### Added
- **`btbh_gpu_device_create_ex`** with **`BTBHGPUDeviceOptions`** (`pipeline_cache_path`: the file, UTF-8; seven reserved
  words, zero, refused otherwise): the host names the file, in its own data folder; the renderer never picks a folder.
  `btbh_gpu_device_create` is `_create_ex` without options. `BTBH_GPU_HAS_PIPELINE_CACHE`.
- **`btbh_gpu_device_pipeline_cache_status`** (`BTBHGPUPipelineCacheStatus`): the state (`OFF`, `UNAVAILABLE`, `EMPTY`,
  `LOADED`, `REJECTED`), its reason (23 of them: `SDL_UNPATCHED`, `NOT_VULKAN`, `NO_FILE`, `HASH_MISMATCH`,
  `OTHER_DRIVER`, `ENVIRONMENT_INVALID`, ...), the file's size, the driver's data handed over, the driver's cache's
  size just after the load
  (the proof the data reached the driver), the last save's sizes, the saves written, unchanged and failed, the load's
  and the last write's milliseconds, and the load's and the last save's words. Any thread.
- **`btbh_gpu_device_pipeline_cache_save`**: saves now (v2: when the app goes to the background, where Android may kill
  it without a shutdown); `BTBH_GPU_OK` when the file holds the driver's data afterwards or there is no cache,
  `BTBH_GPU_DEVICE_FAILURE` when the save failed (the file as it was). Any thread while the device lives; saves are
  serialised under the cache's mutex.
- **The file** (`src/gpu/btbh_gpu_pipeline_cache.c`): a 48-byte header ("BTBHVKPC", format 2, the header's size, the
  renderer's version, the driver's data's size and a 64-bit hash of it: FNV-1a's constants on 64-bit words with an
  xorshift and splitmix64's finaliser), then `vkGetPipelineCacheData`'s bytes. Round 10's format 1 files are rejected.
- **The checks, before anything reaches SDL or the driver:** the file's size against
  `BTBH_GPU_PIPELINE_CACHE_MAX_BYTES` (64 MiB, read only if under it; v2's title cache is 0.4 MB), the magic, the format
  and header size, the renderer's version (another renderer version starts the cache fresh, so the file never piles up
  old renderers' pipelines; a game update that keeps the renderer's version doesn't: Limits), the data size the header
  gives (cut short, appended to), the hash, and the driver's own
  `VkPipelineCacheHeaderVersionOne` at the data's start against the device's: its size and version, `vendorID`,
  `deviceID` and `pipelineCacheUUID` (a driver update). The device's header comes from its empty cache's data, read
  through the patch's hook after the device is made and before any pipeline. Any failure: `REJECTED` and why, nothing
  handed over, the cache starts empty, the first save with pipelines in it replaces the file. The patch checks the
  header again inside SDL.
- **Saves:** after the outermost scene prewarm (window, views, renders into targets) when the driver's cache may hold
  what the file doesn't (a pipeline made since the last load or save; or, asked at most every 2 s by prewarms that
  made none, a driver size query's answer other than the one that went with the file: SDL's own blit pipelines are
  counted by no one), at most once every 2 s while prewarms keep making them (Round 10's throttle, kept: v2's graphics
  measure prewarms in parts; its first part saves, then every 2 s, and the first call that makes none saves the rest;
  after a failed save, 2 s in any case); at `btbh_gpu_device_shutdown` on the same condition (the size always asked);
  on the host's call. Nothing is written when the driver's data has the size and hash the file holds (the host's save
  also writes a file gone missing; the prewarms' and the shutdown's only when something is new), nor ever for an empty
  cache, by the size asked or the bytes given (a rejected file stays until there is something to replace it with). A
  save reads the driver's data size, the data into a buffer of that size (its capacity kept apart from the size the
  driver gives back), then the size again: a cache that changed meanwhile (pipelines made on another thread) is read
  again at its new size and written if it held still that time; if it moved again, nothing is written ("the driver's
  cache changed while it was read": a failed save, tried again later); a size past the buffer or under the driver's
  header is refused, and the data must start with the device's header, whole. A write goes to `<file>.<process id>.tmp`, is closed and renamed over the file (`SDL_RenamePath`:
  `MoveFileExW` on Windows, `rename` on Android): a kill leaves the old file or the new one; a failed save removes its
  temporary; another process's temporary is never touched.
- **The log** (`SDL_Log`, logcat on Android), only when a file is named: one line a device at its creation
  (`BTBH_GPU_PIPELINE_CACHE <file> (the host's): loaded: ... the driver's cache holds ... bytes`, `empty (no file yet: a
  first start)`, `rejected (another driver's: the pipelineCacheUUID differs (a driver update)): ...`, `unavailable (this
  SDL has no pipeline cache: ...)`), a line for each file written, one for the first save a device finds with nothing
  to write, one for each failed save.
- **One live device per file** (a second gets `UNAVAILABLE`, `FILE_IN_USE`); paths compared as given. A device whose
  cache turns out unusable (an unpatched SDL) lets the file go at once.
- **`BTBH_GPU_PIPELINE_CACHE`** (tests, benches, phone runs; read at each device's creation): a path wins over the
  host's; `0` turns the cache off over the host's file (`OFF`, `TURNED_OFF`); a switch's value (`1`, `on`, `true`,
  `yes`, `off`, `false`, `no`, any case) is refused, never a file's name: one error line, `OFF`,
  `ENVIRONMENT_INVALID` (reason 23). Spaces, tabs and line ends around the value are left out to tell those apart (`0 `
  is off, ` 1 ` refused, only spaces is unset); a path is taken as given.
- **`patches/sdl-vk-pipeline-cache.patch`** (hook version 2; `.gitattributes` keeps `patches/*.patch` byte for byte): SDL
  3.4.22's Vulkan backend (`external/SDL` at `4efb4a0d`), one C file, 167 lines added and 3 changed; SDL's version,
  headers, exports and Java glue untouched. A creation property makes an empty `VkPipelineCache` that both create calls
  take; the device's properties hold `get_data` (`vkGetPipelineCacheData`, failing on `VK_INCOMPLETE` too: no partial
  data) and, new since Round 10, `set_data`: the cache made anew from the file's data, after SDL's own header check,
  refused once the cache has grown. So the data goes to SDL only after the renderer has checked it against the device
  (Round 10 handed it over with the device's creation properties, before the device existed). The patch goes once SDL
  has a pipeline cache of its own (libsdl-org/SDL#11629).
- **CMake:** `BTBH_SDL_SOURCE_DIR` (SDL's tree; empty, the default, is this checkout's submodule) and
  `BTBH_SDL_PATCH_PIPELINE_CACHE` (default `OFF`): a copy of the tree in the build folder (`sdl-patched-src`: `git
  archive` of the SDL folder's own tree at HEAD, so every file gets the time it is unpacked, with `core.autocrlf` off;
  its own `git init`, `git apply --check`, `git apply`), stamped with the patch's SHA-256 and the SDL folder's tree id
  (not the commit: SDL inside a larger repository isn't made again for other folders' commits). The patch and the SDL
  tree's git `HEAD`, `logs/HEAD`, its branch's ref, `packed-refs` and a reftable's `tables.list` (those that exist) are
  configure dependencies, so a new patch or an SDL bump makes `cmake --build` configure again by itself; a stamp that
  changed makes the copy again and deletes SDL's objects, so SDL is built again whole from the new copy
  (`cmake/BTBHPatchedSDL.cmake`). The patched configure refuses an in-source build, and never deletes a folder that is,
  or lies inside, SDL's tree or the project's source (outside the build folder), nor one holding a `CMakeLists.txt` or a
  `.git`: it stops with what the folder is. The default build, CHIMERA's, is the submodule as before.
- **Swift:** `GPUDeviceProbe(request:debugMode:pipelineCachePath:)` and `GPUWindowProbe(..., pipelineCachePath:)`,
  `GPUPlatform.pipelineCachePath` (before `openWindow`), `pipelineCacheStatus` (`GPUPipelineCacheStatus`,
  `GPUPipelineCacheState`, `GPUPipelineCacheReason`) and `savePipelineCache()` on all three; defaults keep the old calls.
- **`tools/pipeline_cache_file.py`:** a file's header and hash (`info`), and copies that look like a driver update
  (`driver-update`: a `pipelineCacheUUID` byte changed, the hash made again) or another renderer version, for the
  phone's runs.
- **Tests:** `btbh_gpu_pipeline_cache_smoke` (CTest) on Round 10's v2-like title prewarm (82 pipelines), a device each
  step. Every build: no file (`OFF`, no line, the save a no-op), a reserved word refused, `BTBH_GPU_PIPELINE_CACHE=0`, a
  path too long, a file in use (or the first device's own reason when its cache is unusable), seven switch values in
  `BTBH_GPU_PIPELINE_CACHE` (`ENVIRONMENT_INVALID`, no such file). With the patched SDL: cold (`EMPTY`, saved after the
  prewarm, no `.tmp`; a second window's prewarm held back by the throttle, then unchanged; an explicit save with
  nothing made: unchanged), warm
  (`LOADED`, the patch's load "accepted", the driver's cache 1,023,066 bytes after the load against the empty cache's
  36, the same prewarm and frame byte for byte, unchanged after the prewarm, the file's bytes as before), the explicit
  save (an FXAA frame's lazy pipeline written, then unchanged), the shutdown's save (a Lanczos frame's), 13 refused
  files (20 bytes, half its data, 16 bytes appended, another magic, format 1, an older renderer version, a flipped data
  byte, another `vendorID`, `deviceID`, `pipelineCacheUUID`, Vulkan header version or size with the hash made again, 64
  MiB + 1 byte), each `REJECTED` with its reason, the patch's load still "empty" (nothing handed over), the driver's
  cache 36 bytes, drawn as cold, saved good again; a folder at the path (`READ_FAILED`, every save failing, a prewarm
  that makes nothing right after a failure not trying again, the explicit one `BTBH_GPU_DEVICE_FAILURE`, no `.tmp`);
  this process's temporary left behind written over, another process's untouched; the environment's file over the
  host's; a driver cache that moves while it is read, through a `get_data` the test puts in
  (`btbh_gpu_pipeline_cache_test_get_data`): one that keeps growing (the prewarm's and the host's saves read it twice
  and write nothing), a size past the buffer, a read under the driver's header, a failed read (refused), one that grew
  once (read again, written whole), then `LOADED`; and saves from another thread all through 3 cold prewarms with the
  real driver (every file whole, every next load `LOADED`). One load line a device. Unpatched, the cache part says why
  and is skipped; on Metal it expects `NOT_VULKAN`. It skips itself (77) without a device, so `check.ps1`'s and
  `check.sh`'s GPU lists don't name it. The Swift suite's `GPUDeviceProbeTests` checks the calls through Swift
  (`.unavailable` unpatched; patched: `.empty`, an empty cache not written, a canvas's pipelines saved, `.loaded`).
  `BTBH_CACHE_SMOKE_MODE=bench` times one prewarm.

#### Changed
- `btbh_gpu_device_create` calls `btbh_gpu_device_create_ex` with no options: the same device, unless
  `BTBH_GPU_PIPELINE_CACHE` names a file.
- The scene prewarm's note in `btbh_gpu.h` ("nothing is kept between runs") now names the cache.

#### Numbers (desktop: Windows 10, Ryzen 9 9950X, RTX 3070 Ti, Vulkan)
The smoke's bench (`BTBH_CACHE_SMOKE_MODE=bench`, the patched SDL's build): Round 10's v2-like title prewarm (82
pipelines, 113 objects) in a fresh process each, every process with its own empty `__GL_SHADER_DISK_CACHE_PATH` (so only
the file can make a run warm: NVIDIA's own disk cache starts empty), 7 rounds of the three interleaved, every other round
reversed, under the machine's perf lock. Medians:

| run | prewarm | its pipelines' creation | the device (with the load) | the load | the save |
| --- | ---: | ---: | ---: | ---: | ---: |
| no cache (`BTBH_GPU_PIPELINE_CACHE` unset) | 912.2 ms | 888.7 ms | 112.2 ms | | |
| cold (the file named, absent) | 895.6 ms (0.98x) | 870.7 ms | 114.7 ms | 0.32 ms | 1.40 ms (1,023,114 bytes) |
| **warm** (the file a cold run saved) | **93.7 ms (0.10x)** | **72.7 ms** | 117.0 ms | 5.18 ms | not written (unchanged) |

An empty cache costs nothing measurable here (the Adreno gained from it: 1.45 s against 4.9 s); a warm one makes the
prewarm's creations 12x faster on this driver, whose own disk cache is otherwise what makes later runs fast.

#### Checks
On the branch's code commit (`b19b1747`; Windows 10, Vulkan, RTX 3070 Ti):
- `check.ps1` on the submodule's SDL (`btbh-wt-0270-cache`): 70/70 (the start's 69 and `btbh_gpu_pipeline_cache_smoke`,
  its cache part skipped: "this SDL has no pipeline cache"), 114 shaders, the public headers C11/C++17. On a patched
  SDL's build (`BTBH_SDL_PATCH_PIPELINE_CACHE=ON`, `btbh-wt-0270-cp`): 70/70, the smoke with its cache part. In a
  patched build folder with a longer path (`btbh-wt-0270-cache-sdlpatched`) `btbh_gpu_scene_lean_smoke` and its
  `_runs_verify` fail one check, and only there: the missing-shader message it looks for `production_model_lean_spot.frag`
  in is cut at the report's 256 bytes by the longer path (260 bytes needed; 249 in `btbh-wt-0270-cache`), the smoke's
  own limit, not the patch's.
- The smoke on both builds: the patched one runs every step (12 s), the unpatched one the calls without a cache and
  the skip (2 s); both exit 0.
- Identity against 0.16.x's build (Round 11's references): plain, shared, noruns and verify, each also through
  `present_views`, and plain and verify with the cost log and its pass frames, on the unpatched build and on the
  patched SDL's build with the cache unset (20 runs); and on the patched build with `BTBH_GPU_PIPELINE_CACHE` naming one
  file for every process, a cold pass (the file absent at first) and a warm pass of the four modes (8 runs): 421 images
  a run, 0 px different, every run-verify line "0 mismatches", every smoke exiting 0. No `BTBH_GPU_PIPELINE_CACHE` line
  in the unset runs. The cold pass: 1 "empty", 43 loads as the smokes filled the file, 13 saves, 39 unchanged, no
  error; the warm pass: 44 loads, 0 saves, 44 unchanged; the file 15,293,275 bytes, no `.tmp` left.
- The Swift suite (GPU tests on): 307 tests (the start's 306 and the cache's), 2 skipped, 0 failures, against the
  unpatched build (the cache `.unavailable`) and against the patched SDL's (`.empty`, a save of 84 bytes, `.loaded`).
- clang 19 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`: `btbh_gpu_pipeline_cache.c`,
  `btbh_gpu_device.c` and the smoke, 6/6 clean; MSVC `/W4 /WX` builds them. The patched `SDL_gpu_vulkan.c` with
  SDL3-static's own flags (`-Wall -Wextra -Wpedantic`): the patch adds no diagnostic (one, as the pristine file: SDL's
  anonymous union at line 470).
- The patch: `git apply --check` clean on an LF copy of `external/SDL` at `4efb4a0d` (`git archive`) and on a copy of
  the Windows working tree (CRLF); `patch -p1 --dry-run` clean; built into SDL3-static for Windows x64 (MSVC) by
  `BTBH_SDL_PATCH_PIPELINE_CACHE=ON`. The submodule itself untouched (no change in its status).
- `tools/pipeline_cache_file.py`: its hash matches the renderer's on the bench's file; its `driver-update` copy is
  rejected as "another driver's: the pipelineCacheUUID differs (a driver update)" and saved again with the device's
  UUID; its `renderer-version 0.26.0` copy is rejected as "written by renderer 0.26.0, this is 0.26.1".
- v2's `build-android.sh` block (in the report, not v2's file): spliced into a copy of v2's script, `bash -n` clean; its
  stamps run here with a stubbed `cmake` (Git Bash): patched (a copy made and patched, built), again (nothing built),
  `BTBH_SDL_PATCH=0` (built from the submodule), again (nothing), patched again (built from the kept copy).
- A trial merge with `feature/0.27.0-phone-taau`: only `CHANGELOG.md` conflicts; with `feature/0.27.0-start`'s newer
  tip: clean.

After the review's fixes (`186c4281`; the same machine):
- `check.ps1`: 70/70 on the submodule's SDL and 70/70 on the patched SDL's short build folder (`btbh-wt-0270-cp`), the
  smoke with its cache part there; 114 shaders, the public headers.
- The smoke on both builds, exit 0: patched, every step above in 14-15 s (the moving cache: the prewarm's save and
  the host's read twice and write nothing, the size past the buffer, the 16-byte read and the failed read refused, a
  cache that grew once written whole and `LOADED` next; concurrent saves: 78,200 and 80,921 calls from another thread
  in two runs, 109 files written each, every file whole and `LOADED` next, NVIDIA never showing a moving cache);
  unpatched, the no-cache calls (a second device now says `SDL_UNPATCHED` itself) and the skip.
- Identity, the same 28 runs (the unpatched build and the patched one with the cache unset, 10 each; the patched one
  with one file for every process, cold and warm, 4 each): 0 px different, every run-verify line 0 mismatches, every
  smoke exiting 0, no cache line in the unset runs; cold pass 1 empty, 43 loads, 13 saves, 39 unchanged, 0 errors; warm
  pass 44 loads, 0 saves, 44 unchanged; the file 15,293,275 bytes, valid; no temporary of any name left.
- The Swift suite: 307 tests, 2 skipped, 0 failures on both builds (patched: `.empty`, the empty cache not written, the
  canvas's 8 pipelines saved, 45,866 bytes, `.loaded`).
- clang 19 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`: the three files, 6/6 clean (the
  `__APPLE__` run takes the `_WIN32` branch for the process id: `getpid`'s branch is compiled by the Mac and the NDK
  only). The patched `SDL_gpu_vulkan.c`: no diagnostic added.
- The patch (167 lines added, 3 changed; SHA-256 `feac47be...`): `git apply --check` clean on an LF `git archive` copy
  of `external/SDL` at `4efb4a0d` and on a CRLF copy of its working tree, `patch -p1 --dry-run` clean, built for
  Windows x64.
- The patched copy after an SDL bump (review M2), on `btbh-wt-0270-cp` with a clone of `external/SDL` standing in for
  SDL's tree (the submodule's pointer never moved): the new patch made the copy again and compiled SDL's 263 objects; the
  clone at the same commit kept it (0 compiled; its `.git\HEAD` among `build.ninja`'s configure dependencies); a commit
  in the clone, then `cmake --build` alone: CMake ran again by itself, the copy was made again (its files dated now), 263
  objects compiled, the commit's marker in `SDL3-static.lib`; back to the submodule: made again, 263 compiled, the
  marker gone.
- v2's `build-android.sh` block, now archiving `HEAD^{tree}`: `bash -n` clean, its stamps as before with a stubbed
  `cmake` (builds 1, 0, 1, 0, 1), the copied files dated now.

After the delta review's fixes (`70e02f10`; the same machine):
- `check.ps1`: 70/70 on the submodule's SDL and 70/70 on the patched SDL's short build folder (whose copy was made once
  more for the stamp's new form, the SDL tree's id).
- The smoke on both builds, exit 0 (patched: the steps above, a size query above the bytes read once then not again,
  an empty cache's bytes not written, no driver call by prewarms that make nothing within 2 s then one size query;
  concurrent saves 45,157 calls, 119 files, every next load `LOADED`; both: `" 0 \t"` off over the host's file, only
  spaces unset).
- An in-source configure, on a throwaway project calling `cmake/BTBHPatchedSDL.cmake` as `CMakeLists.txt` does, its
  `external/SDL` a fake git SDL with a commit and an uncommitted file (the real submodule never used): stopped, the
  fake SDL intact; SDL's binary folder pointed at the SDL tree, or at a folder of the project's source: stopped, both
  intact; a build folder inside the source (`out/build`): works; in a normal build folder a commit in the fake SDL made
  the copy again and deleted SDL's objects, with `.git\HEAD` and `.git\logs\HEAD` among `build.ninja`'s dependencies;
  SDL as a folder of a larger repository: a commit elsewhere kept the copy, a commit inside the folder made it again
  with that folder's files only.
- The M2 bump test again on the short patched build: a clone at the same tree kept the copy (0 compiled; its
  `.git\HEAD` and `.git\logs\HEAD` dependencies); a commit in the clone, then `cmake --build` alone: reconfigured, the
  copy made again (files dated now), 263 objects compiled, the marker in `SDL3-static.lib`; back to the submodule:
  263 compiled, the marker gone.
- Identity (the C that runs with the cache unset changed only by the env value's trimming): the unpatched build and the
  patched one with the cache unset, 10 runs each: 0 px different (421 images every run), every run-verify line 0
  mismatches, every smoke exiting 0, no cache line.
- clang 19 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`: the three files, 6/6 clean. The patch is
  unchanged (`feac47be...`): `git apply --check` clean on LF and CRLF copies, `patch -p1 --dry-run` clean.

After the release check's failure (`9cd652fa`, `254fa030`; the same machine):
- **The failure** (the release check's patched build, the machine loaded by other sessions): the smoke stopped at the
  cold step's "a second window's prewarm within 2 s of the save is not saved". The throttle held as designed: that
  prewarm ended more than 2 s after the first save, so it saved (`unchanged ... (81 pipelines made since the last load
  or save)`); the smoke's guard timed only that prewarm, not the frame, the second window and its scene before it. The
  release check's own binary under a like load: the same line in 1 of 3 runs. Not a library bug.
- **The fix, in the tests:** a test-only hook, `btbh_gpu_pipeline_cache_test_clock` (the internal header, beside
  `_test_get_data`), puts a test's clock in place of `SDL_GetTicksNS` for a device's 2 s (the last save's and size
  look's times, a prewarm's now); unset, as for every host, it is `SDL_GetTicksNS` as before, and durations stay on it.
  The smoke stops that clock for its steps' devices and the moving cache's, so every "within 2 s" check holds at any
  speed: the cold step's second window (then exactly one unchanged save), the folder step's and the moving cache's
  prewarm right after a failed save (the folder step's "2 failed saves" with it), the no-op prewarms' size look (the
  clock moved on 2.1 s instead of a sleep, and none right after). One check stays on `SDL_GetTicksNS`: 2.1 s after a
  save, a prewarm that makes nothing asks the size once (more time only makes it surer).
- **A driver crash under the same loads:** 3 loaded runs died with an access violation on a thread of the NVIDIA
  driver's own (`nvoglv64.dll` 32.0.16.2114: its worker routine, `+0xa3b690`, called into the DLL's data section
  through an object already freed; no renderer or SDL frame on that thread), each in the concurrent saves at one
  device's end and the next one's start. With no other device alive the driver stops 5 such workers at each device's
  end and starts them with the next, and the smoke makes some 40 devices (a host, one). The smoke's probe device now
  stays alive to the end (its cache off), which keeps them. With it, 11 runs under 32 busy processes:
  0 failures (before it, the first such run died).
- `check.ps1`: 70/70 on the submodule's SDL (151 s) and 70/70 on the patched SDL's short build folder (161 s). The
  patched smoke: 10 runs unloaded, 16-20 s each, exit 0; 11 runs with 32 busy Python processes (one a logical core,
  the CPU at 100 %; the sixth's stopped early when a bench took the perf lock, hence the eleventh), 185-465 s each,
  exit 0, the concurrent saves 449 to 310,996 calls a run, none refused; unpatched: exit 0. clang 19 `-Wall -Wextra
  -Wpedantic -Werror`, natively and as `__APPLE__`: the three files, 6/6 clean.

#### Run for the release

v2 ran all three for the release (v2's `build-android.sh` built the patched SDL with the NDK); the results are in
0.27.0's head above. Untried: the save at quit on the phone (MIUI blocks adb's input), and iOS.

- **The phone (v2, Xiaomi 12X), on the candidate's patched `libSDL3.so`:** the pipeline cache's runs, three of each,
  with `BTBH_GPU_LOG_LAZY_CREATION=1`: **cold** (the file absent: `empty (no file yet: a first start)`, then `saved ...
  (after a prewarm; ... pipelines made ...)`), **warm** (`loaded: ...; the driver's cache holds` about the file's data
  less 48 bytes, then `unchanged (after a prewarm)`), and a **driver update** (the file through
  `tools/pipeline_cache_file.py driver-update`: `rejected (another driver's: the pipelineCacheUUID differs (a driver
  update))`, the cache empty, saved again, the next start warm). Record the prewarm (`BTBH_GPU_PREWARM call=prewarm ...
  ms=`), tap-to-menu, the load's and the save's milliseconds and the file's size. Expected: about Round 10's 1.45 s
  and 4.3 s cold, 0.12 s and 2.9 s warm, the driver-update run as cold. A `rejected (every check passed, SDL refused
  it ...)` (`DRIVER_REFUSED`) on a warm run would mean the Adreno's cache header and its device properties disagree:
  safe, but no speed-up (note it). Then v2's own `btbh_gpu_device_create_ex` with its internal files folder and a save
  on going to the background (a "changed while it was read" line then is a save that overlapped a prewarm: harmless).
- **The Mac:** `check.sh` (the smoke's Metal path: `UNAVAILABLE`, `NOT_VULKAN`, nothing written) and the Swift suite.
- **Android's build of the patch:** the NDK's compile of the patched `SDL_gpu_vulkan.c` happens in v2's
  `build-android.sh` (no NDK here); Round 10's patch built there.

#### Limits
- **An SDL patch until SDL has its own cache** (libsdl-org/SDL#11629): v2's Android build applies it to a copy (the
  renderer's report gives the `build-android.sh` block); desktop builds opt in with `BTBH_SDL_PATCH_PIPELINE_CACHE`. A
  host with an unpatched SDL gets `UNAVAILABLE`.
- **Unchanged means byte for byte:** a driver that writes the same pipelines' data in another order would write the
  file again after each warm start (harmless, about a millisecond); NVIDIA and the Adreno write the same bytes.
- **No `fsync`:** a kill leaves the old or the new file; a power cut right after a save could leave a cut file, which the
  next load rejects (size or hash) and the next save replaces.
- **One file per live device**, compared by its path as given (two spellings of one file aren't caught; the rename is
  still atomic and a torn file is rejected).
- **`DRIVER_REFUSED`** (every check passed, SDL or `vkCreatePipelineCache` refused the data) isn't reachable from a test
  here: the renderer's checks are the patch's.
- **Saves from another thread:** the renderer has no lock around its own pipeline creation, so a save from another
  thread that overlaps it may find the cache moving and write nothing (tried again later). On NVIDIA 78,200 and 80,921
  saves from another thread through 3 cold prewarms (two runs) never met it; the path is tested with a `get_data` the
  test puts in. From the rendering thread it can't happen.
- **A read that failed is a reason to replace the file:** a file the load couldn't read (a sharing violation, say)
  counts as `REJECTED`, and a path whose look failed for any reason as no file: the run starts cold and its save
  replaces the file with its own pipelines (only that run's, not a lost speed-up beyond them).
- **A temporary another process left** (killed inside its ~1 ms write) stays beside the file: no process touches
  another's.
- **Only a new renderer version starts the cache fresh:** game updates that keep the renderer's version add their
  pipelines to the file; were it ever to pass `BTBH_GPU_PIPELINE_CACHE_MAX_BYTES` (64 MiB; v2's title cache is 0.4 MB),
  every save would fail and the file would stay as it is until the renderer's next version.

## [0.26.1] — 2026-12-02

0.26.1: upload batching, for Be The Bullet Hell v2's start on Android. A load's uploads (the geometry arena's copies,
every texture creation, custom meshes made with buffers of their own) now share one command buffer per device, on the
thread that made it, instead of one each: on v2's Xiaomi 12X (Adreno 650) a command buffer cost about 5.6 ms in the
kernel's GPU allocations, and v2's kit makes 4,656 arena copies. On that phone tap-to-menu goes from 62-73 s (the batch
off) to 18-27 s, and the libraries from 44-48 s to 3.1-4.4 s: a start's 10,369 uploads take 25 submits instead of
10,369. No struct, call or enum changed; hosts change nothing. `BTBH_GPU_UPLOAD_BATCH=0` turns it off,
`BTBH_GPU_LOG_UPLOADS=1` counts it. Shaders: unchanged (0.25.0's, 114).

The renderer's checks on the merged release (on 0.26.0): on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 67/67, the Swift
suite 306 tests (2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode, 0 px
different, 0 run-verify mismatches, the same through `present_views` with one view, with the cost log and its pass
frames on, and with `BTBH_GPU_UPLOAD_BATCH=0`; the views smoke passes in the four modes. An independent review (no
ordering or staging-lifetime bug on the device's thread; two lower findings) and two delta reviews (one high: a cap that
counted chunks' capacity; then nothing blocking) were all fixed before the release.

Be The Bullet Hell v2 adopted it and ran the release's guards:
- Xiaomi 12X (Android, Adreno 650; not rebooted, 45.8 °C), three cold starts each way, alternating: with the batch on,
  tap-to-menu 18.3-26.5 s and the libraries 3.10-4.39 s (the kit 0.87-1.32 s, its 4,656 arena copies 0.10-0.16 s of GPU
  calls); with `BTBH_GPU_UPLOAD_BATCH=0`, 62.2-73.0 s and 44-48 s. `BTBH_GPU_UPLOADS`: the start's 10,369 uploads (9,884
  arena copies, 120 textures, 365 custom meshes) in 25 batches and 25 submits, none submitted on its own, 0 failed, the
  same in all four starts with the batch on; 10,369 submits with it off. What's left of the start is the prewarm (117
  pipelines, 12-18 s, no pipeline cache) and the bodies' texture decode on the CPU (about 2 s).
- The Mac (Metal): `check.sh` 67/67 on the candidate, and v2 to its menu: the libraries in 838 ms (the kit 401 ms), 27
  submits, 0 failed, no error.
- Windows: v2's 1,677 tests and its UI tour's 154 shots (152 of 152 required), with no stale-handle or GPU error line.

### Upload batching

On `feature/0.26.1-upload-batch` (from master's `b5c0674f`: v0.26.0 and two CHANGELOG/CONSUMERS commits), for Be The
Bullet Hell v2's start on Android: the production form of the Mac's diagnostic `mac/diag-upload-batch` (`eb2b67e9`),
agreed with v2. No struct, call or enum changed; hosts change nothing. Shaders: unchanged (0.25.0's).

Why: on v2's Xiaomi 12X (Adreno 650) tap-to-menu took 49-62 s. simpleperf put 89 % of the load in the kernel's GPU
memory allocation (`ioctl_kgsl_sharedmem_alloc`), under SDL's `vkAllocateCommandBuffers` (37 %),
`vkBeginCommandBuffer` (36 %) and `vkCmdCopyBuffer` (19 %): `btbh_gpu_geometry_copy` acquired, recorded and submitted a
command buffer for every arena copy, about 5.6 ms a copy there against 0.025 ms on the Mac, and v2's kit makes 4,656 of
them (24-39 s of its 27-40 s). The diagnostic (the arena's copies in one command buffer, submitted at 512 and before
any other command buffer or submit) took the libraries from 33.7-47.6 s to 2.9-4.8 s and tap-to-menu to 16-28 s.

#### Changed
- **A load's uploads share one command buffer, the batch** (`btbh_gpu_device.c`, declared in `btbh_gpu_internal.h`):
  the geometry arena's copies (models' primitives, `BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS` meshes), the textures made
  from pixels or files (2D, with their mips; arrays; heightfields; a model's textures; font atlases) and the custom
  meshes made with buffers of their own are recorded into it, in one copy pass (a texture's mips end it for their
  blits; the next upload opens another), instead of a command buffer each. A batched upload's success means its copy
  is recorded; it is submitted at the next flush point. The batch is submitted ("flushed"):
  - after 512 ranges (`BTBH_GPU_UPLOAD_BATCH_COPIES`, the diagnostic's), or at its staging caps: the pool's bytes
    lent to its uploads at half the budget, or the pool's slots whose chunks hold its ranges at half the 16 (each such
    chunk pinned whole until the batch's fence), and its uploads' buffers of their own at half the budget (32 MiB
    without a budget). Before the upload that would pass a cap, or after the one that reached it. Neither staged bytes
    alone (chunks' unused tails let a batch pin all 16 slots: the first review) nor the chunks' capacity (one chunk of
    half the budget or more, made for an upload over a quarter of it, counted as full from its first range, and every
    batch that took a small range from it was submitted alone: the second review, 2,000 submits for 2,000 arena copies
    after a 4096 x 4096 texture at 128 MiB);
  - when an upload on the batch's thread finds the staging pool busy, can't make room from the chunks the batch
    doesn't hold, and the batch holds chunks of it. On that thread every busy acquire, with or without an open batch,
    first tries the pool again making room from chunks nothing is lent from (idle ones first, else ones the GPU may
    still read: SDL frees them after, so the pool can stand over its budget until then, as after 0.26.0's trim), then
    submits the batch and tries once more; so no upload of that thread, a streaming update's included, takes a one-off
    upload buffer while a chunk can be freed. On that thread this also covers a case 0.26.0's pool has: its 16 slots
    held by idle chunks too small for an upload while the budget has room (it drops chunks only to make room in the
    budget), so every bigger upload got a buffer of its own; with a 128 MiB budget, 16 chunks of 4 MiB do it. Other
    threads, and batching off, keep 0.26.0's fallback;
  - before any other command buffer the core acquires (the internal `SDL_AcquireGPUCommandBuffer` macro: a frame's, a
    render into a target's, a read-back's, an update's, the cost log's) and before any other submit (the counted
    submit macros), so everything submitted later runs after it, as each upload's own command buffer did;
  - before a read-back (`btbh_gpu_window_readback_presented_frame`, its HDR form), at a frame's start
    (`btbh_gpu_window_hdr_frame_start`, where every present and a scene prewarm start), before a wait for the GPU
    (`SDL_WaitForGPUIdle` through a macro, and before the scene prewarm's settling wait reads its count, so that the
    batch's descriptor cache comes back too), and at `btbh_gpu_device_shutdown`.
- **One batch a device, on the thread that made the device.** SDL uses and submits a command buffer only on the thread
  that acquired it (`SDL_gpu.h`), and Vulkan's command pools are per thread, so the batch can't be shared under a
  lock: uploads made on other threads are not batched (each submits its own command buffer, as in 0.26.0) and leave
  the batch alone; a flush point on another thread can't submit it. `btbh_gpu_device_shutdown` on another thread
  submits an open batch from that thread (the device is going). Both are documented limits (below).
- **Staging:** a pool range recorded into the batch stays lent until the batch is submitted (so its chunk neither starts
  again from 0 nor is trimmed or dropped), then is read by the batch's fence like any upload's; an upload buffer of its
  own is released once recorded (SDL frees it after the batch has run). A budget lowered meanwhile trims only idle
  chunks, as before.
- **A failed batch submit:** every one is logged (`SDL_Log`, logcat on Android: its uploads, their copy ranges, the
  flush point and SDL's error), and the next upload that would join a batch on that device fails with "An earlier
  upload batch failed to submit, its <n> uploads (<m> copy ranges) lost: <SDL's error>" in its report; later uploads
  batch again. The failed batch's pool chunks aren't trusted again (as a failed upload's), and an untrusted chunk now
  stays so: a later successful submit that read it (a batch's, or 0.26.0's own-submit path's) no longer gives it a
  finished serial back, so nothing is lent from it again; it goes when a trim (a budget lowered, or room needed for a
  new chunk) or the batching thread's retry drops it, once nothing is lent from it. A batch that can't be opened (its
  acquire or copy pass) fails that upload with SDL's error, as 0.26.0's acquire did.
- **Not batched** (counted): texture updates (`btbh_gpu_texture_update_rgba8`), custom mesh updates, instance buffer
  uploads with a submission of their own, the BRDF table and the SDF terrain's mask: a host may stream them each
  frame; uploads recorded into a waiting frame and queued uploads stay in their frame.
- **`BTBH_GPU_UPLOAD_BATCH=0`**, read when a device is made, turns it off for that device: 0.26.0's command buffer an
  upload, the same calls in the same order (only the counts below are kept). For this release.
- **`BTBH_GPU_LOG_UPLOADS=1`** prints a `BTBH_GPU_UPLOADS` line at the first frame's start after a load's uploads and
  at the device's shutdown: the uploads of each kind since the last line and those submitted on their own (arena,
  textures, custom meshes, instance buffers, others), the batches and why each was submitted (`count`, `bytes` for the
  caps, `acquire`, `submit`, `readback`, `frame`, `wait`, `release`, `pool`), every submit the core made, failed
  batches, lost uploads, and `pool_fallbacks=n/m`: uploads the busy pool gave a buffer of their own, m of them while
  the batch was open. With the batch off it gives 0.26.0's counts.

#### Counts and numbers
On Windows (Vulkan, RTX 3070 Ti), uploads and the core's submits, with the batch on and with `BTBH_GPU_UPLOAD_BATCH=0`:
- `btbh_gpu_upload_batch_smoke`'s load (2,400 arena copies, 209 textures, 150 plain custom meshes): 2,759 submits off,
  **6** on (5 batches at 512 ranges, 1 at the wait).
- The frame bench's `ring+arena` scene, made: 514 arena copies, 3 textures, 33 custom meshes, 9 instance buffer
  uploads: 559 submits off, **11** on (2 batches and the 9 instance buffer uploads, not batched).
- A load the size of v2's kit (the smoke's `BTBH_UPLOAD_BATCH_SMOKE_BENCH`: 2,328 shared meshes, so 4,656 arena copies,
  100 textures of 64 x 64 and 200 plain meshes; a new device each time, timed to the end of a wait for the GPU, six
  loads each way in alternating order, under the machine's perf lock): **11 submits, 23.8-36.1 ms (median 32.9)** on,
  4,956 submits, 218-389 ms (median 248) off. Windows doesn't show the Adreno's 5.6 ms a command buffer; the counts
  are what carries over. After the review's fixes the counts are the same (no cap or pool flush in this load).
- The smoke's pool under pressure (a 128 MiB budget, 20 textures just over 4 MiB, a whole texture updated mid-batch,
  the budget cut to 32 MiB under an open batch): at most 8 chunks a batch, 1 flush at the caps, 1 for the pool, no
  one-off upload buffer, every byte read back. With the slot cap taken out a batch held 13 chunks; with the retry
  taken out the busy pool gave 11 one-off buffers while the batch was open.
- The smoke's big chunks (the second review's probe): a 4096 x 4096 texture at a 128 MiB budget, with and without a
  wait after it, a 3000 x 3000 one, and a 1500 x 1500 one at the default budget, each on an emptied pool and followed
  by 2,000 arena copies: 4 submits each with the batch on (2,000 off), every byte read back. Capping on the chunks'
  capacity instead brings back 2,000.

Checks on the branch, before and again after the independent review's fixes (Windows, Vulkan): `check.ps1` 67/67
(0.26.0's 65, `btbh_gpu_upload_batch_smoke` and its `_off` run); the Swift suite 306 tests (2 skipped, 0 failures);
identity against 0.16.0's build in four modes, 421 images a mode, 0 px different, 0 run-verify mismatches, the same
through `present_views` and with the cost log and its pass frames on; the views smoke in the four modes; the changed C
files through clang 19 `-Wall -Wextra -Wpedantic -Werror` natively and as `__APPLE__`. The SPIR-V outputs are byte for
byte 0.26.0's. An independent review found no ordering or staging-lifetime bug on the device's thread; its findings 2
and 4 are fixed above, and a delta review's finding on that fix (the chunk-capacity cap, its probe's 2,000 submits after
a big texture) too: the probe's four cases now take 4 submits each, and the checks above ran again on the fix. v2's runs
for the release, on the Xiaomi, the Mac and Windows, are above.

#### Limits
- **Uploads from a thread other than the device's are not batched**, and a flush point there can't submit the
  device's thread's batch: a host that uploads on the thread that made the device and hands the resource to GPU work
  on another thread (a read-back, an update) before the device's thread acquires, submits, presents or waits again
  may see that work run before the batch; turn the batch off there. The renderer's consumers are single-threaded
  (v2's and CHIMERA's Rust `Gpu` types hold raw pointers and aren't `Send`; the Swift layer is `@MainActor`).
- **Shutdown from another thread** submits an open batch from that thread, against SDL's rule, since the device is
  going and nothing else of it may run then.
- **What a batched upload's success means:** its copy is recorded; it is submitted at the next flush point. A failed
  batch fails a later upload, not the ones it held (their resources exist with undefined contents).
- Only the arena's copies, texture creation and plain custom mesh creation are batched; updates and instance buffer
  uploads keep a command buffer each (counted as `others`, `custom_meshes` and `instance_buffers` own submits).
- A load's batch is still split wherever another command buffer is acquired between its uploads: an update, an
  instance buffer upload, a render into a target, a prewarm.
- Measured here on Windows (RTX 3070 Ti, Vulkan) only; the Adreno's numbers with this build are v2's (above).

## [0.26.0] — 2026-12-01

0.26.0: SDL 3.4.22, for Be The Bullet Hell v2. `external/SDL` goes from 3.4.2 to 3.4.22 (`4efb4a0d`). The renderer now
reads SDL's flag for a lost Vulkan surface and makes the surface again itself, on every platform: SDL's own re-make
destroys the surface before its swapchain, leaks the old swapchain and keeps a destroyed handle when it fails (reported
upstream as libsdl-org/SDL#16878). On Android it asks SDL for no image while the window is minimized or hidden. A Steam
Controller and the Steam Deck's controls report the new `BTBH_GPU_GAMEPAD_TYPE_STEAM` (12). The frames in flight are set
only when they change, and a canvas scissor is clamped to its target. No struct changed. Hosts: rebuild SDL 3.4.22 and
everything that links it; Android apps take 3.4.22's Java sources. Shaders: unchanged (0.25.0's, 114). Rust bindings:
regenerate for the new enum value.

The renderer's checks on the merged release (on 0.25.0): on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 65/65, the Swift
suite 306 tests (2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode, 0 px
different, 0 run-verify mismatches, the same through `present_views` with one view and with the cost log and its pass
frames on; the views smoke passes in the four modes. The shader outputs are byte for byte 0.25.0's. An independent
review (1 high, 1 medium, 5 low) and a delta review (4 low) were all fixed before the release.

Be The Bullet Hell v2 adopted it (SDL 3.4.22 rebuilt on every platform, with 3.4.22's Java sources on Android) and ran
the release's guards:
- Xiaomi 12X (Android, Adreno 650): home five times in a stage, five times in the menus, and a 120 s trip to the browser
  all come back, with 0-1 frames skipped and no canvas or window failure; the surface is made again in 103-240 ms. HDR
  isn't offered there.
- iPhone Air (Metal, vsync, `HDR_EXTENDED_LINEAR`): six leaves and returns (home and lock) with no Metal error and no
  frame skipped; a saved run resumes paused; five display and graphics changes make five prewarms with no pipeline and
  one HDR set.
- Metal: `check.sh` 65/65 and the Metal build.
- Windows: v2's 1,604 tests and its UI tour's 146 shots, unchanged.

Still to run after v2 pins this tag: the Xiaomi's recents and power rounds by hand. `BTBH_GPU_GAMEPAD_TYPE_STEAM` (12)
is untested on hardware: v2's owner has no Steam Controller. The owner's own pad works with 3.4.22 on the Steam Machine
under Proton (several sessions, the game's controls and the menus; its type line wasn't kept).

### SDL 3.4.22

On `feature/sdl-3.4-bump` (from `candidate/v0.25.0`, `6d3672e9`), for Be The Bullet Hell v2. `external/SDL` goes from
`release-3.4.2` (`683181b4`) to `release-3.4.22` (`4efb4a0d`, tagged 2026-11-30; 822 commits; its GitHub release page
was published on 2026-12-01). `external/SDL_shadercross` is unchanged: it embeds no SDL, builds against the renderer's
(it takes the parent's `SDL3::SDL3-static`), and its 345 outputs are byte for byte 0.25.0's. No struct changed; one enum
value is new.

Hosts:
- **Rebuild SDL 3.4.22 and everything that links it:** the prebuilt `SDL3-static` (CHIMERA's `tools/build_prebuilt.ps1`,
  v2's `tools/stage_prebuilt.py`), the renderer's CMake builds (`build-gpu-game.ps1/.sh`), and the Swift package's link.
  Don't mix a 3.4.2 `SDL3-static` with this renderer: its Android loss handling and the gamepad type below assume
  3.4.22.
- **Android (v2):** take SDL 3.4.22's Java sources (`android-project/app/src/main/java/org/libsdl/app/`) into the app
  with the native library. `SDLActivity` checks that its version is the library's and refuses to start otherwise, and
  the native methods changed (`onNativePadDown` and `onNativePadUp` take the key's scan code). The background events now
  arrive while the app is in the background (53d026e, below): what the game does on them runs then, not on its return.
  The pump rule (0.24.1) stands.
- **Rust bindings:** regenerate for `BTBH_GPU_GAMEPAD_TYPE_STEAM`; bindings from 0.25.0's header stay memory-safe
  without it (a Steam pad's type then reads 12 with no constant for it). **Swift:** `GPUGamepadType` gains `.steam`; an
  exhaustive `switch` over it needs the case.
- **Gamepad glyphs:** a Steam Controller and the Steam Deck's own controls (read through SDL's HIDAPI driver, not
  Steam's virtual pad) report `BTBH_GPU_GAMEPAD_TYPE_STEAM` (12) instead of `STANDARD` (1); give them their glyphs or
  treat them as `STANDARD`.
- **Shaders:** unchanged (0.25.0's).

#### SDL changes that reach the renderer
- **A lost surface on Vulkan.** [3939fb0] (3.4.6): when `vkAcquireNextImageKHR` itself returns
  `VK_ERROR_SURFACE_LOST_KHR`, the acquire returns true with no image and no error, and SDL's next acquire destroys the
  surface and makes one from the window (`SDL_gpu_vulkan.c:10139`-`:10156`, `:10219`-`:10224`). That re-make takes
  Android's current `ANativeWindow`, which is NULL while the app is in the background: it then fails ("Failed to
  recreate Vulkan surface!") and keeps the destroyed handle, which SDL's next acquire and a release destroy again; it
  also drops the old swapchain without destroying it, and fails a window whose new surface doesn't offer its HDR
  composition (also on SDL's main). The renderer's adaptation is below. When the swapchain's own re-make meets the loss
  first (0.24.1's case, v2's crash), SDL still fails the acquire with the support query's error, as in 3.4.2: the
  renderer's recovery stays. [0a7820f] (3.4.14): a claim from a NULL `ANativeWindow` almost always fails ("Android
  native window is not available for surface creation, usually because of backgrounding") instead of crashing in the
  driver; the renderer's try at a frame's start then fails and is tried again at the next frame. Almost:
  `Android_Vulkan_CreateSurface` checks the window without SDL's `Android_ActivityMutex` and reads it again for the
  driver, so a drop on the Java thread between the two still hands the driver NULL or a released window (SDL's race,
  nanoseconds wide). [7eaceaa] (3.4.14): `SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER` is cleared when the `ANativeWindow`
  goes. [a92c2f3] (3.4.22): a claim whose new surface is 0 x 0 keeps the window and makes the swapchain at a later
  acquire (3.4.2 kept nothing and leaked the surface); the renderer's check for a claim SDL didn't keep now passes
  there. The error texts the renderer reads are unchanged: `VK_ERROR_SURFACE_LOST_KHR` and
  `VK_ERROR_NATIVE_WINDOW_IN_USE_KHR` after the Vulkan call's name, "This surface does not support presenting!" and
  "Failed to recreate Vulkan surface!".
- **Vulkan synchronisation and memory** (the same pictures here; below): textures move between usages with one barrier
  over the whole texture instead of one a subresource, 3D textures' subresource barriers cover every slice ([ee49e69],
  [1704eb5], 3.4.10); a buffer with several read usages takes all of them in its barriers, where 3.4.2 took only the
  first ([e101570], 3.4.14; each of the renderer's buffers has one usage); the defragmenter no longer moves an
  allocation that a pending transfer uses and barriers the old copy ([96c4104] 3.4.4, its crash fixes [543b8b9] 3.4.6
  and [d348116] 3.4.10; [9326474] and 3D mips [6d84236] 3.4.22); a texture whose memory couldn't be bound is no longer
  destroyed twice ([e2ba643], 3.4.20); leaks in the command buffer's acquire and pool ([8bf6e23], [c226a67]). A resolve
  target's framebuffer is looked up by its own layer and level ([4efb4a0], 3.4.22; the renderer resolves nothing).
  `SDL_GenerateMipmapsForGPUTexture` still blits zero-sized levels on Vulkan, so the renderer's own blits of them (since
  0.14.1) stay.
- **New refusals** (the renderer meets none; `check.ps1` runs smokes in SDL's debug mode): a buffer or transfer buffer
  under 4 bytes ([b8f305a], 3.4.22, always); `first_binding + num_bindings` past `MAX_VERTEX_BUFFERS` ([1e0bcb5],
  3.4.20, always); a NULL fence in `SDL_WaitForGPUFences`'s list ([3eb8ec9], 3.4.22, always); in debug mode a 2D texture
  with a layer count other than 1 ([7a827b1], 3.4.10), a transfer buffer's usage ([81c39b0], 3.4.14), a viewport or
  scissor larger than the pass's targets ([2224531], 3.4.18) and a multisample texture bound as a sampler ([42c7543],
  3.4.18). Depth array textures are allowed ([a14da0d], 3.4.10; the renderer's feature probe asks the backend and is
  unchanged).
- **Metal** (not run here): fences are the command buffer's own status, and a wait blocks in `waitUntilCompleted`
  instead of spinning ([6c10cdb] and [7e593a2], 3.4.14; the CPU that RFC 0022 saw spin at 51 % on the Mac);
  `SDL_QueryGPUFence` ([b79a5e2], 3.4.16) and `SDL_SubmitGPUCommandBufferAndAcquireFence` ([39664f3], [51ef86a], 3.4.18)
  race-free; samplers and storage are bound again after every pipeline switch ([bcbdcaf], 3.4.14); the blit's sampler is
  zeroed before it is made ([75b812f], 3.4.20); a lock in the pending destroys ([cc150bc], 3.4.6) and an ARC leak of a
  window's data ([cb99c46], 3.4.18).
- **Android** (not run here): the pump reads its own pause state ([53d026e], 3.4.22). With the default
  `SDL_HINT_ANDROID_BLOCK_ON_PAUSE`, 3.4.2 blocked inside the pump that handled the pause until the resume, so a game
  saw the background events only on its return; 3.4.22 returns from that pump once, so the game sees them in the
  background and runs one more loop iteration with the window minimized before the next pump blocks (on Android the
  renderer doesn't ask SDL for that frame's image, below); with the hint off, other threads' events no longer keep the
  pump from returning. The keyboard focus comes back after the background ([628c35c], 3.4.20); the controllers' USB
  access is let go in the background and claimed on the input thread ([a97d8b3] 3.4.10, [c7e04ec] 3.4.20); gamepad
  mappings keep their first button ([7e101bd], 3.4.10) and Joy-Cons map right ([3013f97]); controllers' motion sensors
  ([52b6bce], 3.4.10); SDL wakes to poll joysticks and sensors ([04937d7], 3.4.22); the window surface's pixel formats
  ([d3926e7], 3.4.22; not the GPU swapchain).
- **Gamepads:** `SDL_GAMEPAD_TYPE_STEAM` ([fc6a7f4], 3.4.18); missing joystick axes ignored ([e5a1919], 3.4.18); no busy
  loop in the joystick thread on Windows during a device change ([0bf801b], 3.4.20); no fake 10 % battery from XInput
  pads ([ef9963d], 3.4.10); many controllers added or remapped.
- **Desktop video:** the Windows desktop mode scaled for DPI-unaware processes ([62c1160], 3.4.22; SDL's default
  awareness is per-monitor v2, so the renderer's windows see no change); X11 no longer reports a hidden window minimized
  ([700368e], 3.4.20); Wayland sets the SDR white level of HDR displays ([78397bd], 3.4.20). HDR metadata and the HDR
  properties' refresh after a display move (#16068) are still not in 3.4.
- **D3D12** fixes (a minimized window's 8 x 8 swapchain, the frame counter, fences, samplers): the renderer has no D3D12
  shaders and doesn't use it.
- **No API the renderer uses was deprecated or removed.**

#### Changed
- **The renderer makes a lost surface itself; SDL's own re-make never runs.** SDL 3.4.6 and later flag the surface
  (`needsSurfaceRecreate` and `needsSwapchainRecreate`) where `vkAcquireNextImageKHR` or `vkQueuePresentKHR` meets
  `VK_ERROR_SURFACE_LOST_KHR`, answer the acquire with no image and the present with success, and make the surface again
  at their next acquire. That re-make makes the new swapchain without retiring the old one: on Windows the old one keeps
  the window, so the re-make fails with `vkCreateSwapchainKHR VK_ERROR_NATIVE_WINDOW_IN_USE_KHR` and every claim after
  it the same way (the review's experiment on this PC: the window dead after the 60-frame bound). On Android in the
  background it fails ("Failed to recreate Vulkan surface!", a failed present) and keeps the destroyed surface, which
  SDL destroys again later; and it fails a window whose new surface doesn't offer its HDR composition. So, on every
  platform:
  - **SDL's flag is read** (`btbh_gpu_window_sdl_remake`: SDL's Vulkan window data, the property
    `SDL.internal.gpu.vulkan.data`, its first fields the same in every SDL from 3.4.2 to 3.4.22 and on main; checked on
    every read, and "unknown" for an SDL outside those versions or data that doesn't hold the layout). A re-make SDL has
    pending is taken by the renderer: at a frame's start (made there, and that frame draws), at
    `btbh_gpu_window_set_present_mode` and an HDR switch (kept for the new swapchain, SDL not asked), and at an acquire
    (the frame skipped with `BTBH_GPU_OK`, made at the next frame's start). An acquire with no image and the flag set
    (3939fb0's answer) is the loss; with no flag it is a hidden window's or a 0 x 0 surface's
    (`VULKAN_INTERNAL_TRY_AGAIN`), a frame with no image as before. Where the flag can't be read, no image for a window
    that can show (shown, not minimized, not 0 x 0) is the loss: a misread costs one release and claim.
  - **On Android SDL isn't asked for an image while it reports the window minimized or hidden**: the app is in the
    background (SDL minimizes every window when the pump handles the pause; since 3.4.22 that pump returns once, so a
    game that draws every iteration draws one frame there), and the surface is going or gone. The frame is skipped with
    `BTBH_GPU_OK` (`btbh_gpu_window_frame_skipped` 1), and the first frame that can show releases and claims the window,
    whatever happened in the background.
  - The renderer's release finds SDL's surface not yet destroyed and frees the swapchain, then the surface, and SDL's
    window data with its flags; the claim makes both again, with the window's present mode and HDR composition (SDR,
    `LOST`, when the new surface doesn't offer it). The bound, the once-a-process line and the pump rule are 0.24.1's.
  - SDL's own failed re-make ("Failed to recreate Vulkan surface!") can't happen through the renderer's acquires on this
    SDL. If it did (another caller, an SDL whose flag can't be read), SDL keeps the destroyed surface with its flag set:
    a release would destroy it again, and so would SDL's next acquire. The present fails, as in 0.24.0, and so does
    every present of the window after it, without asking SDL (since the delta review; before, the next present asked
    SDL, which destroyed the surface again): the setters keep their requests, SDL's lists aren't read, and the flag
    isn't read as a loss. The window can't present again, and its destroy (or the device's) still releases it from SDL,
    which destroys the surface again. Nothing safe can be done there short of writing SDL's private state; a host that
    stops drawing between the background and foreground events avoids it.
  - **Which path takes which loss:**
    - `vkAcquireNextImageKHR` meets it (no image, the flag set): the renderer, everywhere (new);
    - the swapchain's re-make meets it in its support query (a pending resize or `VK_ERROR_OUT_OF_DATE_KHR`; SDL's
      error): the renderer, everywhere, as in 0.24.1;
    - `vkQueuePresentKHR` meets it (success, the flag set): the renderer at the next frame's start, everywhere SDL is
      3.4.2 to 3.4.22 (new; SDL's own re-make before, which failed in the background on Android). With another SDL the
      flag isn't read and SDL's own re-make runs again: on the desktop that is the dead window above; on Android it is
      harmless (the minimized rule releases the window first, or SDL makes the surface after the resume);
    - the app goes to the background on Android: no SDL acquire at all until the window shows;
    - the renderer's own claim meets it again: the try almost always fails (0a7820f's race above) and the next frame
      tries again.
- **A claim sets SDL's frames in flight only when they change** (`BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT`, the device's
  setting): SDL makes every claimed window's swapchain again when they are set, and a window whose surface SDL had
  flagged lost got its new swapchain over the old one there. On this PC (the delta review's experiment D) another
  window's claim then failed with `VK_ERROR_NATIVE_WINDOW_IN_USE_KHR`, and the flagged window was dead for the process.
  Now the device's first claim sets them; a later claim with the same value leaves the other windows' swapchains alone
  (and skips their rebuild and a GPU wait).
- **A canvas pass into a target clamps the host's scissor to the target** (the same pixels): SDL 3.4.18's debug mode
  asserts on a scissor past the pass's targets and drops it, and Vulkan forbids a negative offset. Screen passes were
  clamped already.
- **`BTBH_GPU_GAMEPAD_TYPE_STEAM` (12)** in `BTBHGPUGamepadType` and Swift's `GPUGamepadType.steam`: SDL 3.4.18's
  `SDL_GAMEPAD_TYPE_STEAM`, value for value as the other types (the roster test asserts every SDL type has one).
- **The HDR state's line** says `metadata=0 (SDL 3.4 has no call)` (it said `SDL 3.4.2`); the header's notes on SDL's
  behaviour name 3.4 or 3.4.22 where they hold for both.
- **`btbh_gpu_surface_lost_smoke`** reads SDL 3.4.22's Vulkan window data (the same fields as 3.4.2's; another SDL fails
  its build, and the renderer's reader reading "unknown" on the pinned SDL fails it at run time) and sets SDL's re-make
  flags in it, the state SDL leaves: an acquire's loss (with the internal hook
  `btbh_gpu_window_set_acquire_no_image_test`'s no image), a present's, a present mode set meanwhile, a loss between a
  scene and its canvas, no image without the flags, a minimized window, the flags unread
  (`btbh_gpu_window_set_sdl_data_unreadable_test`), SDL's own failed re-make (every present after it fails, SDL not
  asked: its surface, swapchain and flags untouched), an HDR switch to HDR10 and back to SDR (where SDL offers HDR10),
  another window's claim; and, read as Android, the background (minimized and hidden, a present's loss before the
  pause): SDL not asked, its surface, swapchain and flags untouched, the window made again when it shows.
  `btbh_gpu_font_smoke` (debug mode) draws a target pass with scissors past the target: no SDL assertion, the same
  pixels as with the scissors inside.

#### Checks
On this PC (Windows 10, Vulkan, RTX 3070 Ti), build `%LOCALAPPDATA%\btbh-wt-sdl`:
- `check.ps1`: all checks passed, 65/65, 114 shaders, the public headers C11 and C++17 with `/W4 /WX`, at the bump and
  again after the review's fixes. The cold build first failed in the roster test's static assert (SDL's new gamepad
  type), which the new enum value fixes.
- The Swift suite: 306 tests, 2 skipped, 0 failures, at the bump and after the review's fixes.
- clang 19 `-Werror` (`-Wall -Wextra -Wpedantic`), natively and as `__APPLE__`, on the six C files touched: 12 of 12
  clean; after the review's fixes, the four C files they touch 8 of 8, and `btbh_gpu_canvas.c` and `btbh_gpu_window.c`
  with `SDL_PLATFORM_ANDROID` 4 of 4.
- Identity against 0.16.0's images in all ten runs (four modes, the same through `present_views`, plain and verify with
  the cost log and its pass frames): 421 images each, 0 px different, every run-verify line 0 mismatches, no
  `tier=lean`; the views smoke passes in the four modes. The same after the review's fixes.
- The shaders: all 4,816 generated files (the 345 production outputs and the tests' variant sets) byte for byte the
  0.25.0 candidate's, at the bump and after the review's fixes.
- `btbh_gpu_surface_lost_smoke` (with SDL 3.4.22's own swapchain read back after the recovery: the present mode and 3
  images as before) and `btbh_gpu_hdr_smoke` pass; against the 0.25.0 candidate's build their output is the same but for
  the new parts and the HDR line's "SDL 3.4"; `btbh_gpu_font_smoke` and `btbh_gpu_window_smoke` pass. Six mutants of the
  review's fixes (SDL's flag never read, the frame start or the present mode setter not taking it, the Android rule off,
  no image without the flag read as the loss, the target pass's scissor not clamped) each fail their smoke at the check
  meant for it (the last with 1 SDL assertion and 432 pixels different). After the delta review's fixes: `check.ps1`
  65/65, clang 6 of 6 (and 4 of 4 with `SDL_PLATFORM_ANDROID`), identity in the plain and verify modes (each also
  through `present_views`: 421 images, 0 px different, 0 run-verify mismatches), and four mutants (every claim setting
  the frames in flight, the acquire or `set_present_mode` asking SDL after its failed re-make, the HDR switch not taking
  SDL's re-make) each failing the surface-lost smoke at its check.
- The frame bench at the Deck preset and at 4K (v2's 4K High through FSR 3), 4 processes a build in ABBA order on a
  quiet machine, against the 0.25.0 candidate's build (SDL 3.4.2): the GPU's opaque pass is the same (Deck 0.863 to
  0.866 ms, 4K 2.365 to 2.362 ms; whole frames within 0.003 ms), and the CPU's submit takes about 1-2 µs more (Deck 22.6
  to 24.4 µs, 4K 24.2 to 25.2 µs: SDL 3.4.4's refcounting of allocations in transfers) while the Deck's geometry encode
  takes about 7 µs less (233.6 to 226.9 µs: the whole-texture barriers). The bench's windows are hidden, so no swapchain
  image is acquired or presented. Measured before the review's fixes, which add a property read and a few field reads to
  a claimed window's frame start (not measured).

#### Known
- **Not run on Android or on Metal.** The Android rule and SDL's flags run through test hooks and the smoke's writes to
  SDL's window data (this PC loses no surface); the release and claim they lead to are real. `check.sh` and the Metal
  build weren't run here: Be The Bullet Hell v2 ran them, and its phones, for the release (above).
- **SDL's private layout:** the flag is read from SDL's own window data. The renderer reads it only for the SDL versions
  whose layout it knows (3.4.2 to 3.4.22) and checks the fields it can on every read; another SDL falls back to reading
  no image for a window that can show as the loss, and a present's loss is then SDL's own re-make again (on the desktop
  the dead window). The smoke fails on another SDL, so a bump has to check the layout again.
- **A change of `BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT` between two claims** still sets SDL's frames in flight, and with it
  makes every claimed window's swapchain again: one whose surface SDL has flagged lost at that moment would die as
  before. Changing it while windows are claimed is unlikely; the renderer doesn't look at the device's other windows.
- **A present in the window between Android's onStop and the pump**: its loss is flagged by SDL and taken at the next
  frame's start, which with the pump sees the window minimized, so SDL is never asked; without the pump the renderer's
  claim meets the missing window, almost always fails (0a7820f) and is tried again each frame up to the bound.
- **3.4.22 is new:** tagged 2026-11-30, its release page published 2026-12-01.

[3939fb0]: https://github.com/libsdl-org/SDL/commit/3939fb03bf40036dbc8f36e8ee13cbd11277ec67
[0a7820f]: https://github.com/libsdl-org/SDL/commit/0a7820fca3b9bc709985c1381dad67a1bfeddc0a
[7eaceaa]: https://github.com/libsdl-org/SDL/commit/7eaceaa1d76da656bb384897c424d7d503495f43
[a92c2f3]: https://github.com/libsdl-org/SDL/commit/a92c2f3c3c3feb416ebc7c5008b3b46ee7df8d90
[ee49e69]: https://github.com/libsdl-org/SDL/commit/ee49e69ed7ca0b53960fe6846fd3314c60b0eb77
[1704eb5]: https://github.com/libsdl-org/SDL/commit/1704eb5e2e7a3c2998c3246cf96c2a01e385e255
[e101570]: https://github.com/libsdl-org/SDL/commit/e1015700c62d72d891e4924b500f8e23785df87c
[96c4104]: https://github.com/libsdl-org/SDL/commit/96c4104523a6a38f763dbdb3015d87aa5acca706
[543b8b9]: https://github.com/libsdl-org/SDL/commit/543b8b9b12ebadf6efb1d71ac784a16b52341a7b
[d348116]: https://github.com/libsdl-org/SDL/commit/d34811615703a85dd82726ae91570efd4bdee2f9
[9326474]: https://github.com/libsdl-org/SDL/commit/9326474231ec926a5a4e4315baf9ecef72c3935c
[6d84236]: https://github.com/libsdl-org/SDL/commit/6d8423631779d4dcf7f63635fed6551956f41429
[e2ba643]: https://github.com/libsdl-org/SDL/commit/e2ba64318b91fb29766fcd211293782bced4a1e3
[8bf6e23]: https://github.com/libsdl-org/SDL/commit/8bf6e231641fdc4d8438e51db3ac5b4863f05af2
[c226a67]: https://github.com/libsdl-org/SDL/commit/c226a67760938c756ab102b43715ed46f1bc299f
[4efb4a0]: https://github.com/libsdl-org/SDL/commit/4efb4a0d95e8187a77f2574d197e6843e483c5bf
[b8f305a]: https://github.com/libsdl-org/SDL/commit/b8f305a1fded5e073d2ae32cc4e71c94193c29de
[1e0bcb5]: https://github.com/libsdl-org/SDL/commit/1e0bcb5b19bc15af177d34270e1faa5c5bc5a9c5
[3eb8ec9]: https://github.com/libsdl-org/SDL/commit/3eb8ec92b9f8df51f2dad014081bc0847cd1afb2
[7a827b1]: https://github.com/libsdl-org/SDL/commit/7a827b145afe1fce20d466d00ebff41619f72687
[81c39b0]: https://github.com/libsdl-org/SDL/commit/81c39b0cc5577fa57690efaef51b28d92a44c097
[2224531]: https://github.com/libsdl-org/SDL/commit/22245316bf41514b939270ec341e3f6ffc35fa18
[42c7543]: https://github.com/libsdl-org/SDL/commit/42c75433d330000fd10080ff1c5d7c65483a7807
[a14da0d]: https://github.com/libsdl-org/SDL/commit/a14da0d366877999bc80a0b725af45a0b8342090
[6c10cdb]: https://github.com/libsdl-org/SDL/commit/6c10cdb6ebcdbede48a0019c1b538be662c49ef3
[7e593a2]: https://github.com/libsdl-org/SDL/commit/7e593a2b4f2d858f1315920e3655ac1903403e86
[b79a5e2]: https://github.com/libsdl-org/SDL/commit/b79a5e27ffa9ada1f1f8d1d0cef1587e44fdef42
[39664f3]: https://github.com/libsdl-org/SDL/commit/39664f3b775f9c2b531cb2c554b313b4f505bb8e
[51ef86a]: https://github.com/libsdl-org/SDL/commit/51ef86a11fcce73eb588b1e098a17a9b43a97152
[bcbdcaf]: https://github.com/libsdl-org/SDL/commit/bcbdcaf6e4c2c8665b4642c04be73e8274a5b307
[75b812f]: https://github.com/libsdl-org/SDL/commit/75b812f289470be85eef505e5791563437ec2164
[cc150bc]: https://github.com/libsdl-org/SDL/commit/cc150bc5666124b8b906c5283588a25ad0b611e2
[cb99c46]: https://github.com/libsdl-org/SDL/commit/cb99c462c18d9940080b906b774da803c303a68d
[53d026e]: https://github.com/libsdl-org/SDL/commit/53d026e1eb7e83e9036f8b8f368044c5f0135188
[628c35c]: https://github.com/libsdl-org/SDL/commit/628c35c9ab6666d116897e2f5c0948d4db7f5762
[a97d8b3]: https://github.com/libsdl-org/SDL/commit/a97d8b3848be7acb1e10442531a8f1db0aec0622
[c7e04ec]: https://github.com/libsdl-org/SDL/commit/c7e04ec5e0e046b0e08ed3b96909fa09822af065
[7e101bd]: https://github.com/libsdl-org/SDL/commit/7e101bdce94c8a69b0214add49dc80d89695c9b2
[3013f97]: https://github.com/libsdl-org/SDL/commit/3013f975ac3b31fa9acf710f10322af7e46cd51e
[52b6bce]: https://github.com/libsdl-org/SDL/commit/52b6bceedf36f88f24e3864aa5b5309b36ecc788
[04937d7]: https://github.com/libsdl-org/SDL/commit/04937d7b29702c80885cf91cff292b20ea54a017
[d3926e7]: https://github.com/libsdl-org/SDL/commit/d3926e74bd58eaf5f157ff809f0cb781f2a574b0
[fc6a7f4]: https://github.com/libsdl-org/SDL/commit/fc6a7f42622db6a53dcb66704a06a6192b224f44
[e5a1919]: https://github.com/libsdl-org/SDL/commit/e5a191986bc2be80709c7ede5523e485773d9b5c
[0bf801b]: https://github.com/libsdl-org/SDL/commit/0bf801b5bebe5382808d1436892ed2ab1ae9be27
[ef9963d]: https://github.com/libsdl-org/SDL/commit/ef9963df0d28a8a22e9af97bb75bb148fa0d859e
[62c1160]: https://github.com/libsdl-org/SDL/commit/62c1160f2bca13dcbd11a18bbadfe849b1b92834
[700368e]: https://github.com/libsdl-org/SDL/commit/700368ecf27dd0517799f7f6c9c938832631ab96
[78397bd]: https://github.com/libsdl-org/SDL/commit/78397bd35fc8217d0ebeed815260acb87dd488be

## [0.25.0] — 2026-12-01

0.25.0: the lean tier's look, for phones (RFC 0022 phase 2). The three lean scene shader files now draw the full
shaders' L2 ambient, an L1 reflection, the wetness and the surface patterns (paving, glass, grass, the facade's grain
and stains) from a texture array the renderer bakes at load with the full shader's own pattern functions, once a device
(`production_detail_bake.frag`), with the paving's tile varied block by block so its grid doesn't show. A new lighting
float, `spot_occluder_ambient_share`, in what was `ibl_reserved[0]`, lets an occluder's `SUN_ONLY` shadow take part of
the ambient too (0 draws as 0.24.0, in the full shaders as in the lean files). Frozen frames keep `tier=lean`, and the
lazy creation log prints `prewarm_covers=`. On Be The Bullet Hell v2's Adreno 650 at phone Low the frame takes 30-33 ms
(main 22.0-24.5 ms) with the look, and `_lean_spot` compiles in 132 ms. A frame without the lean bit and with the share
0 draws as 0.24.1's. Shaders: rebuild them; one new file (114). Rust bindings: regenerate for the new field and macro.

The renderer's checks on the merged release (on 0.24.1): on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 65/65, the Swift
suite 306 tests (2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode, 0 px
different, 0 run-verify mismatches, the same through `present_views` with one view and with the cost log and its pass
frames on; the views smoke passes in the four modes. Of the 339 shader outputs 0.24.0 had, 28 change: the three lean
files, the eight full shaders with the shadow block (the share, 8 instructions) and FSR 3's three MSL files, which
differ between any two builds. On the Mac (Metal, M4 Pro) `check.sh` 65/65. An independent review and a delta review
found nothing high; the medium, the phone's compile budget, became a release gate, which v2's phone passed.

Be The Bullet Hell v2's phone Low draws the lean look. On its Xiaomi 12X (Adreno 650), stage 2 Low by day at 40-42 °C:
- `_lean_spot`: frame 30-33 ms and main 22.0-24.5 ms, 1.4-4 ms cheaper than Round 7's r7 in interleaved pairs; registers
  14 full / 25 half, 1,828 instructions, 20 texture samples.
- Cold compile after a cool-down: `_lean_spot` 132 / 125 ms and `_lean_unshadowed` 114 / 110 ms (the gate,
  about 150 ms, passed), `_lean` 174 / 160 ms. The full shaders stay at 36 registers (cover 38).
- The detail bake costs 243-340 ms per process start on the phone (30 ms on an M4 Pro, 72 ms on an RTX 3070 Ti).
- `tier=lean` on every line, frozen frames included; no degrade line; nothing made after frame 1.
- Readability, side by side: dusk loses its orange cast, the storm is wet again, and the paving's slabs are back without
  seams at the block edges; the mirrors and offsets break the long lines.
- The kaiju's ambient share, which v2 sets to 0.15 by day, 0.35 at dusk and dawn, 0.55 in storms and 0.85 at night and
  fades with the leap's height, brings the kaiju's shadow back at night and in storms with no detached silhouette in a
  leap.
- Metal: `check.sh` 65/65.

Its notes for later: `_lean_unshadowed` is now about 4 ms slower than `_lean_spot` (16 registers against 14; they were
equal in 0.24.0), which matters only with the kaiju's shadow off; the bake's 0.25-0.34 s at every launch could come off
the start with a disk cache or a bake at the title's first quiet frame; and heat nearly doubles the Adreno's compile
times (`_lean_spot` 132 to 233 ms hot), so the 0.15 s gate is a cool-phone number.

### The lean look (RFC 0022 phase 2)

On `feature/0.25.0-lean-look` (from master `e5a23bcf`: v0.24.0 and CONSUMERS), for Be The Bullet Hell v2 on Android.
v2 measured two diagnostic rounds on its Xiaomi 12X (Round 6, `diag/lean-round6`; Round 7, `diag/lean-round7`) and
picked Round 6's step 5 with Round 7's baked surface detail, trilinear, for phone Low (RFC 0022, decision 20). The
three lean files now draw the full shaders' L2 ambient, an L1 reflection, the wetness and the surface patterns' albedo
from an array the renderer bakes at load, the paving's tile varied block by block (v2's ask 1). A new lighting float,
`spot_occluder_ambient_share`, lets the kaiju's `SUN_ONLY` shadow take part of the ambient too (v2's ask 2). A frame
without the lean bit and with the share 0 draws as 0.24.0's.

Hosts:
- **Shaders:** rebuild them. One new file, `production_detail_bake.frag` (114 shaders); the three lean files change
  (8, 8 and 7 samplers: the baked array after the dig mask). Ship the new file beside the lean files: check that
  the host's shader list, `game.tar` and the iOS metallib take it. A lean frame needs it (and the call's post vertex
  shader) until the device has baked. Ship the three lean files rebuilt with it: a SPIR-V lean file from before
  0.25.0 is refused, naming it.
- **The bake:** 4,194,300 bytes of video memory once a device, drawn on the GPU by the first lean frame or prewarm of
  any of its scene runtimes (a window's, its render into a target's, a target view's) and shared by every runtime that
  draws lean; the last one released, or the device's shutdown, releases it. Prewarm the lean tier at load (v2 does) so
  the bake happens there, once: 254-289 ms on v2's Adreno 650 in Round 7, 1-14 ms on the desktop (66-114 ms with the
  driver's pipeline cache cold). It says one line on stdout, once a process. It draws with the call's post vertex
  shader.
- **The ambient share** (`BTBHGPUSceneLighting.spot_occluder_ambient_share`, the old `ibl_reserved[0]`: the struct
  keeps its 3,340 bytes and every field its place): set it with `SUN_ONLY`, about 0.5-0.6 at night and in storms and
  0.1-0.2 by day (v2), and fade it with the occluder's height above the ground (in a leap a full share throws a hard
  silhouette detached from the body). 0 draws as before. A host that left garbage in `ibl_reserved` must zero it: a
  value that isn't finite or lies outside 0 to 1 now fails the call that takes the lighting (a present, a present of
  views, a render into a target or a prewarm).
- **Rust bindings:** regenerate for `spot_occluder_ambient_share` (in place of `ibl_reserved`) and
  `BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE`. A struct literal that named `ibl_reserved` names the share.
- **The lazy creation log's line** (`BTBH_GPU_LOG_LAZY_CREATION=1`) prints `prewarm_covers=` where it printed
  `prewarm=`; a tool that reads the line reads the new key.

#### Added
- **The lean look** (`production_model_lean.frag`, `_lean_spot` and `_lean_unshadowed`, all three alike):
  - with image-based lighting on, the full shaders' ambient from all nine `irradiance_sh` coefficients (diffuse), and
    a reflection from the first four at the reflected view, clamped at 0 as the ambient is, times the specular
    occlusion (no procedural sky: the full shaders blend the sky in by the roughness). `ambient_color` with it off, as
    before;
  - the surface wetness (`surface_wetness`): the ground and paving darker and glossy in puddles, the facades' steep
    faces darker and semi-gloss, as the full shaders;
  - the surface patterns' albedo (ground, grass, facade, paving, glass, the facade's weather): grain, stains, slabs,
    joints, panes and frames, from the baked array (below), sampled trilinear, so they fade with distance as the full
    shaders' do; glass keeps its half diffuse and its frames;
  - the paving's tile varied block by block (v2's ask 1): a block is the tile's 32 whole slabs, 8 rows of 4, its odd
    rows a cell to the left, so its borders run along the joints. A hash of the block (three integer multiplies; block
    (0, 0) draws the tile as baked) picks one of the running bond's own symmetries: a mirror along the rows, one across
    them, and an offset of whole rows and cells whose parities keep the half-slab step. Each maps every slab onto a
    whole slab and every joint onto a joint, so no slab is cut at a border. A quarter turn isn't one (it would stand
    the slabs across the rows) and isn't used. The level is taken from the continuous position's derivatives (the
    ones the shader already takes) through `SampleLevel`, so a quad across a border takes no coarse level; no extra
    layer, fetch or derivative.
- **`production_detail_bake.frag`** (new): bakes the procedural surface detail into the lean files' array, from the
  full shaders' own pattern functions (`btbh_paving_slab` and `btbh_glass_pane`, moved verbatim to
  `production_surface_detail.hlsli`) and their noise with its lattice wrapped to tile: three layers of 512 x 512
  RGBA8 (the grain and the glass's panes; the paving's tint as its coefficients in x, so filtering it is exact; the
  stains and the grass's drift), each of the ten levels drawn at its own footprint (the joints, frames and octaves
  widen and fade as the full shaders' do there), 4 x 4 points a texel above level 0.
- **The bake:** once a device. The first lean pipeline any of the device's scene runtimes makes (a lean frame's or a
  lean prewarm's: a window's, its render into a target's, a target view's) bakes the array: 30 draws (each level of each
  layer, with the call's post vertex shader's triangle) in a command buffer of its own that it waits for. Every runtime
  that draws lean on the device takes it (counted), binds it to every lean batch after the dig mask (sampler slot 7, or
  6 in `_lean_unshadowed`) and gives it back with the scene; the last one, or the device's shutdown, releases it.
  4,194,300 bytes a device. The first bake in a process says on stdout: `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: baked
  the lean surface detail: 3 layers of 512 x 512 RGBA8, 10 mips each, 4194300 bytes (4.19 MB), in <t> ms (shaders,
  pipeline, array and sampler <a> ms; the GPU's 30 draws, waited for, <b> ms); sampled trilinear (said once a process)`.
  A host that never sets the lean bit bakes nothing, makes no bake pipeline and opens no bake shader.
- **`BTBHGPUSceneLighting.spot_occluder_ambient_share`** (v2's ask 2; byte 364, the old `ibl_reserved[0]`): 0 to 1. With
  `BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY` the occluder's share (`spot_occluder_shadow_strength` where the spot's map
  shadows fully) also takes that much of the ambient diffuse and reflection: they keep 1 - share x it, and the fill
  stays out. 0 is `SUN_ONLY` as before (the sun alone). Without `SUN_ONLY` the occluder takes the sun, the fill and the
  ambient whole, as before, and the share is ignored. The full scene shaders with the spot's shadow
  (`production_model*.frag` with the shadow block) and `_lean_spot` read it; `_lean` and `_lean_unshadowed` draw no
  occluder shadow, so it changes nothing there. Per view (`BTBHGPUSceneView.lighting`), in the fragment block's
  `secondary_directional_shadow_controls.w`, beside the occluder's flags. The ambient's targets for HBAO and the
  reflections take the dimmed ambient, so their resolve dims what the colour dims. Not finite, below 0 or above 1 fails
  the call that takes it (a present, a present of views, a render into a target, a prewarm) with
  `BTBH_GPU_INVALID_ARGUMENT`; a renderer before 0.25.0 ignores it (it was reserved, never read). The host fades it with
  the occluder's height above the ground: in a leap a full share throws a hard silhouette along the light, detached from
  the body (v2: the share times 1 - the kaiju's height over its leap's peak).
- `BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_AMBIENT_SHARE` (since 0.25.0).
- **Tests:** `btbh_gpu_scene_lean_look_smoke` (new; in `check.ps1` and `check.sh`; `BTBH_LEAN_LOOK_SMOKE_DUMP`
  writes its pictures):
  - the bake, once a device: none on a window that never sets the bit (its lazy creation log, the runtimes' hook,
    stdout, the device); the first lean frame bakes and says so once; the frames after it bake nothing, and another
    window's runtime takes the device's array (none of the bake's objects) and draws the same picture; the last
    runtime to go releases it; a lean prewarm on a device without it bakes in its step, its frames after don't; in a
    folder without the bake shader a lean frame draws while the device holds the array, and once it holds none a
    lean frame and a lean prewarm fail naming the file, a full frame drawing there; a stale lean file (one that
    doesn't sample the baked detail) beside the bake shader fails naming it; with `production_post.vert` away from
    the folder and the call's post vertex shader elsewhere, the bake draws with the call's;
  - the runtimes: a scene with the paving, glass, ground and facade patterns presented in a window, rendered into a
    target and through a target view: the same bytes, one bake for the three (the lazy creation log, the device), each
    runtime giving the array back as it goes;
  - in each lean file, against the full shaders: the L2 ambient at six normals (where the L1 reflection clamps to 0),
    the L1 reflection on a rough cube from two corners at occlusion 1 and 0.5, a smooth metal cube lit by its
    reflection alone, the ground dry and wet, the paving's wetness darker and glossier, the rain not drawn, and the
    bake up close (Round 7's close-ups);
  - in `_lean_spot`: the means over large surfaces at 16 places, the shimmer under a sub-pixel jitter, the paving's
    blocks (seams: its joints alone at 64, 16 and 4 pixels a cell against the full shader, a pixel off the cells so
    that the borders cross 2 x 2 quads, on the borders as elsewhere; whole slabs: each slab's two halves as alike as
    the full shader's; the tile's period: the autocorrelation at its 4-unit lag no higher above the lattice's own
    lags than the full shader's), and the ambient share (0.5 and 1 keep 0.6 and 0.2 of the ambient in the shadow,
    nothing outside it; with the sun, only the ambient taken; without `SUN_ONLY` nothing; share 1 with and without
    `SUN_ONLY` alike without the fill, apart by the fill's 0.8 with it), and the share changes nothing in `_lean` and
    `_lean_unshadowed`.

  `btbh_gpu_scene_lean_smoke`: its L1 check retired (the look smoke's L2 takes its place); the degrades now the
  patterns' bump, the rain on wet ground, the lit windows and the lamp lens's glow (the patterns and the wetness are
  drawn); and in its `_cost_log` run a frozen frame (below). `btbh_gpu_phase2_shader_test`: the lean files' 8, 8 and 7
  samplers, and the bake shader's reflection (no sampler, one uniform block, one target).
  `btbh_gpu_scene_order_test`: the share's place (364, the old `ibl_reserved[0]`) and the struct's 3,340 bytes.
  `btbh_gpu_scene_blend_test`: the share's validation (0 to 1 accepted with any flags; below 0, above 1 and not
  finite refused).

#### Changed
- **The three lean files** draw the look above where 0.24.0's drew an L1 ambient alone, dry and without the patterns.
  They bind one more sampler (8, 8 and 7): a renderer before 0.25.0 can't draw them. 0.25.0 refuses a SPIR-V lean
  file from before it (one that doesn't sample the baked surface detail, say a stale copy beside the new bake
  shader) with `BTBH_GPU_INVALID_ARGUMENT`, naming it; a metallib is taken by its name alone, so on Metal a stale
  lean file would draw the old look.
- **The full scene shaders with the spot's shadow** (`production_model.frag`, `_2d_shadows`, `_rc`, `_rc_2d_shadows`
  and the four `production_model_cover*` siblings with it) read the ambient share: their SPIR-V and MSL change (their
  reflection doesn't), and with the share 0 they draw as before, to the byte (the identity runs below). The four
  unshadowed ones have no occluder and don't change.
- **The cost log:** a frozen frame's line (the scene presented, then captured with
  `btbh_gpu_window_capture_pending_scene_texture`, then the canvas: v2's `present_frozen` with a fresh scene) says
  `tier=lean` when the scene drew lean. The capture submits the scene outside the canvas, which dropped the tag; the
  scene stays the window's pending frame, whose line the canvas prints, so it keeps it now. A frame copied out with
  `btbh_gpu_window_copy_pending_scene_texture` (which takes the scene from the canvas) and a canvas-only frame still
  say nothing.
- **The lazy creation log's line** (`BTBH_GPU_LOG_LAZY_CREATION=1`): `prewarm_covers=` in place of `prewarm=`, the
  entry's field (a prewarm would have made it), which read as "made by a prewarm"; the frame bench's `STAGE lazy`
  line likewise. The header names the line's fields.
- **`production_surface_detail.hlsli`** (new include): `btbh_paving_slab`, the lamp lens's gain, the light factor, the
  glass's constants and `btbh_glass_pane`, moved verbatim out of `production_model.frag.hlsl` for the bake to share.
  Every shader that includes them compiles to the same bytes.

#### Unchanged
- **Without the lean bit, and with the share 0, every frame is 0.24.0's** (identity: below). The struct keeps its
  3,340 bytes and every field its place; the fragment block keeps its layout (the share takes a component that was 0).
- **No other shader changes a byte** (below).
- **A host that never sets the lean bit** allocates no lean set and no bake, and opens no lean or bake shader.

#### Known
- **The phone hasn't run these files, and its cold compile is the release gate.** Only Round 7's r7 (`_lean_spot`
  at 1,798 SPIR-V function instructions) was compiled on the phone: 147 / 136 ms (median / least) against v2's bar of
  about 0.15 s. Both files phone Low draws are now at that size or over it: `_lean_spot` 1,863 (+3.6 % on r7, +47 %
  on 0.24.0's 1,265: the blocks and the share) and `_lean_unshadowed` 1,751 (+51 % on 0.24.0's 1,158; the V1 cards'
  pictures, and wherever the kaiju's map is off); `_lean` 2,407 (+33 %). So the phone guard's cold compile of
  `_lean_spot` and `_lean_unshadowed`, at most about 0.15 s each, gates the release. Measured: below (each feature's
  instructions, file by file), so that a miss says what to cut. The guard also measures the frame, main and
  registers of all three files, and the full shaders' 36 (cover 38) registers with the share 0, since their bytes
  changed.
- **Not in the lean look:** the bump (wet bevels don't glint), the rain's ripples, the street lamps, the glass's lit
  windows at night and the lamp lens's glow; 4x anisotropic filtering (Round 7: little gain, darker far paving).
- **The grain's and the glass's tiles still repeat** every 8 cells and 8 panes (v2 saw no weave in Round 7's captures);
  only the paving varies by block.
- **The paving's blocks:** a block's slabs keep the tile's shades and relief in another order, so the relief's grain
  changes at a border (on a joint, where the joint's dirt hides most of it), and the paving's shimmer under a
  sub-pixel jitter rises from 0.75 to 0.82 levels a texel (the full shader's 0.92). The 128 transforms are mirrors
  and whole-slab offsets: a quarter turn isn't one of the running bond's symmetries.
- **A glass building's corner:** a quad across two faces takes a coarse level, a pixel-wide line of the tile's mean
  (Round 7).
- **The ambient share and the cascades:** cascades that aren't additive light the surface with their own field, which
  the occluder takes whole, as before (`SUN_ONLY` doesn't apply there either).
- **`_lean` and `_lean_unshadowed` draw no occluder shadow** (RFC 0022: `_lean`'s kaiju casts into the sun's map;
  `_lean_unshadowed` has no shadow), so the share has nothing to dim there: it is compiled out of `_lean` and isn't in
  `_lean_unshadowed`, and the look smoke shows share 1 drawing share 0's bytes in both.
- **The share is checked** in `production_model_2d_shadows.frag` (without HBAO, and with HBAO where it darkens the
  shadow: the kaiju's box drawn) and `_lean_spot`; the cover, radiance cascades and omni variants read it through the
  same lines but aren't drawn with it here.
- **Not run here:** Metal (macOS, iOS) and the phone.

#### Measured
On `feature/0.25.0-lean-look` (Windows, Vulkan, RTX 3070 Ti):
- **Checks:** `check.ps1` 64/64 (the look smoke new; 114 shaders, SPIR-V and MSL; the headers C11 and C++17), the
  Swift suite 306 tests (2 skipped, 0 failures); clang 19.1.5 `-Wall -Wextra -Wpedantic -Werror`, natively and as
  `__APPLE__`, on the eight touched C files (the scene and the device, the look smoke, the lean smoke, the blend,
  order and phase 2 shader tests, the stage bench): clean.
- **Identity against 0.24.0** (the reference images 0.16.0's build drew, which 0.24.0 matched): the image smokes in the
  four modes (plain, shared meshes, no runs, runs verified), the same four through `present_views`, and plain and
  verify with the cost log and its pass frames: 421 images each, 0 px different, 0 run-verify mismatches. No cost
  line says `tier=lean`, and no process baked (no bake line). The views smoke passes in the four modes.
- **Shader bytes against 0.24.0** (`%LOCALAPPDATA%\btbh-wt-round6`'s production outputs, which are 0.24.0's): 339
  common files, 311 the same. The 28 that differ: FSR 3's three MSL files (they differ from build to build); the eight
  full scene shaders with the shadow block (`production_model.frag`, `_2d_shadows`, `_rc`, `_rc_2d_shadows`,
  `production_model_cover.frag`, `_cover_2d_shadows`, `_cover_rc`, `_cover_rc_2d_shadows`), SPIR-V and MSL, for the
  share (their reflection is the same); the three lean files (SPIR-V, MSL and reflection). New:
  `production_detail_bake.frag` (three files). The four unshadowed full shaders and every other shader: the same.
- **Against Round 7:** compiled without the paving's blocks and the share, `_lean_spot` is r7's code: the same 1,798
  function instructions, and with the ids taken out the same text, declarations included (the array's two names
  mapped).
- **Sizes** (SPIR-V words / function instructions; comparison and plain samples):

  | File | v0.24.0 | Round 7 (r7) | 0.25.0 | 0.25.0 without the blocks and the share | Comparison / plain samples (0.24.0 → 0.25.0) |
  | --- | --- | --- | --- | --- | --- |
  | `_lean_spot` | 7,740 / 1,265 | 10,572 / 1,798 | **10,915 / 1,863** | 10,570 / 1,798 (r7's code) | 4 / 6 → 4 / 13 |
  | `_lean` | 10,441 / 1,814 | | **13,597 / 2,407** | 13,291 / 2,350 | 18 / 6 → 18 / 13 |
  | `_lean_unshadowed` | 7,101 / 1,158 | | **10,265 / 1,751** | 9,955 / 1,694 | 0 / 6 → 0 / 13 |
  | `production_detail_bake.frag` (new, at load only) | | 6,285 / 1,178 | 6,285 / 1,178 | | 0 / 0 (2 loops) |
  | full `_2d_shadows` (for scale) | 72,480 / 13,955 | | 72,519 / 13,963 | | 142 / 21 (unchanged) |

  The paving's blocks add 57 function instructions to each lean file (no sample, loop or branch: a hash of three
  multiplies, the mirrors and offsets, and the level), the share 8 to `_lean_spot` and to each full shader with the
  shadow block (none to `_lean`, where the occluder's share is 0 and it is compiled out since the review, and none to
  `_lean_unshadowed`). A pixel runs only its pattern's samples: 2 for the paving (one `SampleLevel`), 1 for glass, 2
  for ground and grass, 4 for the facade.

  Where each lean file's function instructions come from, against 0.24.0's (each feature added in turn, in Round 6's
  order; and each taken out of 0.25.0 alone, the saving if it were cut: the two differ where features share work):

  | Feature | `_lean_spot` | `_lean_unshadowed` | `_lean` | Taken out of 0.25.0 alone |
  | --- | ---: | ---: | ---: | --- |
  | 0.24.0's look (the L1 ambient at the normal, dry, no patterns) | 1,265 | 1,158 | 1,814 | |
  | + the L2 ambient (diffuse) | +38 | +38 | +38 | -51 each |
  | + the L1 reflection with the specular occlusion | +40 | +43 | +43 | -41, -43, -43 |
  | + the wetness's darkening and gloss | +189 | +189 | +189 | -187 each |
  | + the baked detail's sampling (the patterns' albedo, 7 plain samples) | +266 | +266 | +266 | -323 each, with the blocks |
  | + the paving's blocks | +57 | +57 | +57 | -57 each |
  | + the ambient share | +8 | 0 | 0 (compiled out) | -8, 0, 0 |
  | **0.25.0** | **1,863** (+47 %) | **1,751** (+51 %) | **2,407** (+33 %) | |

  The rounds measured the first five rows on the phone for `_lean_spot` (Round 6's steps 1-3 and 5, Round 7's r7 at
  1,798). If the phone's cold compile misses the gate, the baked detail and the wetness are the large parts; the
  blocks cost 57, the share 8.

- **The look** (`btbh_gpu_scene_lean_look_smoke`, renders into a target read back; levels of 255):
  - the bake: a window without the bit made none of its objects (65 lazy entries) and stdout had no line; the first lean
    frame made its 4 and the one line (4,194,300 bytes); two lean frames after it and another window's first (which
    takes the device's array since the review) said nothing; a lean prewarm baked in its step and its frames after made
    none; in a folder without `production_detail_bake.frag` a lean frame failed naming it, a full frame drew, and a
    window that had baked drew lean. Its time, in every process that drew lean here: 1.2-14 ms in 15 with the driver's
    pipeline cache warm (the GPU's 30 draws 0.7-4.6 ms; once 22 ms, the draws waiting behind other work), 66-114 ms in
    five cold (the pipeline's compile 44-76 ms), and once 1,012 ms with the machine loaded by builds;
  - in each of the three files against the full shaders: the L2 ambient at six normals 0 levels (10,000 texels lit
    by L2 alone at each, which 0.24.0's L1 drew black); the L1 reflection on a rough cube from two corners at
    occlusion 1 and 0.5, 0 levels; a smooth metal cube lit by its reflection alone (5,714 and 5,916 texels); the
    ground dry and wet, 0 levels (the full shader's wet ground 15,417 texels from its dry); the rain the wet frame's
    bytes; the paving wet darker in 15,417 of 15,417 lit texels, its sun highlight 160 levels above the median
    against 116 dry (the full shader's 160 and 121);
  - the bake up close (Round 7's close-ups, near the origin): ground, grass and facade at most 1 level (means
    0.15-0.29), paving 3 and 5 (0.10, 0.60), glass 6 and 11 (0.23, 0.98); 200 units off 5-23, the full shader's own
    precision there, as in Round 7;
  - in `_lean_spot`, the means over large surfaces at 16 places: 0.00-1.68 levels from the full shader's (Round 7:
    0.07-1.68); the shimmer under a sub-pixel jitter, a texel's mean change: the glass wall 3.08 against the full
    shader's 5.65 (-45 %), the paving 0.82 against 0.92 (-10 %; without the blocks 0.75, -18 %: the blocks' borders
    add a little, the relief's grain changing there);
  - the paving's blocks (512 x 512, straight down, x 0: the joints alone, a pixel off the cells): at 64, 16 and 4 pixels
    a cell, at most 1, 3 and 2 levels from the full shader, the blocks' borders (2,926, 11,488 and 42,496 texels) at
    mean 0.000, 0.000 and 0.139 against 0.008, 0.237 and 0.433 elsewhere: no joint moved, no coarse level. Whole slabs
    (x 0.2, 16 pixels a cell, 496 slabs): the largest step between a slab's two halves 8.7 levels (summed over the
    channels) against the full shader's 10.7, 8.7 on the 48 a straight border would cut. The tile's period (8 pixels a
    cell, the autocorrelation at 8 cells above the lattice's 2, 4 and 6): +0.013 along the rows and -0.009 across at x
    0.2, +0.003 and -0.003 at v2's 0.05, the full shader's -0.005 / +0.003 and -0.002 / +0.001. Without the blocks
    (Round 7's sampling): +0.188 and +0.148 at x 0.2, the autocorrelation at 8 cells 0.991 and 0.993 against 0.830 with
    them: the grid v2 saw;
  - the ambient share (the kaiju's shadow on a grey slab, the occluder's share 0.8), the full shader and `_lean_spot`
    alike: inside the shadow (194 texels) share 0.5 keeps 0.600 of the ambient and share 1 0.200 (1 - 0.8 x the
    share), the 16,045 texels outside it the share-0 frame's bytes; with the sun, share 1 takes 0.4208 and 0.4330 of
    the light, the ambient's 0.8 (0.4206, 0.4329); without `SUN_ONLY` share 1 is share 0's bytes; share 1 with
    `SUN_ONLY` against without: 0 levels with no fill, and with the fill brighter by its 0.8 inside the shadow
    (0.0415 and 0.0416 against 0.0415), the same outside. `_lean` and `_lean_unshadowed`: share 1 is share 0's bytes;
  - each new paving and share check fails on a mutant of `_lean_spot` (its SPIR-V swapped in): without the blocks
    the period (above); the blocks' borders straight (the odd rows not a cell to the left) the whole slabs (133.5
    against 10.7); the cell offset's parity broken the seams (27 levels); the level from the transformed position's
    own derivatives (`SampleBias`) the seams (the borders' texels 26.5 levels off on average, 0.009 elsewhere);
    without the share the share's shadow (none). The lean smoke's frozen frame fails without its fix (the lean
    frozen frame's line without `tier=lean`).
- **The cost** (the frame bench, `main_ms` of the cost log's split frames, 2026-11-30 under the perf lock; the Deck
  preset, 960 x 600 to 1280 x 800, with v2's Low sun map (1024) and `TENT_PCF`, `+lean`, so `_lean`; two windows of
  one process, one drawing with 0.24.0's three lean files and one with these, 50 rounds of 16 frames, both orders
  twice; medians of the rounds' differences):

  | ms, `main_ms` | 0.24.0's lean files | 0.25.0's | 0.25.0 against 0.24.0 | Two 0.25.0 windows |
  | --- | --- | --- | --- | --- |
  | The bench's scene (no baked pattern: the pieces' street darkening) | 0.720-0.733 | 0.725-0.735 | +0.002 to +0.003 (3 runs) | 0.000 |
  | With v2's glass and wet paving (`+glass+wet`) | 0.743-0.744 | 0.760-0.761 | +0.018 to +0.021 (4 runs) | -0.003 |

  So about 2.5 % on this GPU where the patterns are drawn, and nothing where they aren't. The first run of the plain
  scene is left out: another process's GPU work took its first 200 frames to 10-290 ms (its rounds' difference,
  -0.002, agrees). The phone's number is Round 7's: +1.2 ms main over step 5. (Measured before the review's fixes,
  which don't change `_lean`'s pictures or its frame's work but for 2 instructions, and bake once instead of a
  runtime.)
- **After the independent review** (0 high, 1 medium, 7 low; fixed in `b440f85f`, `d9d044e5`, `962ea02e` and the
  docs' commit):
  - **M1 (medium), the phone's compile budget:** both phone Low files are at r7's measured size or over it
    (`_lean_spot` 1,863, `_lean_unshadowed` 1,751), so the guard's cold compile of the two, at most about 0.15 s
    each, is a release gate (Known), and the table above says where each file's instructions come from. The one
    cheap cut that leaves the pictures the same: the share compiled out of `_lean` (2 instructions; the 120 pictures
    of the look smoke the same bytes before and after, and no other shader output changed).
  - **L6, the bake once a device:** shared by every runtime that draws lean (the window's, its render into a
    target's, its target views'), released with the last or at the device's shutdown. The look smoke: another
    window's runtime made none of the bake's objects and drew the first window's bytes; a present, a render into a
    target and a target view drew the patterns to the same bytes (0 of 14,400 texels apart; 10,110 apart from the
    scene without them) with one bake (4 objects in the present's log, 0 in the renders'; one array, 3 users), each
    runtime giving it back as it went; it fails on a mutant that bakes a copy a runtime.
  - **L1:** a SPIR-V lean file that doesn't sample the baked detail fails the call naming it (a stale copy beside the
    bake shader, in the look smoke); Metal takes a metallib by its name alone (Changed says so).
  - **L2:** the bake draws with the call's post vertex shader (the look smoke: a folder without
    `production_post.vert`, the call's from elsewhere, bakes and draws). **L7:** the array is taken before the lean
    sets are made. **L3, L4:** the RFC's `_lean` share, the header's and the CHANGELOG's slips.
  - **L5, the tests:** a missing bake shader for a prewarm; the bake shader's reflection; the share with HBAO in the
    full shader (194 texels keep 0.200, nothing outside: a check the delta review found couldn't fail, HBAO occluding
    nothing on the open slab; below); the period's new check, the slabs' own part at the tile's
    lag (lean +0.634 / +0.632 at x 0.2 and +0.566 / +0.564 at 0.05, the full shader's +0.655 / +0.670 and +0.588 /
    +0.607), which fails the no-blocks mutant at both x (+0.98); each paving and share mutant fails again.
  - **Checks:** `check.ps1` 64/64, the Swift suite 306 tests (2 skipped, 0 failures), clang clean natively and as
    `__APPLE__` on the eight touched C files, identity again in the ten runs (421 images each, 0 px different, 0
    run-verify mismatches, no `tier=lean` and no bake line), the views smoke in the four modes; the shaders: against
    0.24.0 the same 28 files differ (311 of 339 the same), against `9544a1db` only `production_model_lean.frag`'s SPIR-V
    and MSL; every public struct (61) the same size and alignment as at `e5a23bcf`, and `BTBHGPUSceneLighting`'s 98
    fields at the same offsets (the share at 364).
- **After the delta review** (of `7388be91`: 0 high, 0 medium, 3 low; fixed in the two commits after it):
  - **DL1, the HBAO check couldn't fail:** HBAO found nothing to occlude on the open slab, so a mutant whose colour kept
    the dimmed ambient but whose HBAO targets got the ambient from before the share passed. The check now draws the
    kaiju's box, so that HBAO darkens the slab round its foot in its shadow, and holds the texels fully in the shadow
    that HBAO darkens by 10 % or more: 104 texels fully in the shadow, 27 of them darkened 30.4 % by HBAO, where share
    0.5 keeps 0.600 of the light with HBAO and HBAO takes 30.4 % at share 0.5 as at share 0; outside the shadow the
    share-0 frame's bytes. That mutant fails it now (it keeps 0.471 there, HBAO taking 38.4 % of the share-0.5 light
    against 23.0 % of the share-0 light).
  - **DL2:** the stale-file refusal skips a SPIR-V module that names nothing (every OpName stripped), since it can't
    tell such a file from a stale one; the header says SPIR-V lean files keep their debug names for the checks. The
    look smoke draws the real `_lean_spot` stripped of its names beside the bake shader, and it fails on the fix taken
    out (the stripped file is then refused as stale).
  - **DL3:** two lines over 120 columns rewrapped. The device's array and its count aren't atomic (the header's
    internal note and RFC 0022 item 3): a frame thread (RFC 0015) must take them under a lock.
  - **Checks:** `check.ps1` 64/64; clang 19 `-Werror` clean natively and as `__APPLE__` on the eight touched C files;
    identity in the plain and verify modes, each through `present_instances` and `present_views`: 421 images each, 0 px
    different, 0 run-verify mismatches.

## [0.24.1] — 2026-12-01

0.24.1: a patch for Be The Bullet Hell v2 on Android. On its Xiaomi 12X (Adreno 650, Vulkan) the game died when it
came back from the home screen: the swapchain acquire failed with `vkGetPhysicalDeviceSurfacePresentModesKHR
VK_ERROR_SURFACE_LOST_KHR`, the canvas present returned it as `BTBH_GPU_WINDOW_FAILURE`, and v2 treats that as fatal.
Android destroys a window's surface in the background, and SDL 3.4.2's Vulkan backend makes a lost surface again only
after a present met the loss; when its own swapchain re-make meets it first, every later acquire fails. No SDL release
fixes that path yet (below). Now a lost surface skips the frame with `BTBH_GPU_OK`, which the new
`btbh_gpu_window_frame_skipped` reports (and `present_clear`'s report), and the next frame's start releases the window
from the GPU device and claims it again, which makes a new surface, with the window's present mode and HDR composition
(its frames in flight carry over); that frame draws. A frame that doesn't lose its surface draws as 0.24.0's. **The
host must pump SDL's events between a skipped frame and its next present** (on Android SDL marks the window minimized
only then; below). **No struct changed size:** a host built against 0.24.0's header stays memory-safe without
regenerating anything. Shaders: 0.24.0's, unchanged. Rust bindings: regenerate only for the new function and
`BTBH_GPU_WINDOW_HAS_SWAPCHAIN_SKIPPED` (the window report's new field sits in a byte that was reserved).

The renderer's checks on the merged release (Windows, Vulkan, RTX 3070 Ti): `check.ps1` 64/64 with the new
`btbh_gpu_surface_lost_smoke` and `btbh_gpu_contract_test`'s asserts on the reports' 0.24.0 sizes, the Swift suite 306
tests (2 skipped, 0 failures), clang 19 `-Werror` natively and as `__APPLE__` on the five C files touched, and identity
against 0.16.0's build in four modes: 421 images a mode, 0 px different, 0 run-verify mismatches. The same holds through
`present_views` with one view and with the cost log and its pass frames on; the views smoke passes in the four modes.
The shaders are 0.24.0's: 336 of 339 outputs byte for byte, and the other three are FSR 3's MSL files that differ
between any two builds. Two independent reviews: the first found one high issue, in the smoke, one medium (skipped
frames of a minimized window now let SDL clean up), five low and nits; the second found one medium (on Android, a
present with no event pump after the loss makes the new surface from a window that is gone), eleven low and four nits.
All are fixed, but for two that are documented: the pump (SDL leaves the renderer nothing to check), and the presents
and `btbh_gpu_window_hdr_state` on one thread. A delta review of the fixes found two low and three nits, all fixed (the
host's error was cut to 511 bytes at every present); after them `check.ps1`, clang and identity in the plain and verify
modes ran again, and the header changed only in comments. On the Mac (Metal, M4 Pro) Be The Bullet Hell v2 ran
`check.sh` on the candidate: it passes.

Be The Bullet Hell v2 tested the candidate on its Xiaomi 12X (Android, Adreno 650), with its own background pause: 22
returns from the background (home five times in a stage and five times in the menus, and two minutes in a browser), and
every one survived. There were 0 `canvas:` errors and 0 pipelines made after a return. Each process printed the
surface-lost line once, recovering after 1 skipped frame, and the picture was right 1.5 s after each return; frame
medians were back to normal at once (a stage at 37, then 38-41 ms with the phone warm). The recents switcher and the
power button pass on the emulator (API 36), with the run paused on return and its audio running; MIUI blocks injecting
them on the phone. HDR isn't available on that phone.

### A lost swapchain surface (Be The Bullet Hell v2, Android)

On `fix/0.24.1-surface-lost` (from `e5a23bcf`: master's v0.24.0 and its CONSUMERS line). v2 is changing its game to
stop drawing between SDL's background and foreground events, so the renderer only has to take the surface coming back;
it also takes a game that keeps drawing, as long as it pumps SDL's events between its presents (a loop that polls them
once a frame does). v2 needs nothing more; it may log the skipped frame.

#### SDL
- **3.4.2 (`external/SDL`, unchanged):** `needsSurfaceRecreate` is set only where `vkQueuePresentKHR` returns
  `VK_ERROR_SURFACE_LOST_KHR` (`SDL_gpu_vulkan.c:10727`). An acquire re-makes the swapchain when the window's pixel
  size changed, when a present returned `VK_ERROR_OUT_OF_DATE_KHR`, or when `vkAcquireNextImageKHR` itself fails (its
  own `VK_ERROR_SURFACE_LOST_KHR` included); the re-make's support query meets the lost surface first (`:4371`-`:4455`)
  and returns false, so the acquire fails (`:10007`, `:10068`). Nothing sets the flag then, and a pending re-make stays
  pending, so every later acquire fails the same way; `SDL_SetGPUSwapchainParameters` and
  `SDL_SetGPUAllowedFramesInFlight` meet the same dead surface. Only releasing the window (`:9876`, the surface
  destroyed) and claiming it again (`:9793`, a surface from the current `ANativeWindow`) makes a new one. A claim whose
  new surface is 0 x 0 returns true but keeps nothing, and leaks the surface (`:9822`).
- **3.4.2 on Android (its Java and C, read):** `SDLSurface.surfaceDestroyed` queues the pause, and SDL drops the
  window's `ANativeWindow` at once (`SDL_android.c:1317`, under SDL's private `Android_ActivityMutex`). SDL marks the
  window minimized only when the host pumps that pause; its resume is queued once the new surface is there. A claim
  between the two hands the NULL window to `vkCreateAndroidSurfaceKHR` (`SDL_androidvulkan.c:153`), which crashes.
  The renderer can't tell: `SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER` is set when a surface comes (`SDL_android.c:1248`,
  `SDL_androidwindow.c:78`) and never cleared when it goes, and SDL's own pointer is private. Hence the pump (below);
  the renderer doesn't pump events inside a present. The pump makes the crash unlikely, not impossible: the surface
  can still go between the pump and that frame's try (the app sent back during that frame), the race 3.4.2's own
  surface re-make in its acquire has (`SDL_gpu_vulkan.c:9987`-`:10002`).
- **Upstream (read on GitHub, not fetched):** `release-3.4.6` added
  [3939fb0](https://github.com/libsdl-org/SDL/commit/3939fb03bf40036dbc8f36e8ee13cbd11277ec67) (from main's c98b36f,
  issue #15322): when `vkAcquireNextImageKHR` itself returns the loss, the surface is flagged and the frame skipped. It
  doesn't cover v2's case, where the re-make's query meets the loss first; that path still fails on `release-3.4.20`,
  on the `release-3.4.x` head (349e419, 2026-11-29) and on main. `release-3.4.14` added
  [0a7820f](https://github.com/libsdl-org/SDL/commit/0a7820fca3b9bc709985c1381dad67a1bfeddc0a) (#15985):
  `Android_Vulkan_CreateSurface` fails instead of passing a NULL window, which 3.4.2 does while the app is in the
  background. With it, the race above fails the renderer's claim instead, and the next frame tries again; and SDL's
  own surface re-make in the background fails with "Failed to recreate Vulkan surface!", which the renderer leaves an
  error (below): a bump of the SDL pin, which waits for its owner, needs a look at that path.

#### Fixed
- **A lost swapchain surface skips the frame instead of failing it**, at every acquire of the window's swapchain (the
  canvas present's and `btbh_gpu_window_present_clear`'s, through one helper):
  - an acquire whose SDL error names a lost surface (`SURFACE_LOST` from any Vulkan call, `NATIVE_WINDOW_IN_USE`, a
    surface that no longer presents) returns `BTBH_GPU_OK`, and `btbh_gpu_window_frame_skipped` reads 1 (and
    `present_clear`'s report has `swapchain_skipped` 1; a skipped canvas frame reports 0 x 0): the frame's offscreen
    work (the scene, the canvas's target passes) is submitted and nothing is presented, as on a minimized window (a
    read-back requested for that frame fails, as there). SDL's error is cleared before the acquire, so only its own is
    read (one that sets none fails, "failed and set no error"); the host's comes back, whole however long, after an
    image or a skipped frame. Other acquire failures fail as before, and so does SDL's own failed surface re-make
    ("Failed to recreate Vulkan surface!"): SDL destroyed that surface already and keeps its handle, which a release
    would destroy again;
  - the next frame's start (its first present, or a scene prewarm before it) releases the window from the GPU device
    and claims it again, checks that SDL kept the window (if not, as SDL 3.4.2's 0 x 0 claim, no further try until the
    window has been hidden, minimized or 0 x 0, since each would leak a surface), gives the new swapchain the present
    mode (chosen again for the host's request, as the claim does) and the HDR composition (RFC 0017; when the new
    surface doesn't offer it, SDR with the fallback `LOST`, and SDL's lists asked again), and checks its SDR format
    against the claim's. The frames in flight (`BTBH_GPU_ALLOWED_FRAMES_IN_FLIGHT`) are SDL's device setting, which a
    release keeps and the claim builds the new swapchain with (`SDL_gpu_vulkan.c:4585`); setting them again would
    rebuild every window's swapchain. That frame draws. Nothing else starts over: the targets, FSR 3's history and the
    HDR frame are the renderer's own textures, and the skipped frame's scene was submitted, so the history is an
    untouched window's. The try's stall is a timed call in the lazy creation log, and its wait for the GPU spares the
    next scene prewarm one;
  - while SDL reports the window hidden or minimized (Android minimizes it in the background once the host pumps the
    pause), or 0 x 0, the frames are skipped and nothing is tried. Each such frame waits for the GPU, since SDL cleans
    up after finished work only at a submit that acquired or at a wait; that also paces a game that keeps drawing in
    the background. At most one try a frame, and SDL isn't asked for an image while the surface is lost;
  - a surface still lost after 60 frames in a row that tried (counted at the try, once a frame: an acquire that met
    the loss, a frame start's try that failed; a present that fails between its try and its acquire leaves the next
    frame neither trying nor counting; a hidden, minimized or 0 x 0 frame starts the count again) fails the next
    frame, and each after it, with SDL's error, the count and the last try's failure, until an acquire succeeds
    (`BTBH_GPU_SWAPCHAIN_LOST_FRAME_LIMIT`, internal; a second at 60 Hz): a real breakage is never hidden;
  - the first surface made again says so with `SDL_Log` (logcat on Android), once a process, with SDL's error, the
    frames skipped, and apart from them those that failed past the bound;
  - meanwhile `btbh_gpu_window_set_present_mode` and `btbh_gpu_window_set_hdr` are kept for the new swapchain, the HDR
    re-check waits, and `btbh_gpu_window_hdr_state` keeps the compositions SDL listed before the loss.
- **The host must pump SDL's events between a skipped frame and its next present**, said at both presents
  (`SDL_PollEvent`, or `btbh_gpu_window_poll_events`): on Android a present before that pump would make the new surface
  from a window that is gone, and the process dies (SDL, above). The pump makes that unlikely, not impossible (the
  surface can still go between the pump and the frame's try, as in SDL's own re-make). A host that pumps once a frame,
  or stops drawing between SDL's background and foreground events, sees one skipped frame when the app comes back.
- **The presents and `btbh_gpu_window_hdr_state` on one thread** (its documentation): a recovery releases the SDL
  window data that `hdr_state` reads.

#### Added
- **`btbh_gpu_window_frame_skipped(window)`**: 1 when the window's last present (`btbh_gpu_window_canvas_present` or
  `btbh_gpu_window_present_clear`) returned `BTBH_GPU_OK` but skipped its frame for a lost surface, the window
  minimized or hidden or not; 0 otherwise (a frame presented, a failed present, the frame of a minimized or hidden
  window whose surface isn't lost, no present yet, a NULL window).
- **`BTBHGPUWindowReport.swapchain_skipped`**, the same for `present_clear`, in the first reserved byte after `hidden`.
- **`BTBH_GPU_WINDOW_HAS_SWAPCHAIN_SKIPPED`** for both.
- **No struct changed size or layout:** `BTBHGPUWindowReport` is 300 bytes and `BTBHGPUCanvasReport` 276, as in
  0.24.0. `btbh_gpu_contract_test` asserts both sizes and the message offsets (0.24.0's, measured against its header).
  Every aggregate in the three public headers (61: the size, the alignment and each field's offset, compiled with
  MSVC x64) is laid out as in 0.24.0, but for the window report's byte 39, `reserved` there and `swapchain_skipped`
  here.
- **`btbh_gpu_surface_lost_smoke`**, in `check.ps1` and `check.sh`. This PC can't lose a surface: internal test hooks
  fail an acquire with Vulkan's `VK_ERROR_SURFACE_LOST_KHR` message (or another), make the claim fail or be undone as
  SDL 3.4.2's 0 x 0 claim is, and make the new surface refuse HDR; the recovery after them is real (SDL releases the
  shown window and claims it again mid-run). Where SDL 3.4.2's Vulkan backend runs (64-bit) the smoke reads SDL's own
  swapchain from its window data, so the present mode, the composition and the image count are SDL's, not the
  renderer's request:
  - two shown windows draw the same frames (a moving camera, FSR 3, simulated HDR10, IMMEDIATE, 3 frames in flight),
    and the second loses its surface at frame 2: that frame returns OK, 0 x 0, the query 1 (0 again after it); frame 3
    makes the surface again in one try and draws; frames 3 to 5 are the untouched window's byte for byte, the
    presented frame (0 of 61,440 bytes differ) and the HDR10 output alike; SDL's swapchain is IMMEDIATE with 3 images
    again, as before the loss and as the untouched window's;
  - a host's SDL error of 700 characters comes back whole after a normal `present_clear`, a scene and canvas frame, a
    loss's skipped frame and the recovery (from the window's second frame: its first loads the shaders, and
    `SDL_ReadIO` clears SDL's error, as in 0.24.0);
  - `present_clear` skips and recovers the same way, the host's SDL error kept; a window in real HDR10 whose new
    surface refuses it (the hook) goes to SDR with the fallback `LOST`, SDL's lists asked again; "Failed to recreate
    Vulkan surface!" and an acquire that sets no error (a stale loss left as SDL's error) fail the present and lose
    nothing;
  - a window in real HDR10 (this PC's NVIDIA lists it, and FORCE takes it with the OS's HDR off) gets an HDR10
    swapchain from SDL again (`RGB10A2`), its HDR state unchanged;
  - minimized, then hidden: 10 frames skipped with OK and no try, the count started again; shown again, the next frame
    makes the surface again and SDL's swapchain takes the V-Sync set meanwhile;
  - a loss that persists with the window shown (each try makes the surface, each acquire loses it): 60 frames skipped
    with OK, then `BTBH_GPU_WINDOW_FAILURE` each frame with SDL's error and the count (the query 0: a failed present
    skipped nothing); 62 tries in 63 frames, one a frame; once the acquires work again, the next frame draws;
  - every claim failing: the window stays released (SDL holds nothing for it) through 41 frames that draw their
    scenes; a canvas present refused after its frame start tried counts once, and the next frame neither tries nor
    counts; the present mode set and the HDR state read on it; 10 hidden frames start the count again, then 60 more
    are skipped and the next fails, its error ending "the last try: SDL_ClaimWindowForGPUDevice: the claim failed
    (test)"; a restore that fails (a format the test makes wrong) releases the window again; HDR10 forced while
    released; the next try draws, SDL's swapchain V-Sync and HDR10 with as many images as before; a window destroyed
    while released;
  - a claim SDL doesn't keep: released, three frames counted without a try; minimized, then the next try draws;
  - the renderer's `SDL_Log` line once in the process, "after 1 skipped frames", though eight windows made their
    surfaces again;
  - three mutants of the recovery each fail the smoke, at the check named: SDL given V-Sync whatever the window's mode
    (SDL's present mode), SDL's default 2 frames in flight set again (SDL's image count, no longer the 3 from before),
    and SDL's lists not asked again after a refused composition (as the branch first had it). The real source passes
    again after them.

## [0.24.0] — 2026-11-30

0.24.0: a lean tier of the lit scene shaders, for phones. A new post bit, `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`,
draws every lit batch with one of three new compile-time cuts of `production_model.frag`. They keep what makes Be The
Bullet Hell v2 readable: the material, emission, the unlit modes, the dig mask, the sun's and the kaiju's own shadow,
and an L1 ambient. A batch that asks for anything else degrades and never falls back to the full shader. On v2's Adreno
650 phone at Low, with the kaiju's own map and one colour target (`production_model_lean_spot.frag`), the frame takes
27-28 ms and the main pass 20-21 ms, against the full shaders' 150-151 and 141.5-142.9 ms. The lean file uses 13
registers against 36, and a lean pipeline compiles in 73-115 ms against 1.87 s. A frame without the bit draws as
0.23.0's (no existing shader changes a byte) and opens no lean file. Shaders: rebuild them; three new files (113). Rust
bindings: regenerate for the new bit and macro.

The renderer's checks on the merged release: on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 63/63, the Swift suite 306
tests (2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode, 0 px different, 0
run-verify mismatches. The same holds through `present_views` with one view and with the cost log and its pass frames
on, where no line says `tier=lean`. The views smoke passes in the four modes. 330 of the 333 existing shader outputs are
byte-identical to 0.23.0's (FSR 3's three MSL files differ from build to build). On the Mac (Metal, M4 Pro) `check.sh`
63/63. An independent review and two delta reviews found nothing high. One medium, fixed before the candidate: a
`present_views` whose views alone carried the kaiju's share drew without it.

Be The Bullet Hell v2 adopted the lean tier for phone Low (mobile `TOUCH_FIRST` at Low), (f) with one target: the sun's
shadow off, the kaiju's `SUN_ONLY | ORTHOGRAPHIC` map on, no HBAO, SSR, FSR 3 or cascades, and a linear post with AA
off. The v1 cards' arena previews draw `_lean_unshadowed`. The Deck and every desktop preset keep the full shaders.
Tested at candidate `01f4c40a`:
- On the Xiaomi 12X (Adreno 650), stage 2 Low: the frame is 27-28 ms and main 20-21 ms, against the full shaders'
  150-151 / 141.5-142.9 ms, which are unchanged from 0.23.0. `tier=lean` is on every line, with no degrade line.
  Registers: `_lean_spot` 13 full, `_lean_unshadowed` 14, and `_lean` 20, one over Round 5's 19. v2 accepts that, since
  `_lean` is A, which phone Low doesn't draw. The full shaders stay at 36 (cover 38). One lean pipeline's cold compile
  is 73-115 ms, against 1.87 s for the full shader, and the prewarm takes 6.7-9.5 s instead of 25 s.
- Metal: `check.sh` 63/63 at `01f4c40a`, and v2's Metal build draws the lean files correctly.
- On Windows (Vulkan, RTX 3070 Ti): with the bit off, v2's frames are 0.23.0's, 0 px in nine scenes below 4K, and at 4K
  with SMAA at render scale 1, 0 px with the same image hashes. Phone Low's main pass is 43 % faster in a stage-3 fight
  and 40 % at the title.

Readability, side by side: the kaiju's shadow, enemies, telegraphs and flashes read as well as before or better. The
ground loses its paving and the sky's specular: it reads warmer, dusk turns orange, the storm is dry and night has no
lamp pools. Round 6 (0.25.0, `diag/lean-round6`) takes these up.

### The lean scene shader tier (RFC 0022 phase 1)

On `feature/0.24.0-lean-tier` (from `4ad8658e`: master's v0.23.0 and RFC 0022), for Be The Bullet Hell v2 on
Android. v2 picked option (f) with one target for phone Low (RFC 0022, decision 18): the sun's shadow off, the kaiju's
own map on, no HBAO, SSAO, SSR or FSR 3, LINEAR and AA off. It needs `production_model_lean_spot.frag`, and all three
files ship so v2 can switch per device class. Hosts:
- set the bit on each frame's post at the preset that wants it (v2: phone Low), and on the prewarm's post, prewarming
  only the tier the preset draws, with the frame's shadows and the spot's real share (`spot_occluder_shadow_strength`
  and `_reach`, not 0 placeholders): the prewarm picks its file as the frame does, and one without the share leaves
  `_lean_spot`'s pipelines to the first frame (a cold compile mid-game);
- keep the radiance cascades off in a lean frame (refused);
- ship the three new files with the others. `BTBH_GPU_SCENE_LEAN=1` tries the tier without a change to the host.

Rust bindings: regenerate for the new bit and macro.

#### Added
- **`BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS`** (post bit 5). In a frame with it, every batch that would draw with a lit
  `production_model*.frag` draws with a lean file, picked by the frame:
  - `production_model_lean.frag` with the sun's shadow on. It has six outputs, and the sun's tent goes through
    0.23.0's comparison taps whatever `directional_shadow_filter` says (`SOFT` and `TENT` draw as `TENT_PCF`). It has
    no spot shadow: a caster casts into the sun's map (option (c)).
  - `production_model_lean_spot.frag` with the sun's shadow off and the spot's on (its 2D map, not the omni cube)
    with an occluder share (`spot_occluder_shadow_strength` and `spot_occluder_shadow_reach` above 0 in a lighting
    the frame's views draw with: the call's, or a view's own in `present_views` and its prewarm; a view whose own
    share is 0 draws none), in a frame whose opaque pass draws into one colour target (no HBAO, SSAO, SSR or FSR 3).
    It writes `SV_Target0` alone (option (f) with one target). It draws the spot's shadow as v2's kaiju takes it: the
    share (`spot_occluder_shadow_strength`) of the light where the spot's own map shadows, the sun's light alone with
    `BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY` and every light without it. The map is read through 2 x 2 comparison
    taps on a binding of its own (slot 5). It has no occluder distance test (`spot_occluder_shadow_reach` only has to
    be above 0), and `BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW` is honoured. The spot light itself isn't drawn.
  - `production_model_lean_unshadowed.frag` otherwise, a spot without the share included: the lean files draw no
    spot light, so its map would darken nothing.
- **What the lean files keep:**
  - the material: albedo, normal map, ORM, the alpha cut-off, emission and the instance light factor;
  - the unlit modes (unlit 2's sun shadow included) and the dig mask;
  - the sun (diffuse and GGX) and the fill (unshadowed), and the BRDF lookup's multiscatter;
  - the ambient from the first four `irradiance_sh` coefficients (diffuse only), with image-based lighting on;
    `ambient_color` otherwise, as before;
  - `RIM`, `SHATTER`, `DISSOLVE` and `SOFT_PARTICLE`;
  - `ICE` as a flat lift: its albedo times 1 plus `surface_parameters0.z`, clamped at 1, and its roughness
    `surface_parameters1.z`, not scaled by the batch's factor. Where they are 0, ICE's defaults: a 0.5 lift and 0.06
    roughness. Its occlusion still takes the batch's factor. A flat normal, no plates or cracks.
- **What they draw without** (the batch degrades, it never falls back):
  - world detail and its tables, the surface detail patterns, wetness, rain and cloud shadows;
  - the cover: a covered batch draws uncovered;
  - `WATER`, `PIXEL_WATER`, `GLINTS`, `GLITTER` and `GLITTER_STATIC`, each drawn as `SURFACE_NONE` with its own
    material;
  - the street lamps, point lights and the dark scene's spot term, the spot light, and the fill's, the omni's and the
    particles' shadows on surfaces;
  - the sky's reflection and the SH reflection.

  A `REFRACT` batch isn't drawn, and the refraction copy isn't made. Unlit transparent batches, lit particles, the
  fast unlit path and the volumes draw as before.
- **A lean frame with the sun's shadow off, the spot's share on and more than one colour target** (HBAO, SSAO, SSR or
  FSR 3's targets) isn't refused (RFC 0022, decision 19: v2's "degrade, don't refuse"). Its lit batches draw with
  `_lean_unshadowed`, without the kaiju's own-map shadow, and a line on stdout says so once a process:
  `BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS: a present with the sun's shadow off and the spot's on draws into 5 colour
  targets (HBAO), and production_model_lean_spot.frag into one: its lit batches draw with
  production_model_lean_unshadowed.frag, without the spot's own-map shadow (said once a process)`.
- **Pipelines:** the lean ones are made by the first frame or prewarm that draws one, in every vertex kind and with the
  depth prepass's twins. `_lean_spot`'s are made only for one-colour-target variants. A host that never sets the bit
  holds none and opens no lean file. Every call that takes a post takes the bit: presents, views, renders into
  targets, and the prewarms, which then make the lean pipelines in place of the full ones. The lazy creation log names
  them by their files.
- **Validation:** with the radiance cascades on (`radiance_cascades.tier` not `BTBH_GPU_SCENE_RC_OFF`), the present,
  the present of views, a render into a target and the three prewarms fail with `BTBH_GPU_INVALID_ARGUMENT`: the lean
  files have no cascades variant. A frame or prewarm with the bit fails the same way, naming the file, when the lean
  file it draws with isn't beside the scene shader; each frame looks for it again until it is there. No full lit
  scene shader is read in a lean frame.
- **`BTBH_GPU_SCENE_LEAN`**, a debug switch read with `SDL_getenv` by each present, render into a target and prewarm.
  `1` draws a frame as with the bit (but a frame with the radiance cascades, which it leaves to the full shaders). `0`
  draws it as without the bit, and lifts the cascades' refusal. Another value is ignored. Trailing spaces, tabs, CRs
  and LFs don't count. While it is set, a line on stdout says what it does to the frame, again when that changes, at
  most 8 times a process. For example: `BTBH_GPU_SCENE_LEAN=1: recognised (the lean tier); the post hasn't
  BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS, the frame draws the lean scene shaders instead (said when this changes, at
  most 8 times a process)`.
- **The cost log:** a lean frame's line, its pass frame's and a render into a target's end with ` tier=lean`: only a
  frame its present committed, so a failed or dropped lean present leaves no tag on the next canvas-only frame's line.
- `BTBH_GPU_SCENE_HAS_LEAN_SCENE_SHADERS` (since 0.24.0).
- **Tests:** `btbh_gpu_scene_lean_smoke` (in `check.ps1` and `check.sh`; `BTBH_LEAN_SMOKE_DUMP` writes its pictures),
  with CTest's `_runs_verify` run (`BTBH_GPU_SCENE_RUNS=verify`) and `_cost_log` run:
  - kept means kept: a grid of v2's readability features, lit by emission alone, within 1 level of the full shader
    with each lean file, on a window of its own whose lazy creation log names the file each case drew with;
  - body shadows: the sun's PCF on lit and unlit slabs at softness 1 and 2, against the full shader's `TENT_PCF` and
    `TENT`; a skinned body in the sun's map (c); the kaiju's own map with the sun's shadow off (f). A frame with the
    spot's map off, or with its caster hidden, or with every receiver flagged, draws as the spot-off frame. With the
    sun's shadow on, the spot changes nothing. With the share's strength or reach 0, (f) draws with
    `_lean_unshadowed` (the lazy creation log), the spot-off frame. Through `present_views` with the views' own
    lightings: the call's share 0 and the views' 0.8 draws `_lean_spot`, apart from the spot-off frame; the call's
    0.8 and the views' 0 draws `_lean_unshadowed`, the spot-off frame; a view without the share in a `_lean_spot`
    frame draws the spot-off frame's half; the views' prewarm covers their frame;
  - the L1 ambient at six normals against the CPU's L1, and the alpha cut-off's and the dig mask's holes against the
    full shader's;
  - every degrade, to the byte against the same frame without the feature, where the full shaders draw the two apart:
    18 of them, the spot light and its omni shadow among them, flat ice against a plain batch with its lift and
    roughness, `REFRACT` with its pipelines;
  - decision 19's frame: the spot-off frame's bytes, the line once, and no `_lean_spot` pipeline;
  - a window's lean present (copied out) against the same scene rendered into a target of its size, with `_lean` and
    `_lean_spot`: the same bytes;
  - pipelines: a lean prewarm (window, views, renders into targets, the spot's frames), then lean frames make nothing.
    A full frame after it makes the full pipelines lazily, named. A full-only window holds no lean set. In a folder
    without the full lit files lean frames draw; in one without the lean files they fail, naming the file;
  - the switch (8 lines over 11 changes; a CR LF value); the cascades' refusal in the six calls (present, views,
    render, three prewarms), and a present after;
  - the cost log (`_cost_log`): `tier=lean` on a lean frame's line and a lean render's, not on a full one's, nor on a
    canvas-only frame's after a lean present that was dropped or failed; FSR 3's lean frames (`_lean`, and (f)
    degraded) after a lean prewarm with FSR 3: they draw, report FSR 3 as their upscaling, make nothing, and say
    `tier=lean`.

  `btbh_gpu_scene_blend_test`: the pick (`btbh_gpu_scene_lean_set`) and the cascades' validation with the switch;
  `btbh_gpu_scene_order_test`: the bit's value and the macro; `btbh_gpu_phase2_shader_test`: the three files'
  reflection (7, 7 and 6 samplers, 2 uniform buffers, `_lean_spot`'s one output); `btbh_gpu_scene_flags_smoke`: bit 6
  is the unknown bit. The frame bench's `+lean`.

#### Unchanged
- **No existing shader changes a byte** (SPIR-V, MSL and reflection; below). No struct grows and no uniform layout
  changes.
- **Without the bit** every frame is 0.23.0's (identity: below), nothing lean is allocated and no lean file is opened.
- **The test hook** `btbh_gpu_scene_set_shadow_compare_test` (internal) clears a depth texture of the window's sun map
  size instead of 4 x 4, so that `_lean`, which reads the map's size from that binding, takes a sensible bias. 0.23.0's
  PCF smoke passes unchanged.

#### Known
- **The phone hasn't run these files.** Their code is Round 5's cuts, to the instruction, with these differences:
  - the bindings renumbered from 0, and the unread resources undeclared;
  - the `shadow_filter_controls` word declared;
  - in `_lean`, the sun map's size read through its comparison binding (the same texture);
  - the flat ice: 42 instructions in each file.

  Qualcomm's compiler gave the cuts 15-19 registers. Whether these files keep them is for the phone guard: the frame,
  the registers and the cold compile against Round 5's.
- **`_lean_spot` writes one colour target:** with HBAO, SSAO, SSR or FSR 3 on, the kaiju's own-map shadow isn't drawn
  in a lean frame with the sun's shadow off (decision 19, above). A six-target twin would be a fourth file.
- **The spot in its omni mode** draws no shadow in a lean frame: no lean file has the cube.
- **`_lean_spot`'s share has no reach test:** every receiver the spot's map shadows takes the share, wherever its
  occluder is; the full shader eases it out for occluders beyond `spot_occluder_shadow_reach` from the light (which
  then keep the classic spot shadow). v2's kaiju light sets the reach to 2.5 times its map's depth, so there the full
  shader's test never eases either (v2's `kaiju_light.rs`).
- **The cuts' look:** flat ice has no plates or cracks, and frozen water may read less apart from open water (v2 checks
  it in its ice biome). Water is flat in its own colour, there's no cover, and a `REFRACT` batch isn't drawn. Night
  keeps its sun or moon, the ambient and every emissive cue, but no lamps.
- **`BTBH_GPU_SCENE_LEAN=1` leaves a frame with the radiance cascades to the full shaders** rather than make a post
  that didn't ask for the tier fail.
- **The lean files declare the world-detail table's block** (set 3, binding 2), as the cuts did, but don't read it.
  The reflection counts 2 uniform buffers, and the pipelines are made with 2.
- **Not run here:** Metal (macOS, iOS) and the phone.

#### Measured
On `feature/0.24.0-lean-tier` (Windows, Vulkan, RTX 3070 Ti):
- **Checks:** `check.ps1` 63/63 (the new smoke, its `_runs_verify` and `_cost_log` runs; 113 shaders, SPIR-V and MSL;
  headers C11 and C++17), the Swift suite 306 tests (2 skipped, 0 failures; two shader-text checks updated for the
  lean code); clang 19.1.5 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__`, on the touched tests (the
  lean smoke, the blend, order and phase 2 shader tests, the flags smoke, the frame bench): clean.
- **Identity against 0.23.0** (the reference images 0.16.0's build drew, which 0.23.0 matched): the image smokes in the
  four modes (plain, shared meshes, no runs, runs verified), the same four through `present_views`, and plain and
  verify with the cost log and its pass frames: 421 images each, 0 px different, 0 run-verify mismatches. No cost line
  says `tier=lean`. The views smoke passes in the four modes.
- **Shader bytes against 0.23.0** (this machine's build of `8a546618`): the 110 existing shaders compile to the same
  bytes in SPIR-V, MSL and reflection, but for FSR 3's three MSL files, which differ from build to build. The three
  lean files are new.
- **Against Round 5's cuts** (diag `f5d0b855`, each recompiled here to the diagnostic build's bytes, then the SPIR-V
  compared in steps with the ids taken out):
  - without the keep-alive branch, the cuts lose only its samples: 14, 10, and 13 plus 2 comparison taps;
  - the production files without the flat ice have the same function code, instruction for instruction. Only
    declarations differ: the bindings renumbered, the unread resources undeclared, the `shadow_filter_controls` member
    declared, and in `_lean` the sun map's size read from its comparison binding at its two call sites;
  - the flat ice adds the same 42-instruction block to each.

  | File (cut) | Words: cut / without keep-alive / production | Function instructions | Comparison taps |
  | --- | --- | --- | --- |
  | `_lean` (`lean_candidate`) | 11,082 / 10,571 / 10,441 | 1,871 / 1,772 / 1,814 | 18 |
  | `_lean_unshadowed` (`lean_unshadowed`) | 7,437 / 7,074 / 7,101 | 1,186 / 1,116 / 1,158 | 0 |
  | `_lean_spot` (`lean_color_only`) | 8,381 / 7,874 / 7,740 | 1,321 / 1,223 / 1,265 | 4 |
  | (the full `_2d_shadows`, `_unshadowed`) | 72,480; 46,336 | 13,955; 9,001 | |

- **The pictures** (`btbh_gpu_scene_lean_smoke`, 128 x 128):
  - the kept features: 0 levels from the full shader with each file (6,370 texels);
  - the sun's PCF: 0 from `TENT_PCF` and at most 1 level from `TENT` in 6-15 texels (2,960-2,991 shadow texels);
  - (c): 3,722 shadow texels, 0 levels; (f): 471, at most 1 level in 4 texels;
  - the L1: 0 levels from the CPU's at six normals (the full shader's L2 and reflections: 36-133 levels away);
  - 12,856 cut-off and 9,972 dug texels at the full shader's;
  - every degrade the same bytes, where the full shaders draw each feature in 1,009 to 12,077 texels;
  - a window's lean present, 160 x 90, against the render into a target: 0 texels apart, with `_lean` and with
    `_lean_spot`.
- **Pipelines:** a lean prewarm made 58 objects for the window, 0 more for its views, 54 for renders into targets, and
  7 each for the spot's frames; the lean presents, views and renders after it made 0. A cold lean frame's lazy log
  names its 7 lit pipelines `production_model_lean.frag`'s and no full lit one. A `REFRACT` batch adds nothing to a
  lean prewarm, against 4 objects for the full one.
- **The cost** (the frame bench, `main_ms` of the cost log's split frames, 2026-11-30 under the perf lock, the GPU idle
  and no other build, test or game running; the Deck preset, 960 x 600 to 1280 x 800, with v2's Low sun map (1024) and
  `TENT_PCF`; two windows of one process, 50 rounds of 16 frames, both orders twice; medians of the rounds'
  differences):

  | ms, `main_ms` | Full shaders | Lean (`+lean`, `_lean`) | Lean against full |
  | --- | --- | --- | --- |
  | Deck preset | 0.766-0.786 | 0.699-0.711 | -0.065 to -0.075 (4 runs; two full windows: +0.002) |

  So the desktop's main pass is about 9 % faster with the tier. The RFC's case is the phone's registers, which this GPU
  doesn't run short of. The CPU (`BTBH_FRAME_BENCH_CPU=1`, the same two windows, both orders twice, 30 rounds of 8
  frames): `prepare` 0.061-0.063 ms against 0.063-0.064, and the present 0.75-0.82 ms against 0.81-0.83, within the
  runs' spread.
- **After the independent review's fixes** (0 high, 0 medium, 9 low: the cost tag on committed frames only,
  `_lean_spot` only with a share, the switch's second read, the smoke's checks above, line widths and doc nits; no
  shader code touched): the three lean files and every other shader artifact are byte for byte the build's above
  (`2b2334bd`'s); `check.ps1` 63/63, the Swift suite 306 tests (2 skipped, 0 failures), clang clean natively and as
  `__APPLE__` on the touched tests, and identity again in the four modes, through `present_views` and with the cost
  log: 421 images each, 0 px different, 0 run-verify mismatches; the views smoke passes in the four modes. The cost
  check fails on a mutant with the earlier tag (a dropped lean frame's canvas-only line said `tier=lean`). The bench
  above ran before the fixes, which don't touch its frames' path (the sun's shadow on: `_lean`).
- **After the delta review's fixes** (0 high, 1 medium, 3 low: `_lean_spot`'s pick takes the share from the lightings
  the views draw with, not the call's alone, which had dropped the kaiju's shadow from a `present_views` whose views
  carry it; the prewarm guidance; FSR 3's upscaling asserted; wraps): the views check draws `_lean_spot` with the
  call's share 0 and the views' 0.8 (682 texels apart from the spot-off frame), `_lean_unshadowed` the other way round
  (the spot-off bytes), and a view without the share beside one with it draws the spot-off frame's half; it fails on
  the call-only pick. The shaders are unchanged (the lean files byte for byte `2b2334bd`'s, the 110 others 0.23.0's
  but for FSR 3's three MSL files); `check.ps1` 63/63, the Swift suite 306 tests (2 skipped, 0 failures), clang clean
  natively and as `__APPLE__`, and identity again in the four modes, through `present_views` and with the cost log:
  421 images each, 0 px different, 0 run-verify mismatches; the views smoke passes in the four modes.

## [0.23.0] — 2026-11-30

0.23.0: the sun's tent shadow filter through hardware comparison taps, for phones. A new filter value,
`BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF`, takes the tent with 4 or 9 bilinear comparison taps instead of 16 gathers,
within one level of the tent's picture but for a few specks a frame; the soft filter is unchanged. A frame that keeps
TENT draws byte for byte as 0.22.0 on NVIDIA Vulkan. On Be The Bullet Hell v2's Adreno 650 phone at Low the main pass
falls from 277-283 ms to 178 ms without the opt-in (the restructured shader allocates 36 registers instead of 48) and to
165 ms with it, and the lit pipeline compiles in 1.84 s instead of 1.98. Shaders: rebuild them; no new files (110).

The renderer's checks on the merged release: on Windows (Vulkan, RTX 3070 Ti) `check.ps1` 60/60, the Swift suite 306
tests (2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode, 0 px different, 0
run-verify mismatches, the same through `present_views` with one view and with the cost log and its pass frames on; the
views smoke passes in the four modes. On the Mac (Metal, M4 Pro) `check.sh` 60/60 and the public headers clean. An
independent review and a delta review found nothing high; the phone's register maximum and cold compile time are now
checked on every candidate.

Be The Bullet Hell v2 tested the candidate: with the tent its frames match 0.22.0's to the pixel, at 4K too (four runs;
0.22.0 against itself differs there by up to 1,873 px from run to run), its replay matches, nothing is made after the
first frame, and the eight changed shaders are the ones listed. It sets `TENT_PCF` on every preset whose sun filter is
the tent (Medium, Low, the Deck and phone Low; High keeps `SOFT`): its main pass is 9 % faster on the Deck preset (0.786
to 0.713 ms) and at 4K Medium (2.830 to 2.573 ms), and 155 to 143 ms on its Adreno 650 at phone Low. From 0.22.0 to
0.23.0 its Deck main pass went from 0.811 to 0.720 ms.

### The sun's tent through hardware comparison filtering (the Adreno main pass)

On `feature/0.23.0-shadow-pcf` (from master `49f57a09`, v0.22.0 and its docs), for Be The Bullet Hell v2 on Android: on
an Adreno 650 (Xiaomi 12X, Qualcomm's driver 512.502.0) its main pass costs 277-283 ms at its Low preset (1608 x 724)
with 0.22.0, and `diag/adreno-main-pass` found most of it in the sun's tent filter, the non-soft path Low takes (16
gathers). The same tent through the comparison sampler's bilinear taps draws the same look for less, and a build with
both compiled in and the taps picked by a uniform cost about the same as one with the taps alone (174 against 172 ms),
so it ships as a value of the existing setting, in today's shader files. On the phone, this branch (`b0e1a114`, v2 at
`7af2a05f`, the same bench at Low) took 165 ms with the taps (`BTBH_GPU_SCENE_SHADOW_PCF=1`) and 178 ms with `TENT`
(`=0`), against 277-283 with 0.22.0's shaders; the driver's highest register in the scene shader is 36 (38 for the cover
variant; 48 before), and the shaders compile in 1.9 s (2.4 s the cover variant). A host that leaves the filter as it is
draws as 0.22.0 (to the byte on the Vulkan desktop tested). Hosts: set `directional_shadow_filter =
BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF` where the tent's gathers cost (v2's Low preset on Android), with this release's
shaders; `BTBH_GPU_SCENE_SHADOW_PCF=1` tries it without a change to the host. Shaders: rebuild them; no new file (110,
as in 0.22.0), the eight shadowed scene shaders change bytes. Rust bindings: regenerate for the new value and macro.

#### Added
- **`BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF`** (2; `BTBH_GPU_SCENE_SHADOW_FILTER_COUNT` becomes 3), a value of
  `BTBHGPUSceneLighting.directional_shadow_filter`: `TENT`'s tent (its radius, one texel wider than the softness and up
  to three, and its depth bias) read through the sun map's comparison binding (slot 8, `SOFT`'s: linear filtering,
  `LESS_OR_EQUAL`) instead of 16 gathers and their weights in the shader. Per axis the texels the tent reaches go in
  pairs, each pair one bilinear comparison tap placed between its two texels by their tent weights and weighed by their
  sum, so that every texel takes exactly its tent weight (`tent_shadow_visibility_pcf` in `production_model.frag.hlsl`,
  the diagnostic's `pcf_runtime` code): 4 taps for a radius up to 2 texels (softness up to 1: v2's day and dusk), 9
  above (its night, softness 2). The same shadow to the hardware's sub-texel filtering precision: on this PC within one
  8-bit level of `TENT`'s frames, in under 1 % of the texels (below); v2's scenes show a few specks more (Known). Both
  of the sun's lookups take it, the lit surfaces' and the unlit ones' that take its shadow (`unlit_enabled` 2 and 3).
  `SOFT` is unchanged.
- **The uniform:** `shadow_filter_controls` (x 1 with the value, yzw 0), a new 16-byte field at the end of the scene's
  fragment uniform block (`BTBHGPUSceneFragmentUniforms` at byte 3152, the shaders' `MaterialPBR`), pushed with the
  shadow block while the frame's shadows are on. Every field before it keeps its offset. Not
  `secondary_directional_shadow_controls.w`, which the diagnostic borrowed: the shader documents that word as "w 0" (no
  "reserved"), the C side doesn't name it, and it belongs to the fill.
- **`BTBH_GPU_SCENE_SHADOW_PCF`**, a debug switch read with `SDL_getenv` by each present, render into a target and
  prewarm, for trying the value on a device without changing the host: `1` draws a lighting's `TENT` as `TENT_PCF`, `0`
  its `TENT_PCF` as `TENT`; `SOFT` stays as asked, and another value is ignored. Trailing spaces, tabs, CRs and LFs
  don't count (an environment file written with CRLF). While it is set (not empty), a line on stdout, as the cost
  log's lines, says its value, whether it is recognised, the lighting's filter and what the frame draws (the sun's shadow
  off included); again when one of these changes, at most 8 times a process. For example:
  `BTBH_GPU_SCENE_SHADOW_PCF=1: recognised (TENT -> TENT_PCF); the lighting asks for TENT, the sun's tent draws
  through the comparison taps (TENT_PCF) instead (said when this changes, at most 8 times a process)`.
- `BTBH_GPU_SCENE_HAS_SHADOW_FILTER_TENT_PCF` (since 0.23.0).
- **Tests:** `btbh_gpu_scene_shadow_pcf_smoke` (in `check.ps1` and `check.sh`):
  - the PCF frames against the tent's at v2's day, dusk and night radius and at radius 1, with lit and unlit
    receivers, at a 256 and the default 2048 sun map: asserted within 2 levels in every channel and a mean of at most
    0.05 levels over the texels' channels (measured below: at most 1 and 0.0019; radius 1 the same bytes here, printed,
    not asserted);
  - which path draws, whatever the device's filtering: with a test-only depth texture cleared to 0 at slot 8
    (`btbh_gpu_scene_set_shadow_compare_test`, internal, bound on its own device only: every comparison tap with a
    reference above 0 fails, as every receiver in the smoke's view has), `TENT`'s frame stays its own and
    `TENT_PCF`'s is the frame of a sun fully shadowed (a blocker drawn into the sun's map only), with the lit and the
    unlit slab, at 4 and 9 taps, and the switch's `1` and `0` move the frames over. An inverted branch fails it (a
    mutant that sent `TENT` through the taps failed at its first assert);
  - the switch to the byte (a trailing CR and LF too), the filter's refusal, and no new pipeline (`TENT`'s and
    `TENT_PCF`'s prewarms each make what the other's frames and renders need, 50 objects each, 46 for renders into a
    target).

  `btbh_gpu_scene_blend_test`: the filter's three values valid, 3 and 255 refused; `btbh_gpu_scene_order_test`: the
  values and the macro; `btbh_gpu_scene.c`: static asserts on the uniform block (the word at 3152, 3168 bytes, within
  SDL's 4 KiB uniform section). The frame bench's `+tent`, `+pcf` and `+wide`.

#### Unchanged
- **No new shader, texture, binding or pipeline:** the eight shadowed scene shaders (`production_model.frag`,
  `_2d_shadows`, `_rc`, `_rc_2d_shadows` and their `production_model_cover*` forms) carry both tents, the comparison
  taps behind a uniform branch, and take the same resources as 0.22.0's. A prewarm with `TENT` covers `TENT_PCF`'s
  frames and the other way round: the value picks no shader.
- **Without the value** every frame is 0.22.0's: to the byte on the Vulkan desktop tested (below), at about its cost.
- **Validation:** a filter of 3 or more fails the present, the render into a target and the prewarms with
  `BTBH_GPU_INVALID_ARGUMENT`, as 2 and more did. A view's own lighting must still be valid; its filter isn't read (the
  call's is), as before.

#### Known
- **The fill's and the spot's tents still gather** (9 gathers each; v2's kaiju spot costs about 16 ms of the phone's
  pass): their maps have no comparison binding (slots 6 and 7 take the plain sampler, and the spot occluder's share reads
  the spot map's depths, so neither can become a comparison binding), and their taps would need a sampler slot each.
  The `_2d_shadows` shaders use 15 of SDL's 16, the full (omni) ones all 16: a spot comparison binding fits the
  `_2d_shadows` variants only (the omni variant keeping its gathers, or the spot and omni maps sharing a slot), bound in
  every pass that draws them, with the pipelines' sampler counts raised; the fill's would need a slot freed too (or the
  two directional maps in one array). Not in this release.
- **Older shaders** (0.22.0's and before) don't read the new word: `TENT_PCF` draws `TENT` with them, the same picture
  without the gain. Shaders newer than the library aren't supported, as before.
- **The device's comparison filtering:** like `SOFT`'s taps, `TENT_PCF` takes the hardware's linear filtering of the
  sun map's comparisons (32-bit float depth); a device that filtered them as nearest would draw the tent blocky. The
  Adreno 650 filters them linearly (the diagnostic's frames weren't blocky).
- **Its accuracy is the device's sub-texel precision:** the taps' places are fractions of a texel, which the hardware
  rounds to its sub-texel bits. With 8 (NVIDIA, Adreno and Apple report 8) the sun's visibility stays within about
  0.003-0.006 of `TENT`'s (a 1-level step at most in the smoke's frames, as measured); Vulkan's minimum, 4 bits, would
  leave up to about 0.04, faint steps in the penumbra that `TENT` doesn't draw.
- **Specks on v2's scenes:** in Be The Bullet Hell v2's frames (Windows, Vulkan) `TENT_PCF` stays within 1 level of
  `TENT` almost everywhere, but 15-130 pixels a frame differ by more than 8 levels, at most 61: specks on shadow edges
  and in reflections beside a glow, which v2 didn't see by eye even at 4x zoom. Not investigated: presumably the taps'
  small visibility difference where the light is bright enough to make it many levels (a glow, its reflection). The
  smoke's scene, lit plainly, shows none.
- **Byte for byte as 0.22.0 is proven on NVIDIA's Vulkan only** (RTX 3070 Ti, 621.14): the tent's SPIR-V is the same
  code, but its set-up moved into the block before the new branch (14 instructions). Metal, which compiles the MSL with
  fast math, and other drivers may round or contract that arithmetic differently: elsewhere `TENT` is 0.22.0's up to
  rounding (an occasional 1-level difference), not checked on a Mac.
- **`TENT` on the Adreno:** 0.23.0's shaders have the diagnostic's `pcf_runtime` shape: the same blocks around the
  sun's tent, with the same instructions in them (below), the gathers behind the new uniform branch. On the phone that
  shape is faster even with the taps off: this branch drew `TENT` in 178 ms against 0.22.0's 277-283 (the diagnostic's
  `pcf_runtime_off` 182 against 291, with the tent drawn and the same registers and code under GLES): Qualcomm's
  Vulkan compiler treats it differently. Nothing in the code makes that so: it is the compiler's luck, and may not
  survive a driver update or a change near the tent (the scene shader's code is kept as the phone measured it).
- **Not run here:** Metal (macOS, iOS). Android ran on the phone (above), not here.

#### Measured
On `feature/0.23.0-shadow-pcf` (Windows, Vulkan, RTX 3070 Ti, driver 621.14):
- **Checks:** `check.ps1` 60/60 (the new smoke; 110 shaders, SPIR-V and MSL; headers C11 and C++17), the Swift suite 306
  tests (2 skipped, 0 failures); clang 19.1.5 `-Wall -Wextra -Wpedantic -Werror`, natively and as `__APPLE__` (through a
  wrapper that includes `SDL3/SDL.h` first), on the touched tests (the shadow PCF smoke, the blend and order tests, the
  frame bench): clean.
- **Identity against 0.22.0** (the reference images 0.16.0's build drew, which 0.22.0 matched): the image smokes in the
  four modes (plain, shared meshes, no runs, runs verified), the same four through `present_views`, plain and verify
  with the cost log and its pass frames: 421 images each, 0 px different, 0 run-verify mismatches. The views smoke in
  the four modes passes.
- **Shader bytes against 0.22.0** (this worktree's build of `49f57a09`): the eight shadowed scene shaders change in
  SPIR-V and MSL, their reflection JSON doesn't (the same samplers and uniform buffers); the other 102 compile to the
  same bytes, but for FSR 3's three MSL files that differ from build to build.
- **Against the diagnostic's `pcf_runtime`:** `production_model_2d_shadows.frag.spv` is that build's shader without its
  keep-alive branch, the word read from the new member (offset 3152, x) instead of member 39's w: with the ids taken
  out, the two disassemblies differ in nothing else. The sun's blocks are the same: 101 and 47 instructions with 4 and 5
  comparison taps behind the `DontFlatten` uniform branch, the tent's 446 with its 16 gathers, at both call sites; 72,480
  words (the diagnostic's 72,971, 0.22.0's 70,705).
- **The pictures** (`btbh_gpu_scene_shadow_pcf_smoke`, 128 x 128, the shadow 2,947 to 3,347 texels): `TENT_PCF` against
  `TENT` at most 1 level in any channel, in 0 to 86 texels a frame, mean 0.0000 to 0.0019 levels; at radius 1 the same
  bytes.
- **The cost** (the frame bench, `main_ms` of the cost log's split frames, 2026-11-29 under the perf lock, the GPU idle
  and no other build, test or game running; 0.22.0's shaders from the baseline build in one window, this branch's in
  another, both through this branch's core; 50 rounds of 16 frames; two-window runs in both orders, medians of the
  rounds' differences):

  | ms, `main_ms` | Deck preset (960 x 600, sun map 1024: v2's Low map) | 1080p (sun map 2048) |
  | --- | --- | --- |
  | `TENT`: 0.22.0's shaders | 0.86-0.87 | 1.59-1.62 |
  | `TENT`: 0.23.0's, against 0.22.0's | +0.002 to +0.018 (4 runs; median +0.002) | -0.009 to +0.026, one run +0.110 (8 runs; median +0.014) |
  | `SOFT`: 0.23.0's, against 0.22.0's | +0.002, +0.007 | -0.037, -0.012 |
  | `TENT_PCF` against `TENT` (0.23.0), softness 1 / 2 | -0.04 to -0.11 / -0.04 to -0.10 | -0.15 to -0.28 / -0.21 to -0.28 |

  So without the value the main pass costs what it cost to within about 0.01 ms (1 %), at the edge of what these runs
  resolve: on this machine a window's pass sits at one of two levels about 0.06-0.09 ms apart at 1080p, which in runs
  of four windows made 0.23.0's tent look 0.06-0.09 ms slower in four of them and 0.09 ms faster in the fifth. With the
  value the pass is 5-12 % faster at the Deck preset and 9-17 % at 1080p (the ranges span runs of two to six windows).
  The CPU (two processes of each core, `BTBH_FRAME_BENCH_CPU=1`, the soft frame): `prepare` 0.062 ms in both, the
  present 0.552-0.553 ms against 0.571-0.578.
- **After the independent review's fixes** (the path check, the switch's line, the uniform block's static asserts, this
  text; the scene shader's code untouched): the eight shadowed scene shaders and every other `production_model*`
  artifact (54 files: SPIR-V, MSL and reflection) are byte for byte `b0e1a114`'s, the build the phone measured;
  `check.ps1` 60/60, the Swift suite 306 tests (2 skipped, 0 failures), clang clean natively and as `__APPLE__` on the
  touched tests, and identity again in the four modes, through `present_views` and with the cost log: 421 images
  each, 0 px different, 0 run-verify mismatches; the views smoke passes in the four modes. The path check fails on a
  mutant whose C mapping sends `TENT` through the taps (at its first assert).

## [0.22.0] — 2026-11-29

0.22.0: a temporal filter for the half-resolution reflections (RFC 0021 phase 2), asked for by Be The Bullet Hell v2.
With `BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION` the reflections keep a history that evens them out, so wet ground under
moving lights no longer sparkles; a frame without the flag draws byte for byte as 0.21.1. Hosts that set
`temporal_reset` only for FSR 3 should now set it on every cut whatever the upscaler: it resets the reflections' history
too. Shaders: rebuild them; `production_ssr_temporal.frag` replaces `production_ssr_denoise.frag` (110 in all).

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 59/59, the Swift suite 306 tests
(2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode, 0 px different, 0
run-verify mismatches, the same through `present_views` with one view, with the cost log and its pass frames on, and
with the half flag set and SSR off; the views smoke passes in the four modes. The Mac's `check.sh` (M4 Pro) passes
59/59; there the smoke's infinite scene colours are held as 65504 (the half floats' largest) rather than infinity, so
the filter's skip of a non-finite current tap is checked on Vulkan alone.

Be The Bullet Hell v2 tested the candidate: nothing made after its prewarm with the half flag set, the flag off as
0.21.1, and its sparkle gone (in all four of its 4K High scenes half with the filter sparkles less than full resolution:
rain 13.4 % to 7.6 %, flood still 16.9 % to 10.3 %; under a rainy pan its reflections are 13 % dimmer than full). It
saves less there than on the frame bench, 0.06-0.09 ms at 4K High and 0.12-0.25 ms at render scale 1 (its reflection
rays are short), so its Reflections Auto takes Half on a native 4K render only.

### The reflections' temporal filter (RFC 0021 phase 2)

On `feature/0.22.0-ssr-temporal` (from `rfc/0021-phase2`, itself master `93fd744c`, v0.20.0, and the RFC's documents; it
merges after 0.21.0), asked for by Be The Bullet Hell v2: its test of 0.20.0 found red and gold blocks sparkling in wet
ground under the kaiju's effects with `BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION`, so its Reflections Auto stayed Full
(RFC 0021's decision 5); RFC 0021 phase 2 (`docs/rfc/0021-phase2.md`) measured why and v2 took its recommendation on all
11 questions. The half flag's reflections change (by design, below); a frame without the flag runs the passes and
pipelines 0.20.0 ran, makes what it made, waits where it waited and draws the same bytes. Shaders: rebuild them; 110 are
built, as in 0.20.0: `production_ssr_temporal.frag` replaces `production_ssr_denoise.frag` in `CMakeLists.txt`'s list
(v2 copies the list), and `production_ssr_trace.frag` and `production_ssr_upsample.frag` change bytes. Rust bindings:
regenerate for the new macro.

#### Added
- **The temporal filter** (`production_ssr_temporal.frag`, `production_ssao_resolve.frag.hlsl` with `BTBH_SSR_PASS` 2,
  in 0.20.0's denoise's place): each traced half-size texel takes the denoise's 3 x 3 (tent, depth within 2 %, class),
  each tap also weighed by `1 / (1 + luma)` so that one ray's bright hit doesn't spread, and a tap whose colour isn't
  finite (tested on its bits) left out; then, with a history, the block's centre at its plane depth is reprojected with
  the frame before's view-projection as drawn (FSR 3's jitter in it), the history's four texels there count where they
  traced, lie on the view's own half, are finite and hold a plane depth within 3 % plus 0.05 of the point's then (under
  an orthographic view, in that frame's depth range); their mean, clamped to the 3 x 3's YCoCg mean plus or minus one
  deviation, keeps 7/8 of the result (less where only part of the four count). Fixed (RFC 0021 phase 2's decision 3):
  no knob.
- **The history:** two half-size RGBA16F targets written by turns (one more than 0.20.0's). Each view takes its half's
  where the scene frame before drew the same views on the same halves at the same render size and ran the passes to
  the end; it starts anew on `temporal_reset`, on a view's `BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET` (its half alone), with
  any upscaler; at a new render size (also one whose half is the same); after a scene frame without the flag or without
  SSR; and after a frame dropped before it was submitted. Canvas-only frames leave it. Renders into targets
  (`render_to_target`, target views) run in a runtime of their own: they neither read nor write the window's history,
  and keep none of their own.
- **The class target:** the trace writes each block's class (its averaged, snapped normal, itself, in RGBA16F) beside
  its colour, a second colour target of its pass; the filter and the upsample read it (the upsample's four in three
  gathers) instead of reading the render-size normals at the blocks' corners, normalizing and snapping them: the
  ground's and a ceiling's class exactly, a wall's heading within 5e-4 radians.
- `BTBH_GPU_SCENE_HAS_SSR_HALF_TEMPORAL` (since 0.22.0).
- **Tests:** `btbh_gpu_scene_ssr_half_smoke` checks the history in play and each reset path to the byte, renders into
  targets leaving it alone, no history tap across the line of a moving split, trails, NaN and infinite history texels,
  the resolve's target not made, and the sparkle under FSR 3 against full resolution's (each fails on a mutant filter:
  no history, no view test, no clamp, no finite test); and, from the branch's independent review, a dropped frame, a
  new render size with the same half size, an orthographic view's changed depth range and infinite colours in the
  scene; `BTBH_SSR_HALF_SMOKE_ONLY` runs those alone. The frame bench's
  RFC 0021 phase 2 scene (`+kaiju +night +rain +close +pan`), its dump sequences (`BTBH_FRAME_BENCH_DUMP_SEQ`, `_CROP`),
  and `tools/frame_bench_flicker.py`, the sparkle measure.

#### Changed
- **What the half flag draws** (0.20.0's frames with the flag, exactly):
  - The first frame with it, and every frame after the history starts anew, is 0.20.0's but for the denoise's taps
    weighed by their brightness (on the smoke's street the reflections' energy is 0.980-0.999 of full resolution's,
    0.20.0's 0.986-1.013; the reference scene's 4 x 4 blocks err by 1.83 levels on average, 0.20.0's 1.84), the trace's
    march stepping in clip space (the same points to rounding) and the classes read through the class target (the same
    to its rounding).
  - Every later frame blends its history: on a still camera with no motion it settles on that frame; with motion,
    jitter or moving lights it evens the reflections out over the frames, and a moving light's reflection follows it a
    frame or two behind (on the smoke, 4 frames after a bright box moved 0.09 % of the pixels are more than 4 levels
    off a frame without history, 6 at most; 6 frames after, 0.025 %).
  - Memory, at a 2560 x 1440 render: the half-size targets are 29.5 MB (four RGBA16F: the trace's, two for the
    history, the classes; 0.20.0's two, 14.7 MB); `ssao_resolved_texture` (29.5 MB) isn't made by a frame or a prewarm
    with the flag and SSR and no occlusion (the SSAO or the cascades' contact AO), which never writes it, so v2's
    setting holds 14.7 MB less than with 0.20.0. A frame that needs it makes it (named by the lazy creation log); a
    frame without the flag makes it where 0.20.0 did.
- `temporal_reset` and `BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET` also reset the half-size reflections' history, beside what
  they reset already: `temporal_reset` FSR 3's and the volumes' histories, the view flag the view's volume history
  (since 0.19.0).
- `btbh_gpu_window_scene_ssr_half_textures` (internal, the smokes') gives the four half-size targets and which history
  the last frame wrote; `btbh_gpu_window_scene_ssao_resolved_texture` is new.

#### Known
- **One check is Vulkan's alone:** on Metal the smoke's infinite scene colours gave no traced texel that isn't finite
  (the Mac's run of the candidate, M4 Pro: its scene target holds them as 65504), so the filter's skip of such taps of
  the current frame is not checked there. The history's skip, with the same test of the bits, is checked on both.
- **Moving reflectors:** the history is reprojected by the camera alone (a reflector's surface is taken as still): a
  moving glossy object's reflection leans on the clamp. v2's reflectors (the ground, the water, the glass) don't move.
- **The reflected point's parallax** under a moving camera is left to the clamp (the history moves with the surface,
  not with the reflected image): a little softer while the camera moves.
- **The luma weighting dims** a speckled reflection's brightest dots: on the still city in the rain the reflections'
  energy is 0.90 of full resolution's (0.20.0's 0.99); in the kaiju scenes it is 0.997-1.006 (0.20.0's 1.08-1.16, too
  bright).
- **Screen-space reflections can differ from run to run on NVIDIA** (v2's report on 0.21.0; 0.20.0 does the same): two
  runs of one build may draw one of two pictures (16,000 to 24,000 pixels at 4K in Be The Bullet Hell v2), though the
  renderer hands the GPU the same data. The difference is made in the reflection shader's march, where the per-pixel
  dither amplifies the driver's rounding (RTX 3070 Ti, driver 621.14). With all of that shader's arithmetic `precise`
  it did not appear (0 of 20 runs, against 10 of 20), which is not shipped: its cost is unmeasured, on Apple it would
  turn about 180 operations into unoptimised helper calls, and it only buys exact captures. A smaller difference
  (under about 1,000 pixels, mostly by 1 level) starts before the reflections. Compare captures with reflections and
  volumes off, or with a tolerance. Measured with full-resolution reflections; with the half flag's history a
  difference would also carry into later frames (not run).
- **0.20.0's Known** stands for the trace and the upsample (holes, thin things, creases, the classes by the line between
  views and at a target view's rect, beyond 60,000 units, orthographic thickness).

#### Measured
On `feature/0.22.0-ssr-temporal` (Windows, Vulkan, RTX 3070 Ti):
- **Checks:** `check.ps1` 59/59 (110 shaders, SPIR-V and MSL; headers C11 and C++17), the Swift suite 306 tests (2
  skipped, 0 failures); clang 19.1.5 `-Wall -Wextra -Wpedantic -Werror`, natively and with `__APPLE__`, on the touched
  tests (the SSR half smoke, the frame bench; the flags smoke and the order test too): clean.
- **Identity against 0.20.0** (this worktree's build of `93fd744c`): the image smokes in the four modes (plain, shared
  meshes, no runs, runs verified), the same four through `present_views`, plain and verify with the cost log and its
  pass frames, plain and verify with `BTBH_SMOKE_SSR_HALF=1` (the flag with SSR off): 421 images each, 0 px different,
  0 run-verify mismatches, 54 cost lines and 8 pass frames as before. The views smoke in the four modes, the HDR,
  distortion, cover, volumes, prepass and SSR half smokes pass.
- **Shader bytes against 0.20.0:** 107 of the 110 shaders compile to the same SPIR-V, MSL and reflection JSON (the
  resolve's included), but for FSR 3's three MSL files that differ from build to build; `production_ssr_trace.frag` and
  `production_ssr_upsample.frag` change in all three forms (the trace's second output; the upsample reads slot 0);
  `production_ssr_temporal.frag` is new and `production_ssr_denoise.frag` gone.
- **The sparkle** (the frame bench's dump sequences, `tools/frame_bench_flicker.py`: 24 frames, the reflecting pixels
  full resolution's; the reflection term's second difference over 8 levels, its 8 x 8 blocks' over 2 levels, and RFC
  0021's frame-to-frame share over 8 levels; 0.20.0 through the RFC experiment's bench, the same scenes, and its
  shaders; full resolution's numbers come out the same from both binaries):

  | Scene (`none+wet+smooth+glass+kaiju+night+rain+close` but the city) | Full | 0.20.0's half | **0.22.0's half** |
  | --- | --- | --- | --- |
  | 4K High (FSR 3), the effects moving | 15.0 % / 22.5 % | 17.7 % / 27.7 % | **14.1 % / 21.2 %** |
  | 4K High, the camera panning | 25.4 % / 29.0 % | 22.7 % / 36.1 % | **15.9 % / 26.1 %** |
  | Native 4K (FSR 3 at scale 1) | 15.6 % / 22.2 % | 18.5 % / 27.1 % | **14.4 % / 21.4 %** |
  | Deck preset (FSR 1, no jitter) | 19.4 % / 26.2 % | 17.0 % / 29.7 % | **10.8 % / 20.4 %** |
  | The city in the rain at 4K High, still (frame to frame over 8) | 0.17 % | 0.79 % | **0.21 %** |

  The reflections' energy is full resolution's within 1 % in the kaiju scenes (0.20.0's 8-16 % too bright), 0.90 of it
  on the still city (0.20.0's 0.99: the luma weighting dims a speckled reflection's brightest dots); their 6 x 6 blocks
  err against full resolution's by 2.1-4.6 levels (0.20.0's 2.4-6.1).
- **The cost** (the `ssr` step, cost log pass frames, 40 rounds of 8 frames interleaved, 2026-11-29 under the perf lock,
  before each run the GPU idle and no game or other agent's build or test running, the CPU at 0-100 % with v2's CPU-only
  jobs, at 97-100 % for six of the Deck preset's seven runs; medians; the 10th-90th percentiles are in
  `docs/rfc/0021-phase2.md`'s "Phase 2 as built"):

  | ms: full / 0.20.0's half / **0.22.0's half** | 4K High (FSR 3) | 4K, FSR 3 at scale 1 | 4K, no upscaler | Deck preset |
  | --- | --- | --- | --- | --- |
  | Kaiju scene | 0.628 / 0.489 / **0.499** | 1.460 / 1.062 / **1.110** | 1.383 / 1.054 / **1.066** | 0.114 / 0.099 / **0.103** |
  | Kaiju scene, split | 0.627 / - / **0.486** | 1.456 / - / **1.084** | 1.460 / - / **1.103** | 0.117 / - / **0.113** |
  | City | 0.901 / 0.503 / **0.532** | 1.920 / 1.053 / **1.131** | 1.794 / 1.015 / **1.074** | 0.168 / 0.127 / **0.127** |
  | City, split | 0.772 / 0.468 / **0.474** | 1.691 / 0.954 / **0.984** | 1.657 / 0.964 / **0.980** | 0.162 / 0.112 / **0.117** |

  (The split kaiju scene has no 0.20.0 figure: its close cameras are newer than the experiment's bench.) So at 4K High
  half resolution saves 0.13 ms (21 %) of `ssr` on the kaiju scene and 0.37 ms (41 %) in the city against full
  (0.20.0's: 0.14 and 0.41), and the filter with the two cuts costs 0.006-0.029 ms over 0.20.0's half there, 0.030-0.078
  at native 4K under FSR 3, 0.012-0.059 without an upscaler. At the Deck preset (v2 keeps SSR off there) half saves
  0.004-0.011 ms on the kaiju scene and 0.041-0.045 in the city, and the filter's 0-0.005 ms over 0.20.0's half is
  not resolved: full resolution, whose shaders are the same, differs by up to 0.008 there between the two binaries'
  runs (by up to 0.036 at the 4K sizes).
- **After the independent review's fixes:** `check.ps1`, the Swift suite, the identity runs, the smokes and clang pass
  again, the smokes' numbers unchanged; of the shaders only `production_ssr_temporal.frag`'s SPIR-V and MSL change. The
  sparkle and cost tables above are the filter's before the fixes, not re-run: its non-finite tap test costs, A/B in one
  process in both window orders, 0.008-0.024 ms of `ssr` at native 4K under FSR 3 and nothing measurable at 4K High
  (+0.0005 ms in the city).

## [0.21.1] — 2026-11-29

0.21.1: one opt-in batch flag for CHIMERA. `BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES` draws a see-through batch before
the lit volumes, so the volumes' apply fogs it together with the opaque surface below: CHIMERA's ground layers, shore
foam, creep, decals and its soft abyss veil take its fog of war. A game that never sets the flag, and every frame
without volumes, draws byte for byte as 0.21.0. Shaders: 0.21.0's, unchanged.

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 59/59, the Swift suite 306 tests
(2 skipped, 0 failures), and identity against 0.16.0's build in four modes: 421 images a mode, 0 px different, 0
run-verify mismatches, the same through `present_views` with one view and with the cost log and its pass frames on; the
views smoke passes in the four modes. An independent review found no bug and measured the HBAO interaction (CHIMERA's
Ultra): the AO is laid once on the opaque scene, never twice and never skipped, and the fogged frame equals the
composite of the unfogged one within 0 outliers. CHIMERA adopts it next.

### BEFORE_VOLUMES for ground layers (CHIMERA)

On `feature/0.21.x-before-volumes` (from `release/0.21.0`, `5518bd2a`), asked for by CHIMERA: its fog of war is a
volumes field (RFC 0019), which fogs the opaque picture, but most of its ground is see-through layers drawn over the
opaque ground (grass, paths, sand, earth, ash, snow, shore foam, creep, decals and marks), and those drew after the
volumes, so the fog of war barely read on them. One opt-in batch bit; no shader changes, no struct changes size, no
new pipeline. A game that never sets it draws every frame byte for byte as `5518bd2a`, with no new pipeline,
allocation, wait or render pass. Rust bindings: regenerate for the new constant. Shaders: unchanged.

#### Added

- **`BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES`** (flags2 bit 5, `BTBH_GPU_SCENE_HAS_BEFORE_VOLUMES`): on a frame that
  draws volumes, a transparent batch with the bit draws after the opaque pass and before the volumes are laid over the
  picture (the grid's apply pass, or `QUALITY_ANALYTIC`'s pass), in a pass of its own ("BTBH Forward Transparent Draws
  (before volumes)"), so that the volumes fog it together with the ground under it.
  - **Right for what lies on an opaque surface:** the apply reads the opaque depth (transparent batches write none),
    which for a ground layer is the ground's. A batch that floats is fogged at the depth behind it, by the media between
    it and that surface too (over the sky, out to `far_distance`). Where that is the look wanted the bit gives it
    (CHIMERA's abyss veil, a soft unlit sheet over the abyss floor, takes the floor's fog); for smoke and effects that
    should take only the media in front of them `BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES` is the bit, where its shader
    takes it.
  - **Every transparent kind but a refracting one takes it,** soft and lit particles among them: a soft particle fades
    against the scene's distance before the volumes as after them, since the distance pass runs before both, per view.
  - **Order:** the flagged batches keep their order among themselves (the host sorts its layers) and come before every
    unflagged transparent batch, wherever they stand in the array. So flag together the see-through batches that lie on
    one another: foam flagged on see-through water that isn't would draw under the water.
  - **The pass** comes after the ambient occlusion, the reflections and the distance pass, as the transparent pass does,
    and gives a batch what that pass gives it: the same target, depth test, pipelines and blocks, the soft particles'
    distance, the lit particles' light, FSR 3's reactive mask.
  - **Frames that draw no volumes** (none set, `QUALITY_OFF`, an empty frame, `FALLBACK_EMPTY`, a view that isn't
    perspective; renders into targets; the cascades' debug views): the bit changes nothing, to the byte, in the
    batches' order. With two views, a view without volumes draws its flagged batches so; a frame whose views let in no
    flagged batch draws no extra pass.
  - **Refused** (the presents fail with `BTBH_GPU_INVALID_ARGUMENT`, naming the batch), volumes set or not: a batch the
    opaque pass draws (as `IN_VOLUMES` there), a refracting batch (`REFRACT`), and the bit with `IN_VOLUMES`
    (contradictory). **The prewarms drop it** from such a batch and prewarm it as without it (as 0.21.0's prewarms do
    the prepass bit), so a prewarm template may keep it on every kind (the presents still refuse it there).
  - **No new pipeline:** the pass draws with the transparent pass's targets and the batch's own pipelines; a prewarm
    without the bit covers frames with it.

#### The frame

- **One more render pass,** on frames that draw volumes and have a flagged batch in a view that draws them: the scene
  colour, depth and stencil (and under FSR 3 the reactive mask) loaded and stored once more, and the depth taken from
  attachment to sampled and back once more for the apply, which samples the depth and so can't share the pass. The
  target is the one the apply reads and blends into, at every tier and in each view.
- **FSR 3's reactive mask:** the flagged batches' pass clears and marks it, the apply loads it (it cleared it before)
  and adds its marks, and the transparent pass loads it; every writer keeps the strongest, so the mask is the frame's
  with the batches unflagged, to the byte.
- **Split views:** each view draws its flagged batches clipped to its half in the new pass, and each view's apply then
  fogs its half as before (each pixel takes one view's volumes). A view that draws no volumes draws its flagged batches
  after the apply, in their order.
- **Runs:** the bit is out of the run key's shared part (as the prepass bit: it changes nothing a pass binds or
  pushes), so without the split a flagged batch continues its unflagged twin's run; the geometry passes compare it in
  a view that draws its flagged batches apart, so flagged and unflagged batches never share a run across the split.
- **The cost log:** the new pass is in the transparent group (each view's part with two views). The split before the
  apply is left out on such frames, since the new pass's own split closes the distance pass's piece with it, so a frame
  of one view has as many pieces as before; two views have one more (the new pass's split between them).
- **The slot caches:** the new pass is a pass of the geometry loop and starts each view with every cache empty (the
  world-detail table, the cover, the lift, the lit particles' block, the run, the batch), with the bound pipeline and
  buffers reset per pass, as the transparent pass after the apply does; `pushed_table`-style stale pushes can't cross it.

#### Tests

- **`btbh_gpu_scene_order_test`:** what may carry the bit (14 transparent kinds), what may not (opaque, refracting,
  `IN_VOLUMES`), bit 5 its own, and the run key: the shared key ignores it, the geometry passes' key compares it only
  in a view that draws its flagged batches apart.
- **`btbh_gpu_volumes_smoke`** (layers 2 cm over the ground: sand, grass lit with the scene shader, a multiplied
  scorch mark, added foam and an unflagged see-through quad; half a unit up, a soft unlit veil):
  - without volumes drawn (none, `OFF`, `EMPTY`, orthographic, split, a render into a target) the flagged frame is the
    unflagged one to the byte, in its order;
  - with them (`LOW`, `HIGH`, `ANALYTIC`) every pixel is the frame of the layers without volumes times `T` plus `S` at
    the ground's depth, from the CPU reference, where the same layers unflagged miss it;
  - the order: flagged layers keep theirs and draw before an unflagged one wherever it stands, which lies over them;
  - the veil (an unlit soft particle floating over the floor): fogged at the floor's depth with its fade, at `LOW` and
    `ANALYTIC`, one view and two, each frame drawn right after one that left the smoke's plate's distance in the
    texture, so a stale distance would show;
  - split views: an angled line (every pixel one view's apply), two cameras each half against its own grid, and a view
    without volumes beside one with them (its half is the unflagged frame to the byte);
  - refraction, which copies the picture after both transparent passes: an identity refraction over the layers shows
    them fogged, one view and two;
  - FSR 3's reactive mask is the unflagged frame's to the byte while the pictures differ;
  - the refusals and the prewarm dropping the bit; runs under `BTBH_GPU_SCENE_RUNS=verify`; a prewarm without the bit
    makes what one with it does, and the flagged frames after either make nothing.
- **`btbh_gpu_scene_flags_smoke`:** its unknown-`flags2` loop knows bit 5 (the present refuses it on that opaque
  batch, the prewarm drops it).
- **Swift:** two source probes (`GPUWindowProbeTests`) follow the resolve's new condition (`first_transparent_step`);
  they still hold that it runs once, before the transparent pass.
- **Each check fails without its part of the change:** with the core mutated (no pass before the apply; the apply
  clearing the reactive mask again; the distance pass after the new pass; a view without volumes parting its batches
  too), the fogging, the reactive-mask, the veil's and the mixed views' checks fail.
- **`btbh_gpu_volumes_bench`:** `BTBH_VOLUMES_BENCH_LAYERS=<n>[,pair]` adds ground layers; `pair` draws them flagged
  in the "on" configurations and unflagged in the "off" ones, the volumes on in both.

#### Measured

This PC (RTX 3070 Ti, Vulkan), under the perf lock with the GPU idle and no other build, test or game running;
`btbh_gpu_volumes_bench` with the full setting and `BTBH_VOLUMES_BENCH_LAYERS=24,pair` (24 see-through ground layers,
18 units square, overlapping: sand, lit grass, multiplied scorch), 24 rounds of 8 frames; the paired difference, the
layers flagged less unflagged (median, ms; two runs, and a third of 48 rounds at 4K High):

| Setting | One view | Split | Frame, one view |
| --- | --- | --- | --- |
| `LOW`, the Deck preset (960 x 600 to 1280 x 800, FSR 1) | -0.001, -0.005 | -0.009, 0.003 | 2.68 |
| `HIGH`, 4K High (2560 x 1440 to 3840 x 2160, FSR 3) | 0.021, 0.037, 0.029 | 0.011, 0.009, 0.006 | 9.2-9.4 |

The extra pass costs nothing measurable at the Deck preset and about 0.03 ms at 4K High with one view (the 10th to
90th percentiles of the paired rounds reach about -0.09 to 0.15 ms). A tile-based GPU (Apple's) pays the extra load
and store of the targets in bandwidth; not measured.

#### Checks

On this PC (Windows, Vulkan, RTX 3070 Ti), with the core of `b993c824` (later commits change tests, comments and docs
only):
`check.ps1` 59/59; identity against the 0.16.0 build's images in four modes (plain, shared meshes, no runs, runs
verified), the same four through `present_views`, and plain and verified with the cost log and its pass frames on: 421
images each, 0 px different, 0 run-verify mismatches; the views smoke in the four modes; the volumes smoke also under
`BTBH_GPU_SCENE_RUNS=verify` (0 mismatches) and under the cost log with pass frames. The Swift suite, once its two
probes followed (`662f106a`): 306 tests (2 skipped, 0 failures). Shader bytes: no shader source or build rule changes,
and all 333 files match a 0.21.0 build's but the three FSR 3 `.msl` files that change on every build. clang 19.1.5 (the
Swift toolchain's) `-Wall -Wextra -Wpedantic -Werror`, natively and with `__APPLE__`: the four touched C tests clean.
Not run: macOS, Linux.

## [0.21.0] — 2026-11-29

0.21.0: HDR phase 2 from the owner's first Steam Machine run, and Be The Bullet Hell v2's asks after 0.20.0. **HDR**
(RFC 0017): per window, the highlights' knee and shoulder in the exposed scene's units and an opt-in highlight
saturation; the default shoulder widens to 8 times the knee; the automatic peak becomes 800 under Wine when the report
is gamescope's 1499 fallback, the EDR headroom on Apple, and otherwise the report capped at 1000; `BTBH_GPU_HDR_HSAT`;
the Machine procedure rewritten as the next run's capture steps. **v2's asks:** the prepass prewarm drops the bit where
it can't apply and can make both variants (`BTBHGPUScenePost.prewarm_flags`, the old `temporal_reserved[0]`: zero it); a
split frame's own `ssr` cost group; `check.sh`'s macOS deployment target. Only HDR pictures change for a host that sets
nothing (the shoulder and the peak rule); SDR frames are byte for byte 0.20.0's. Shaders: rebuild them (110; four HDR
variants change bytes).

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 59/59, the Swift suite 306 tests
(2 skipped, 0 failures), and identity against 0.16.0's build in four modes (plain, shared meshes, no runs, runs
verified): 421 images a mode, 0 px different, 0 run-verify mismatches, the same through `present_views` with one view
and with the cost log and its pass frames on; the views smoke passes in the four modes. The HDR smoke matches its CPU
reference with and without a LUT, and with a shoulder of 4 the same peak gives 0.20.0's HDR frames byte for byte. HDR
phase 2 had an independent review and two delta reviews (the CAS limiter now caps each channel), the small items one
review; all findings are fixed.

Be The Bullet Hell v2's test of the candidate (`5518bd2a`, then `ba4c30c4`, whose shaders are the same bytes; Windows,
Vulkan, RTX 3070 Ti) passed, and v2 adopts it. With HDR off its frames match 0.20.0: no pipeline after frame 1, its
pixel scenes within its noise, its replay matches, 1,442 tests, its doc tests, examples, UI tour and text check pass; no
pipeline after frame 1 with the prepass everywhere either, or while HDR is toggled. Both prewarm changes work (one
prepass template with `PREPASS_BOTH_VARIANTS` in place of its second templates), and its cost tool reads a split's
`ssr_ms`. Highlight saturation costs nothing measurable in its scenes (post 2.795 ms with it, 2.796 without). The 8x
shoulder is gentle there (pixels above twice paper white by day / night: 0.43 / 0.52 % at 0.20.0, 0.01 / 0.01 with its
Highlights Normal); the owner's next Machine run judges it. v2 also found that two runs of one build can produce one of
two pictures in the screen-space reflections, as 0.20.0 does; the renderer is looking into it. The Mac session's
`tools/check.sh` passes 59 of 59 on Apple Silicon at `ba4c30c4`, the automatic peak on its EDR path included.

### HDR phase 2

On `feature/0.21.0-hdr-phase2` (from master `ac9457a9`, 0.19.1 with docs; it merges after 0.20.0), from Be The Bullet
Hell v2's first Steam Machine run and v2's five decisions on the renderer's diagnosis (RFC 0017, "Phase 2 decisions"):
per-window highlight controls in heat units, a default shoulder twice as wide, opt-in highlight saturation, and the
automatic peak capped. SDR is untouched: every SDR frame is byte for byte 0.19.1's, no SDR shader changes a byte, and
there are no new pipelines, passes or waits. HDR with the new fields at 0 changes in exactly two ways, both decided by
v2 (see "Changed"). No struct changes size. Rust bindings: regenerate; see "Compatibility". Shaders: rebuild them (no
new names; 4 HDR variants change bytes). An independent review found nothing high or medium; its low findings are
fixed ("Review fixes").

#### Changed (HDR pictures for hosts that set nothing)
- **The default shoulder is 8 times the knee** (it was 4; `BTBH_GPU_HDR_DEFAULT_SHOULDER_SCALE`): with
  `highlight_shoulder` 0 every lifted pixel rises half as fast past the knee. The gain at a heat `m` above the knee
  `m_k` is `1 + (P - 1) t^2 / (1 + t^2)` with `t = (m - m_k) / (8 m_k)`. At P = 1000 / 203: PBR Neutral (knee 0.80)
  gains 1.13 at heat 2 (1.48 before), 1.79 at 4 (2.96), 3.65 at 10 (4.50), 4.77 at 32 (4.89); ACES (knee 0.476) 1.07
  at 1 (1.28), 2.81 at 4 (4.04), 4.70 at 16 (4.87). Pixels at or below the knee, and at P = 1 every pixel, are as
  before. `BTBH_GPU_HDR_SHOULDER=4` gives phase 1's curve back.
- **The automatic peak** (`peak_nits` 0) is the display's reported peak at most `BTBH_GPU_HDR_AUTO_PEAK_CAP_NITS`
  (1000); under Wine/Proton a report within 2 nits of 1499 (`BTBH_GPU_HDR_GAMESCOPE_FALLBACK_PEAK_NITS`: gamescope's
  value for an EDID that gives no peak, while the TV is told 799) gives `BTBH_GPU_HDR_WINE_FALLBACK_PEAK_NITS` (800),
  logged once a window. Before: the reported peak uncapped. So P changes only where a display reports more than 1000
  nits (now 1000), or under Wine reports 1499 (now 800; the owner's Machine: P 7.38 to 3.94 at paper 203). No report,
  or one at or below paper white, still gives 1000; a report between paper white and 1000 is used as before. On Apple,
  where SDL gives the EDR headroom and no peak in nits, the peak is the headroom times paper white, at most 1000
  (`peak_source` `edr`): P is what it was (the default was capped at the headroom), only `peak_nits` and the source now
  say what is used (below, "The Mac check").
- Nothing else in an HDR frame changes: with the shoulder at 4 again (`BTBH_GPU_HDR_SHOULDER=4`) and the same peak,
  0.21.0's HDR frames at saturation 0 equal master's byte for byte. Checked on the HDR smoke's scene in simulated HDR10
  (the RGBA16F frame read back, heat in alpha), nine looks at P = 1 and 1000 / 203: ACES; PBR Neutral with the LUT;
  with the LUT, CAS and tilt-shift; tilt-shift; SMAA; FXAA; FSR 1; bloom with the LUT; Reinhard with the LUT. With the
  new default shoulder the P = 1 frames are still equal and the lifted pixels of the others differ, as above.

#### Added
- **Highlight controls** (`BTBH_GPU_HAS_HDR_HIGHLIGHT_CONTROLS`) in `BTBHGPUWindowHDRSettings`' reserved words, in heat
  units (the scene's exposed largest channel, `bloom_threshold`'s units); 0.17.0 to 0.20.x refuse them unless 0:
  - `highlight_knee` (offset 12): where highlights start to rise. 0: the tone mapper's own (0.80 PBR Neutral, 0.476
    ACES). Clamped to 0.05..1000.
  - `highlight_shoulder` (16): tau, the heat past the knee where the lift reaches half. 0: 8 times the knee in use.
    Clamped to 0.05..10000.
  - `highlight_saturation` (20): 0..1 (above 1 is 1). See below.
  - `reserved` is `[2]` (24). Refused, with message "Highlight controls must be finite and not below 0": NaN, infinity,
    below 0. A change takes effect like a nits change: the next frame, latched with P, no switch, no wait, a new serial,
    no `hdr_changed`.
  - `BTBH_GPU_HDR_KNEE` and `BTBH_GPU_HDR_SHOULDER` still win (the knee as a curve output, the shoulder as a multiple of
    the knee), and the new **`BTBH_GPU_HDR_HSAT=<s>`** (0..1) wins over the saturation; each sets the new
    **`BTBH_GPU_HDR_OVERRIDE_TONE`** (bit 3; the line's `overrides=` lists `tone`).
- **Highlight saturation** ("method A", opt-in): a lifted pixel's colour moves toward the scene's own hue and
  saturation by `w = sigma t^2 / (1 + t^2)` on the gain's own `t`, at the brightness phase 1 gives it: the SDR light's
  unit-luminance colour blended with the hue-kept scene colour (`x / max(x)`, the host's saturation applied), times
  the gain; a colour past the peak gives up saturation at the same luminance to fit under P (desaturate-to-fit), so the
  hottest cores still go white. At the knee and at sigma 0 it is phase 1 exactly (its code path), and C1 at the knee.
  Without a LUT it runs in the output pass and tilt-shift's; with one (PBR Neutral or ACES) the LUT pass blends,
  grading the scene's colour by a second table sample, and writes the blend (it can pass 1 in RGBA16F) for the output
  pass, which applies the gain and the fit. Reinhard's LUT input is the scene, so with Reinhard the output pass blends.
  At P = 1 with saturation above 0 highlights still take the scene's colour, under paper white. A hue-kept colour of
  luminance under 0.01 (a LUT that grades it to near black) fades the blend's weight out, so the highlight keeps its
  SDR colour; with the LUT, CAS-HDR caps a channel at 1, or within its five taps' range where a tap passes 1 (both
  below).
- **The state reports what is in use** in what were its reserved words: `peak_source` (byte 78, a new
  **`BTBHGPUHDRPeakSource`**: `SETTING`, `REPORTED`, `DEFAULT`, `WINE_FALLBACK`, `EDR`; `change_reserved` is `[1]` at
  79),
  `highlight_knee` (80), `highlight_shoulder` (84), `highlight_saturation` (88); `reserved` is `[1]` (92). A knee from
  the tone mapper is the one for the window's latest scene present's tone mapper (0 before any, as is a default
  shoulder); these follow the scene at once, without a new serial (the serial's one exception, which the header names).
- **The HDR line** gains `peak_source=` after `peak=`, and `knee= tau= hsat=` after `P=` (`auto` for a knee or
  shoulder waiting for a scene's tone mapper), before `metadata=`. **`BTBH_GPU_HDR_DESCRIBE_CAPACITY` is 1024** (it was
  512): with the new fields the Machine's line is about 515 characters, which 512 would cut at `fallback=`.
- **Match SDR** needs no API: `peak_nits` = `paper_white_nits` gives P = 1 exactly (with `highlight_saturation` 0, the
  SDR picture at paper white); the header says so.
- **Tests:** `btbh_gpu_hdr_test` checks the knee and shoulder resolution, the automatic peak, and method A against the
  diagnosis's numpy reference (configs E, G and H in nits; method A's fire, neon and laser table at heats 2, 4 and 10
  in nits per channel; within 0.5 nits); `btbh_gpu_hdr_smoke` the controls' round trip, clamps and refusals, the switches
  winning on the GPU, the GPU's saturation against the CPU reference with a host knee and shoulder, with and without a
  LUT and through tilt-shift's focus band, saturation 0 as phase 1's lift, a change during a frame, the automatic
  peak with a simulated Wine display reporting 1499, and the toggle with the LUT, CAS, tilt-shift and saturation (no
  pipeline made after the first round). The views bench takes `BTBH_VIEWS_BENCH_LUT=1` (an identity table) and
  `BTBH_VIEWS_BENCH_HDR_SATURATION=<s>`.
- **The Steam Machine procedure** (`docs/handoff/v2-hdr-steam-machine-test.md`) is the diagnosis's capture procedure for
  the next run: the setup, mid-tones at P = 1, paper white, highlights (peak, knee, shoulder, saturation), dimming and
  the TV's tone mapping, its SDR gamut, frame data, logs.

#### Shaders
- No new files. `production_post_hdr.frag`, `production_tilt_shift_hdr.frag`, `production_lut_hdr.frag` and
  `production_cas_hdr.frag` change bytes (SPIR-V, MSL); the LUT and CAS passes' blocks declare the HDR tail. Against
  master's build every other file is byte for byte the same (105 shaders; every SDR shader,
  `production_upscale_fsr_rcas_hdr.frag`, the encode and the fold), but for the three FSR 3 compute shaders' MSL whose atomic buffer index SPIRV-Cross numbers
  differently on every build (their SPIR-V is unchanged).

#### Review fixes
An independent review of the first build (`ac9457a9..d48f1330`) found nothing high or medium, and a delta review of
its fixes (`d48f1330..889efd5c`) low items only. Their findings, fixed on the branch:
- **CAS-HDR's limiter reads green alone** (L1, and the delta review's D1): with the LUT and saturation above 0 the
  output pass takes every pixel past the knee unclamped, and a blended highlight whose red or blue passes 1 while green
  stays under it was sharpened at full strength. CAS-HDR now caps each channel at `max(highest tap, 1)` (`saturate`'s
  old clip where the taps are at or under 1, so the picture doesn't jump as saturation leaves 0) and keeps the result
  within the five taps' own range where a tap passes 1; only with the LUT, PBR Neutral or ACES and saturation above
  0. On the smoke's case (the LUT, CAS at 0.8, saturation 1; the GPU within 0.0049 of a CPU CAS-HDR over 14,852
  pixels), CAS changes a lifted pixel's luminance by 1.58 % on average in phase 1, 2.72 % unclamped and 0.20 % now; 83,
  215 and 9 of 2,010 lifted pixels by more than 10 %; at worst +25.6 %, +97.6 % and +24.9 %. With CAS at 0.35,
  saturation 0.001 equals saturation 0 within 0.002 in the encoding (the review's orange edge: red 1.018 at saturation
  0, 1.232 at 0.001 before the cap). Saturation 0 reads back byte for byte as before.
- **A LUT that grades the hue-kept colour to near black dimmed the highlight** (L2): the blend's weight is now scaled
  by `saturate(Y(c) / 0.01)` on the GPU and the CPU. Without a LUT `Y(c)` is at least 0.0722 (pure blue): no change;
  a LUT's ordinary dark blues keep their weight too (the first fix's floor of 0.05 faded them: the delta review's D2).
- **The knee and tau in use change without a new serial** (L3): the header says so, and they now follow a new tone
  mapper as soon as the present returns (the line stops reading `auto` after the first present, not only after the
  next refill).
- **The tone mapper is recorded by the three public window presents** after they succeed, not by the frame's
  recording (N1, ahead of RFC 0015's frame thread).
- **`BTBH_GPU_HDR_HSAT`** (N2) for the Machine's saturation steps before v2 wires `highlight_saturation`; a value
  that isn't a number filling it is ignored (the delta review's D3).

#### The Mac check
The candidate's macOS run (macOS 27.2.1, M4 Pro, an LG ULTRAGEAR+ with HDR on) passed 58 of 59: `btbh_gpu_hdr_smoke`'s
automatic peak expected a reported peak, and on Apple there is none in nits (the renderer zeroes the peak there, the
nits being ratios; SDL reports the EDR headroom).
- **Apple's automatic peak** is the EDR headroom times paper white, at most 1000, **`BTBH_GPU_HDR_PEAK_EDR`** (4,
  `peak_source=edr`): `display_peak_nits` stays 0. The headroom moves with the display's brightness; the peak follows it
  whenever the renderer asks SDL again (AUTO's once-a-second re-check among them), from the next frame. SDL 3.4.2
  refreshes the value on macOS's screen-parameter notifications.
- **The smoke no longer depends on the host's display:** the simulated display has its own luminance model and reported
  peak, so the absolute rules and the Apple one are checked on every platform; the plain window's check follows its real
  display.
- **Re-checked on Windows** (RTX 3070 Ti): `check.ps1` 59/59 (110 shaders), the Swift suite 306 (2 skipped), identity
  421 images a mode in the ten runs (four modes, the same through `present_views`, plain and verify with the cost log)
  with 0 px different and 0 run-verify mismatches, the views smoke in four modes; no shader changes a byte (but the
  three FSR 3 compute shaders' MSL, which vary on every build); the HDR tests under clang `-Werror` with `__APPLE__`.

#### Compatibility
- No struct changes size: `BTBHGPUWindowHDRSettings` stays 32 bytes, `BTBHGPUWindowHDRState` 224 (static asserts).
- Rust bindings: `BTBHGPUWindowHDRSettings.reserved` is `[u32; 2]` (was 5) after the three floats;
  `BTBHGPUWindowHDRState.change_reserved` is `[u8; 1]` (was 2) after `peak_source: u8`, and `reserved` `[u32; 1]` (was
  4) after the three floats. A host built against 0.20.x's header sees non-zero values in those bytes. A host that
  leaves the settings uninitialised now sends garbage controls (or is refused): zero the struct.
  `BTBH_GPU_HDR_DESCRIBE_CAPACITY` is 1024: a buffer sized from the constant follows; one hard-coded at 512 gets the
  line cut.

#### Measured
The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on `feature/0.21.0-hdr-phase2` with the review's fixes: `check.ps1`
55/55 (105 shaders), the Swift suite 306 tests (2 skipped, 0 failures), and identity against 0.16.0's build in four
modes (plain, shared meshes, no runs, runs verified): 421 images a mode, 0 px different, 0 run-verify mismatches; the
same through `present_views` with one view, and in plain and verify with the cost log and its pass frames (1,425 and
1,421 `BTBH_GPU_COST` lines; the SDF smoke's count follows timing); the views smoke passes in the four modes.
`btbh_gpu_hdr_smoke`: method A on the GPU within 0.1 % of the CPU reference (saturation 1 and 0.6, with and without the
LUT) over 9,350 pixels of known colour, tilt-shift's focus band equal to the output pass's, saturation 0 within 0.12 %
(0.14 % with the LUT) of the CPU gain, nothing at or below the knee moved, the encode within 0.53 of a 10-bit code; the
review's CAS case and colour floor as above.

The cost at 4K High, re-measured with the review's fixes (the views bench's city at 3840 x 2160 with FSR 3 at scale 1,
ACES at exposure 1, CAS off, its window shown so that the canvas and the encode run, HDR10 simulated; under the
machine's perf lock, 06:38 to 06:41, the GPU idle and no other build, test or game running before and after, Be The
Bullet Hell v2's CPU-only background jobs running; six runs a configuration interleaved, 456 frames each; GPU by the
cost log, medians with the 10th and 90th percentiles):
- SDR 11.044 ms (10.926-11.231); HDR, saturation 0: 11.360 (11.224-11.581), +0.32 ms (0.17.0 measured +0.28;
  `post` +0.06, `ui` +0.26).
- **Saturation 1 without a LUT:** 11.380 (11.281-11.586): +0.02 ms over saturation 0 (`post` 3.584 to 3.617).
- **With the LUT** (an identity table): saturation 0 11.526 (11.409-11.757), the LUT pass itself +0.17 over no LUT;
  **saturation 1** 11.647 (11.558-11.793): +0.12 ms over saturation 0 (`post` 3.749 to 3.870: the second table
  sample and the blend in the LUT pass, the fit in the output pass, on the pixels past the knee).
- So highlight saturation costs 0.02-0.12 ms at 4K here, about 1 %, and nothing at saturation 0 (the frames are
  phase 1's code path). The share of pixels past the knee drives it; v2's knee at its bloom threshold lifts fewer. The
  first build's run (05:45 to 05:49, which began seconds into another agent's identity run) gave +0.05 and +0.10.
- **CAS-HDR's cap and clamp** (the delta review's D4; with the delta's fixes, 07:20 to 07:23 under the lock, the GPU
  idle and no other build, test or game running, v2's CPU-only jobs at full CPU load; the LUT on, six runs each): CAS
  at 0.35 costs 0.21 ms at saturation 0 (11.503 to 11.708 ms); saturation 1 adds 0.15 ms without CAS (11.649) and
  0.11 ms with it (11.813, `post` 3.932 to 4.049). The cap and clamp, which run only at saturation above 0, add
  nothing measurable (-0.04 ms, within the runs' spread).

### v2's asks after 0.20.0

On `feature/0.21.0-small` (from master `93fd744c`, v0.20.0): four small items Be The Bullet Hell v2 asked for after it
adopted 0.20.0. A game that uses none of them draws every frame byte for byte as 0.20.0, with no new pipeline,
allocation or wait. No struct changes size and no shader changes.

#### The depth prepass's prewarms (RFC 0016)

- **A prewarm drops the bit where the prepass can't draw the batch** (`BTBH_GPU_SCENE_HAS_PREWARM_DROPS_PREPASS`).
  `btbh_gpu_window_scene_prewarm`, `_prewarm_views`, `_prewarm_render_to_target` and its `_view` form no longer refuse
  a batch with `BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS` that the transparent or refraction pass draws, that isn't
  `LESS`, that has a stencil, an `alpha_cutoff`, `dug_by`, the DISSOLVE or SHATTER surface, or is skinned: they prewarm
  it as without the bit, so a template may keep the bit on every kind. **The presents still refuse it**, naming the
  batch (RFC 0016's decision 5). The asymmetry is on purpose: a present draws what it is given and fails loudly on a
  batch it can't prepass; a prewarm only makes pipelines, and the only present that can draw such a batch draws it
  unflagged. The prewarm works on a copy of the batches with those bits cleared, made only when there is such a batch.
- **Both variants from one template:** `BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS` in the new
  `BTBHGPUScenePost.prewarm_flags` (`BTBH_GPU_SCENE_HAS_PREWARM_FLAGS`), a flag set once on the prewarm call (v2's
  choice). For every flagged batch the prepass can draw, the prewarm then makes the pipelines it draws with unflagged
  (its `LESS` opaque ones, plain and covered as it takes them) beside the depth-only one and the `LESS_EQUAL` ones
  without depth writes, so a frame that draws the kind with the bit, without it or both makes nothing.
  `prewarm_created_count` counts the extra pipelines. In the prepass smoke's kit the flag adds exactly what a prewarm of
  the unflagged scene adds after the flagged one.
  - **The field** is the byte that was `temporal_reserved[0]` (right after `temporal_reset`), the way `opaque_sort` and
    `flags` came: the post keeps its 432 bytes and every other field its place; `temporal_reserved` is now 2 bytes (a
    host that zeroes the struct changes nothing; one that names `temporal_reserved` writes 2 zeros instead of 3).
  - **Prewarms only:** the presents and renders into targets ignore the byte, so one post serves both. A prewarm with
    a bit it doesn't know (bit 1 up) fails with `BTBH_GPU_INVALID_ARGUMENT` naming the field. A renderer before 0.21.0
    ignores the byte.
  - **Zero it:** a host must pass `prewarm_flags`, the old `temporal_reserved[0]`, as 0 to a prewarm unless it means a
    flag. 0.20.0 never read that byte, so a host that fills the post field by field without zeroing it could leave
    anything there unnoticed; now a nonzero value refuses the prewarm (bits 1-7) or makes extra pipelines (bit 0).
    Presents are unaffected. The Swift layer and every known host zero the struct.
- **The tests** (`btbh_gpu_scene_prepass_smoke`): the refusals' prewarms now pass while their presents fail; a prewarm
  with the bit on every batch the prepass can't draw makes no prepass pipeline for them (a prewarm of the unflagged
  scene after it makes nothing, nor does its present or render); one prewarm with the flag covers presents and renders
  of the flagged scene, the unflagged one and one drawing the walls both ways; an unknown prewarm bit is refused; a
  present with every prewarm bit set is the frame without, to the byte. `btbh_gpu_scene_order_test` holds the byte's
  place.

#### The cost log: an `ssr` group in split frames

- **v2's report:** in split frames (`BTBH_GPU_COST_LOG=1`, `split=1`) the reflections hid inside the `ssao` group, so
  half-resolution SSR's passes (RFC 0021) and the full-resolution resolve couldn't be read apart from the occlusion.
  The grouping was the same in one view and with two; only the pass frames (`BTBH_GPU_COST_PASSES=1`) cut the `ssao`
  group into their `ao` and `ssr` steps.
- **Now** a split frame cuts its `ssao` piece where a pass frame's `ao` step ends and prints the reflections as
  `ssr_ms`, in one view and with two: the same passes as the pass frames' `ssr` step, so `ssr_ms` keeps the meaning v2's
  `tools/gpu_cost.py` uses (RFC 0021's decision 9). With full-resolution SSR that is the SSAO's resolve (which also lays
  the occlusion when the SSAO runs); with `BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION` the trace, the denoise and the
  upsample, with the SSAO's resolve before them where the SSAO runs it. Printed only on frames that drew reflections,
  after `prepass_ms` (as the volumes' and the prepass's groups).
- **`ssao_ms` in split frames changes on frames with SSR:** it holds the occlusion's passes alone (the HBAO, or the SSAO
  and its denoise; the SSAO's resolve only with SSR off), and 0 with SSR and no occlusion. 0.20.0's `ssao_ms` is the
  new `ssao_ms + ssr_ms` (`tools/frame_bench_summary.py --group ssao+ssr`). Frames without SSR print what they printed.
- **One more piece, mostly:** a split frame with both the occlusion and the reflections is now cut once more where the
  occlusion didn't already have its own piece, so its `gpu_ms` (the sum of its pieces) carries one more submission
  floor (about 0.07 ms on this PC), as the prepass's piece did in 0.20.0. KEEP_HBAO's contact HBAO, laid before the
  cascades, always had its own piece: there only the resolve's piece moves from `ssao` to `ssr`.
- **Unchanged:** the pass frames' lines (they cut the same pieces as before), the whole frames, and every frame without
  the cost log (the splits do nothing). The cost-log smoke (`btbh_gpu_scene_prepass_smoke_cost_log`) checks `ssr_ms`
  beside `ssao_ms` on every split line with SSR (with the SSAO at full and half resolution, in one view and two; with
  the contact HBAO at full and half resolution; with KEEP_HBAO's contact HBAO under the additive cascades) and none
  without.

#### RFC 0016's platform check, rewritten to v2's procedure

"Phase 1 as built", item 12 (the RADV hole and erosion check) no longer diffs FSR 3 captures: v2 found FSR 3's 4K
frames aren't deterministic run to run, even with `BTBH_FSR3_JITTER=off`, lockstep and one seed. v2's Machine
checklist, now the RFC's: SMAA at render scale 1 (byte-exact run to run); a control launch (the same frame twice with
`BTBH_DEBUG_PREPASS` unset, which must be identical); then `BTBH_DEBUG_PREPASS=1` (holes: magenta inside the city);
then `=2` against the control's frame (erosion: any differing pixel). The header's erosion-finder text says the same.

#### `tools/check.sh` on macOS: one deployment target

The macOS configure passes `-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0` (Linux passes nothing new). SDL_shadercross sets 11.0
in its own directory, while SDL3-static, assimp, the core and the tests took the compiler's newer default, so linking
the vendored `libSDL3.a` gave about 200 "built for newer macOS version than being linked" notes. SDL's and assimp's
CMake (pulled in with `add_subdirectory`) take the variable as given; the metallib step doesn't read it, so the shaders'
bytes don't change. 11.0 matches SDL_shadercross's own setting, to quiet the linker; it isn't the runtime floor, which
stays macOS 12, since the metallibs are compiled with `-std=macos-metal2.4` (as before). Not run here (no Mac): the Mac
session's next `check.sh` confirms it.

#### Checks

On this PC (Windows, Vulkan, RTX 3070 Ti), at `3dec69a6` (and `check.ps1` again after the independent review's fixes,
which changed a core comment, the prepass smoke and the docs): `check.ps1` 59/59; the Swift suite 306 tests (2
skipped, 0 failures); identity against 0.16.0's build in four modes (plain, shared meshes, no runs, runs verified), the
same four through `present_views`, and plain and verified with the cost log and its pass frames on: 421 images each, 0
px different, 0 run-verify mismatches; the views smoke passes in the four modes. Shader bytes: the shader sources and
their build rules are 0.20.0's to the byte, and the 333 files match another 0.20.0-based build's but the three FSR 3
`.msl` files that change on every build (and `production_ssr_trace.frag`'s two, which that build had edited). clang 19 (the Swift toolchain's) with `-Wall -Wextra -Werror`, natively and with `__APPLE__`: the touched tests
clean.

## [0.20.0] — 2026-11-29

0.20.0: three opt-in features from Be The Bullet Hell v2's order of renderer work, and the Mac's fixes.
**Half-resolution SSR** (RFC 0021, `BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION`): the reflections traced from one pixel of
each 2 x 2 block, evened out and taken up by depth and normal, 45 % off the reflections at 4K High on the bench. **The
depth prepass** (RFC 0016, `BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS`): flagged batches draw their depth first, each
view in turn, and the opaque pass then draws them at `LESS_EQUAL` without depth writes, with a hole finder and an
erosion finder (`BTBH_DEBUG_PREPASS=1`, `=2`) and `draw_call_count` in the report. **The global medium's own cap**
(`BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL`): `maximum_opacity` caps only the global and height fog, as the
composite's `fog_maximum_opacity` does. **The Mac's check** of 0.19.1 on Apple Silicon: a light factor that is NaN gave
full glow under Metal's fast math (now cleaned on its bits in the vertex shaders), and the tests' own Metal
expectations. A game that sets none of the new flags draws every frame byte for byte as 0.19.1 on Vulkan. Shaders:
rebuild them. 110 are built (0.19.1's 105, 28 of them changing bytes, and 5 new ones a game adds to its list).

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 59/59, the Swift suite 306 tests
(2 skipped, 0 failures), and identity against 0.16.0's build in four modes (plain, shared meshes, no runs, runs
verified): 421 images a mode, 0 px different, 0 run-verify mismatches, the same through `present_views` with one view
and with the cost log and its pass frames on; the views smoke passes in the four modes. On the Mac (macOS 27.2.1, M4
Pro): `tools/check.sh` 59/59, the prepass's post chains equal to their `LESS_EQUAL` reference byte for byte under Metal.
Each feature had an independent review and a delta review of its fixes: half-resolution SSR's five low findings, the
prepass's run-key breaks, negative alpha and (with depth writes off) erosion, and the haze cap's medium finding (haze
dimmed by haze a field hides, now scaled by `A_cap / A`) were fixed before the candidate.

Be The Bullet Hell v2's test of the candidate (`87aafdf6`; `53ce407a` changes no shader byte; Windows, Vulkan, RTX 3070
Ti, under the perf lock) passed, and v2 adopts it. With everything off its frames equal 0.19.1's: no pipeline after
frame 1, its pixel scenes equal below 4K and within its noise at 4K, a 0.19.1 replay plays the same, 1427 tests, its UI
tour and text check pass; with its new settings on, still no pipeline after frame 1 at High by day and night or on the
Deck preset. The depth prepass, on its kit's chunk draws, landmarks and set pieces, changes the GPU frame by -0.67 /
-0.12 / -0.23 ms at 4K High (boss fight, stage-3 fight, title), -1.62 / -0.48 / -0.63 at 4K render scale 1, -0.74 /
-0.30 / -0.26 at 4K Medium, -0.30 / +0.03 at 1080p High and about 0 on the Deck preset, so v2 turns it on for High and
Medium and off for Low and the Deck; its x-ray and outlines are unchanged, a few hundred same-depth pixels differ, and
on this PC the hole finder shows no magenta and the erosion frame equals the normal one (the RADV captures wait on the
owner's next Machine session, with SMAA at render scale 1: FSR 3's 4K frames aren't deterministic run to run).
Half-resolution SSR saves 17 % of the reflections in v2's scenes at 4K High (0.509 to 0.422 ms) and leaves still
streets, glass and the flood water as at full resolution, but red and gold blocks sparkle in wet ground under the
kaiju's effects, so v2's Reflections Auto stays Full everywhere and v2 asks for RFC 0021's temporal filter (phase 2).
The global haze cap works as specified; a full lit share stays brighter than the composite's fog by day and darker at
night, so v2 keeps it at 0.4. The Mac session's `tools/check.sh` passes 59 of 59 on Apple Silicon at `53ce407a`.

### Half-resolution SSR (RFC 0021)

On `feature/0.20.0-half-res-ssr` (from `release/0.19.1`, with RFC 0021 accepted), asked for by Be The Bullet Hell v2.
Opt-in: a frame without the new post flag runs the passes and pipelines it ran and draws the same image, to the byte;
no struct changes size (the flag is bit 4 of `BTBHGPUScenePost.flags`). Rust bindings: regenerate for the new constant
and macro, and take the three new shaders from `CMakeLists.txt`'s list.

#### Added
- **`BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION`** (post bit 4, `BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION`): the screen-space
  reflections traced at half the render size each way, in three passes of their own instead of the SSAO's resolve:
  - the trace (`production_ssr_trace.frag`) into an RGBA16F target of ceil(W / 2) x ceil(H / 2): one ray for each
    2 x 2 block, from the first of its pixels that passes today's gate in the fixed order top left, bottom right, top
    right, bottom left (the same every frame), one of the block's class first (its averaged, snapped normal: the
    ground or a wall), and never one whose class the block's doesn't match at all (a glass pixel in a block of rough
    paving: the street would take what the glass reflects); today's march, hit test, `SSR_FACING_HITS`, blur and the
    ray's fades (the screen's edge, the march's end, 0.16.1's fade by the line between views) against the
    full-resolution depth;
  - the denoise (`production_ssr_denoise.frag`) at that size: each traced texel takes the 3 x 3 round it under a
    tent, weighted by depth (2 %) and class;
  - the upsample (`production_ssr_upsample.frag`) drawn over the opaque scene with the HBAO resolve's blend: each pixel
    that passes its own gate takes the four texels round it, weighted bilinearly, by the depth where its own surface's
    plane meets the camera's ray through each texel's centre (within 0.4 % of the depth plus 0.02, a tent; under an
    orthographic view the depth is the distance from the near plane) and by class (the ground, walls and ceilings keep
    apart where their planes meet, and two walls whose headings part by 75 degrees or more, as at a building's corner),
    with its own Fresnel, intensity and roughness fade. A pixel that no texel matches takes no reflection (nothing
    bleeds across a silhouette). The half-size targets are read through a point sampler at texel centres, and a texel
    counts as traced only where its depth mark is a finite negative, tested on its bits, so a NaN or an infinity reads
    as untraced on every backend whatever its fast math assumes.
  - The three are `production_ssao_resolve.frag.hlsl` with `BTBH_SSR_PASS` 1, 2 and 3; the resolve's own compiled
    bytes are unchanged.
- With the SSAO (`ssao_enabled` 1, or the cascades' contact AO) the resolve still runs, laying the occlusion with no
  march, and the reflections are added over its result; otherwise it doesn't run. Scene views: each view traces and
  takes up its own half (no colour or depth read crosses the line; 0.16.1's fade stays; the pixels within 3/8 of a
  render pixel of the line take none: both views draw those within 1/4, and the blend would add them up). Renders into
  targets and target views take it at their render size. The cost log's pass frames time the three passes in `ssr_ms`
  (with that resolve where it runs), and the `ssao` group holds them. Nothing reactive for FSR 3.
- **The prewarm** (`_prewarm`, `_prewarm_views`, `_prewarm_render_to_target` and its `_view` form) with the flag and SSR
  in its post also makes the three pipelines (their clipped forms for views) and the two half-size targets (14.7 MB
  at a 2560 x 1440 render, 2.3 MB at 960 x 600) and a point sampler; the lazy creation log names them as the prewarm's.
  Without the flag nothing of it is ever made; once made, it is kept while frames run without the flag (as the HBAO's
  targets and the volumes' grids are, so that a prewarm's or a switch back comes without a hitch).
- **Refusals:** a frame with the flag and SSR, or such a prewarm, without one of the three shaders beside the post
  fragment shader fails with `BTBH_GPU_INVALID_ARGUMENT` naming the file (one view and views). A renderer before 0.20.0
  refuses the flag (an unknown bit).
- **`btbh_gpu_scene_ssr_half_smoke`** (in `check.ps1`), and `BTBH_SMOKE_SSR_HALF=1` for the smokes' presents (the flag
  on every present with SSR off, which must draw byte for byte as without it).
- **The frame bench** gains RFC 0021's options: `+ssr` (v2's reflections), `+floor`, `+half` (the flag), `+glass`,
  `+wet`, `+smooth`, `+split`; the presets `native4k` and `1440p`; and in the build tree `BTBH_FRAME_BENCH_DUMP=<dir>`
  (each window's last two frames, for FSR 3's frame-to-frame change).

#### Changed
- The flags smoke's unknown post bit moves from bit 4 (now this flag) to bit 5. `tools/check.sh`'s
  `SKIP_GPU_TESTS=1` list gains the HDR, distortion, cover, volumes and SSR half smokes (the first four were missing
  since 0.17.0-0.19.0).
- Where RFC 0021's text departs from what was built (the plane-depth test, the class weight on block-averaged
  normals, the fade where no texel matches, the "nothing traced" mark), see its "Phase 1 as built".

#### Known
- **Not run on Metal:** the shaders build to MSL (the trace gathers the depth target as a `texture2d<float>`, as the
  resolve samples it); the Mac session's `check.sh` and smoke are to run them.
- **FSR 3's shimmer** on a still frame is above full resolution's, as RFC 0021 measured: v2 judges it by eye (decision
  5); the temporal filter is phase 2.
- **Holes:** a reflecting pixel that no texel matches takes none: about 0.3 % of the strongly reflecting pixels on the
  smoke's street (glass; none on wet paving, water or ice), 1.8 % on the frame bench at 4K High and 7.6 % at the Deck
  preset, whose walls carry a normal map of random noise that turns each texel's class at random (1.7 % and 6.9 %
  before the review's fixes: the walls' heading term and the trace's class rule cost the rest).
- **Thin reflected things** (poles, railings) are found by a quarter of the rays and may break up (decision 10).
- **Creases under 60 degrees** between two glossy walls (and a gentle ramp against the street) aren't parted by class
  (60-75 degrees in part): their planes meet along the crease, so a pixel or two by it may take the other face's
  reflection. At any corner, a 2 x 2 block straddling it averages to a heading between the two faces, which matches
  both, so the second face may take the first face's reflection in a column a pixel wide (about half the time, by where
  the corner falls in the blocks); a fix needs four normal reads a block, which cost the passes 6 % when they kept the
  class to a view's half. A strong normal map can turn a pixel's own heading 75 degrees from its block's, and the pixel
  may then take no reflection (its own class matches no texel).
- **Beyond 60,000 render units** a glossy surface takes no reflection: the stored depth is clamped to 6e4 (the half
  floats' range), so a farther pixel matches no texel.
- **Classes by the line between views, at the background and at a target view's rect:** a block's class is one
  bilinear read of its four pixels' normals, so a block across the line between views averages in the other view's
  (holes or odd weights in a column a pixel or two wide by the line, inside 0.16.1's fade; none on v2's split down the
  middle, along pixel edges), and one at the background's edge or a target view's rect corner the background's or the
  cleared outside's. Keeping the read to the view's half cost the passes 6 % at 4K High in frames of one view too (a
  shader of the views' own could do it for free).
- **Orthographic views:** the depth weights take the distance from the near plane, but the march's thickness test
  (the full-resolution reflections' too) assumes a perspective, so behind-hits pass as hits there.
- `ssao_resolved_texture` is still made with the scene's targets though a frame with the flag and no SSAO doesn't
  write it (phase 2 can skip it: 29.5 MB at a 2560 x 1440 render).

#### Measured
On `feature/0.20.0-half-res-ssr` (Windows, Vulkan, RTX 3070 Ti):
- **Checks** (on the review fixes' tree too): `check.ps1` 56/56 (the 55 and `btbh_gpu_scene_ssr_half_smoke`; 108
  shaders, SPIR-V and MSL) and the Swift suite 306 tests (2 skipped, 0 failures).
- **Shader bytes:** against 0.19.1's build (`20a5aec3`), the 105 shaders built before compile to the same SPIR-V, MSL
  and reflection JSON (the resolve's included), but for FSR 3's MSL files whose bytes differ from build to build (two
  or all three); the three new ones are added.
- **Identity** against 0.19.1's images in the four modes (plain, shared meshes, no runs, run verify): 421 images a
  mode, 0 px different, 0 run-verify mismatches; the same through `present_views` with one view; plain and verify with
  the cost log and its pass frames (54 frame lines and 8 pass frames each, as before); plain and verify with
  `BTBH_SMOKE_SSR_HALF=1` (the flag on every present with SSR off). The views smoke passes in the four modes, and so
  do the HDR, distortion, cover and volumes smokes.
- **The smoke:** the flag with SSR off is the frame without it, to the byte (one view, two views, HBAO, SSAO, FSR 3),
  and makes no target; with nothing glossy enough the frame is the full-resolution one, to the byte. Against the
  full-resolution reference (512 x 512): 99.7 % of the floor's reflecting pixels within 8 levels (median 2, 99th
  percentile 5), its 4 x 4 blocks 1.84 levels off on average, the term's sum 1.006 of the reference's; 0 of 15,250 rough
  pixels take a reflection, the glossy cells' 1,681 edge pixels 99.8 % within 8 levels; the one-pixel line's 106
  reflecting pixels all reflect; at the wall's foot no pixel takes the other surface's colour (0 of 1,008 and 0 of
  1,005; the floor keeps 99 % of the reference's red, the wall 98 % of its blue); at the storefront (rough paving at the
  glossy wall's foot) none of the glossy floor's first 1,080 pixels past it takes the glass's colour (149 with the first
  build's trace rule); under an orthographic camera the floor by the glossy box errs by 1.92 levels against 2.05
  elsewhere (5.53 against 2.09 with view depths); the split line, upright through pixel centres and at 30 degrees: 0
  pixels take the other view's colour. The street: wet paving, water, still ice and glass 0.99-1.01 of the reference's
  brightness, 4 x 4 blocks 1.0-2.3 levels off, holes 0-0.25 %; the ice's cracks 98 % at 3 levels or less where the
  reference has none. FSR 3 at 4K High (still, 10 pairs of frames): no SSR / today / the flag 0.02 / 0.05 / 0.15 % of
  the reflecting pixels change by more than 8 levels, mean 0.13 / 0.19 / 0.19; finite targets through a pan; the
  reactive mask unchanged.
- **The cost** (the frame bench, 40 rounds of 8 frames, four windows interleaved, under the perf lock with no game
  running; the `ssr` step's median, today against the flag):

  | ms | One view | Split | Rain, one view |
  | --- | --- | --- | --- |
  | 4K High (2560 x 1440, FSR 3 to 4K) | 0.885 to **0.499** (-44 %) | 0.779 to 0.469 (-40 %) | 1.056 to 0.703 (-33 %) |
  | Native 4K (FSR 3 at scale 1) | 1.938 to **1.025** (-47 %) | 1.722 to 0.963 (-44 %) | 2.380 to 1.367 (-43 %) * |
  | 1440p (native, SMAA) | 0.811 to 0.481 (-41 %) | 0.771 to 0.463 (-40 %) | |
  | Deck preset (960 x 600, FSR 1) | 0.157 to 0.117 (-25 %) | 0.153 to 0.114 (-25 %) | 0.211 to 0.146 (-31 %) |

  (* matte walls in the rain.)

  The frame moves by as much (paired: +0.883 to +0.486 ms over no SSR at 4K High). RFC 0021's phase 1 estimate was
  0.498 at 4K High and 1.023 at native 4K. See its "Phase 1 as built", 11. That was the first build; after the
  review's fixes (re-measured at 4K High and the Deck preset with the first build's passes in the same run, five windows
  interleaved, the GPU idle and no other build or test running): 4K High 0.877 to **0.478** (-45 %; the first build's
  0.476), its split 0.754 to 0.463 (-39 %; 0.453), the Deck preset 0.167 to 0.121 (-28 %; 0.120), its split 0.160 to
  0.115 (-28 %; 0.116). The fixes cost nothing measurable; the other rows weren't re-measured. See "Phase 1 as built",
  13.
- **The look** (the bench's 4K High, matte walls in the rain, still): the reflection term after a 6 x 6 blur 2.7 levels
  off today's on average, 98 % of its brightness; FSR 3's frame-to-frame change over 8 levels 0.83 % of the reflecting
  pixels against 0.18 % today (one pair of frames; with the noisy walls 1.30 % against 0.22 %).

### The depth prepass (RFC 0016)

On `feature/0.20.0-depth-prepass` (from `release/0.19.1`, with RFC 0016's accepted branch). Opt-in per batch, asked for
by Be The Bullet Hell v2 for its building kit (RFC 0016's decisions of 2026-11-28, and v2's of 2026-11-29: depth writes
off for prepassed batches in phase 1). A frame with no flagged batch draws byte for byte as 0.19.1: no new pipeline,
allocation, pass or wait, no shader changed or added, the runs' keys as they were. No struct changes size: the scene
report's new count takes the padding after `persistent_batch_count` (offset 36; still 560 bytes on 64-bit, every other
field in place), the package telemetry's the padding before its first double. Rust bindings: `BTBHGPUSceneReport` gains
`draw_call_count: u32` between `persistent_batch_count` and `cpu_prepare_milliseconds` (the layout doesn't move); a
core before 0.20.0 leaves it 0 (it zeroes the report).

#### Added
- **`BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS`** (flags2 bit 4, `BTBH_GPU_SCENE_HAS_DEPTH_PREPASS`): the batch's depth
  is drawn first, in a depth-only render pass before the opaque pass ("BTBH Scene Depth Prepass"), and the opaque pass
  then draws the batch with depth `LESS_EQUAL` and depth writes off against that depth (which stays the prepass's), so
  that it shades a pixel only where it is in front.
  - **The pass:** after the shadow maps, the transmittance map and the volumes' grids, before the opaque pass; it
    clears the scene's depth and stencil (to 1 and 0, stored, cycled) and the opaque pass loads them. Each view in turn
    (its camera, clip, jitter and visibility; its opaque order when the opaque sort runs). Each flagged batch draws
    with its own static vertex shader (`production_model.vert`, `_detail_table`, `_lift`, `_detail_table_lift`), its
    cull mode, instances and height lift, through `production_shadow_fast.frag`, with the vertex block the opaque pass
    pushes for it (its material's fields and the instances' motion at 0, which move no vertex). One draw helper
    (`btbh_gpu_scene_prepass_draw`), where RFC 0011 phase 2's lists will draw their groups. A frame where no view lets
    a flagged batch in draws no prepass.
  - **The opaque pass** draws a flagged batch from a pipeline set of its own: its usual scene pipeline (the cover's
    variant or not, its vertex shader, the frame's shadows, cascades and targets, its cull mode) with `LESS_EQUAL` and
    no depth writes. `LESS_EQUAL` rather than `EQUAL`: the same picture, but a hole only where the opaque pass's depth
    came out farther than the prepass's (with `EQUAL` on either side), and the same exact-tie rule as with writes on.
    With writes off the scene shader's `discard` no longer keeps the depth test late.
  - **Its run key:** the vertex shader, the cull mode, the instance buffer, the lift (when it draws), the billboard mode
    and the surface variant with its time and parameters; a chunk's walls, glass and panes over one buffer continue one
    run whatever their materials. `BTBH_GPU_SCENE_RUNS=verify` checks it as the "prepass" pass.
  - **The other runs:** the bit is no part of the shared run key, so a flagged batch and an unflagged one otherwise the
    same continue one run in the shadow pass and the cascades' material source. The opaque pass parts them while the
    prepass runs (`btbh_gpu_scene_batch_continues_opaque_run`: the flagged one has its own pipeline and cut-off), and
    not with `BTBH_GPU_SCENE_PREPASS=0`, whose runs, telemetry and draws are a frame's without the bit.
  - **The picture is the same,** the final depth too (so SSAO, HBAO, SSR, the cascades, the volumes, the distance pass
    of the soft particles and the refraction, the distortion's composite, the fog and FSR 3), but at exact depth ties:
    there a flagged surface shows over one drawn before it (without the bit the first drawn shows). A coplanar
    `LESS_EQUAL` overlay drawn after a flagged surface still shows over it, a `LESS` copy drawn after it still doesn't.
    A stencil writer drawn before a flagged surface that hides it no longer writes where it is hidden (v2 draws its
    kaiju after its buildings: its mark is as before).
  - **No fragment of a flagged batch is discarded in the opaque pass** (one the prepass drew would leave its depth with
    no colour: a hole). The scene shader discards a fragment whose albedo alpha (texture x vertex x instance x
    `albedo_alpha`) is below `alpha_cutoff`, 0 for a flagged batch, so only a negative alpha could be; the opaque pass
    pushes a flagged batch's cut-off as -FLT_MAX (no shader change; finite, as Metal's fast math wants). A negative
    alpha then draws as alpha 0 does, where without the bit the fragment is discarded and what lies behind shows. Only
    an alpha of -inf (a host's -inf, or a vertex alpha times an instance alpha past -FLT_MAX) is still discarded.
    Nothing else in the scene shader discards a fragment of a batch that may be flagged: the cover's variants and still
    ice don't.
  - **Refused** (`BTBH_GPU_INVALID_ARGUMENT` from the present and the prewarms, naming the batch and
    "flags2 DEPTH_PREPASS"): a batch the transparent or refraction pass draws, `depth_compare` other than `LESS`, a
    stencil, `alpha_cutoff` above 0, `dug_by`, the `DISSOLVE` or `SHATTER` surface, an animated model
    (`animation_library` or `animation_pose`). The cover's bits, world details and tables, the lift, billboards and
    `KEEP_ORDER` may be flagged.
  - **Prewarm:** `btbh_gpu_window_scene_prewarm`, `_prewarm_views`, `_prewarm_render_to_target` and its `_view` form make
    a flagged batch's depth-only pipeline (at most 12: 4 vertex shaders x 3 cull modes; the lazy creation log names
    them `vs=production_model*.vert fs=production_shadow_fast.frag`) and, instead of its `LESS` opaque pipelines, its
    `LESS_EQUAL` ones without depth writes (at most 576 as settings vary; the log names them `depth=le`, an ordinary
    `LESS_EQUAL` one `depth=le+w`); a prewarmed frame makes nothing. v2's kit in the smoke: 6 and 7.
  - **`BTBH_GPU_SCENE_PREPASS=0`** (read once a present or prewarm; v2's A/B without a rebuild): the bit is checked, then
    ignored, and every batch draws byte for byte as without it.
  - **`BTBH_DEBUG_PREPASS=1`,** the hole finder (read once a present; for a platform's captures, v2's on RADV): a frame
    that draws a prepass starts its scene colour magenta instead of its clear colour. A pixel the prepass covered and
    the opaque pass didn't shade keeps it (nothing behind the prepass's depth can draw there); so does a pixel nothing
    covers at all (the sky past the ground's edge). Everything else draws as without it.
  - **`BTBH_DEBUG_PREPASS=2`,** the erosion finder: the opaque pass draws flagged batches with depth writes (the
    ordinary `LESS_EQUAL` pipelines, made only in this mode). Where the two passes agree the frame is the same to the
    byte; where the opaque pass covers an edge pixel the prepass didn't, a farther surface drawn later shows through
    it without the variable (erosion, never magenta) and not with it. A pixel that differs between a frame with mode 2
    and the same frame without is erosion. RFC 0016's "Phase 1 as built" has a checklist of where holes and erosion
    would show, how to capture them, and how z-fighting and ties differ.
- **`BTBHGPUSceneReport.draw_call_count`** (offset 36): the GPU draw calls of the opaque, transparent and refraction
  passes and of the depth prepass (v2's `calls`, RFC 0016 decision 11 and RFC 0011's decision 1). `primitive_draw_count`
  keeps counting meshes, so `draw_call_count - primitive_draw_count` is the prepass's draws; without a prepass the two
  are equal. Not in `BTBHGPUSceneViewReport`, which has no room for it (RFC 0011 phase 2 grows that struct).
- **The cost log:** `prepass_ms` on split frames (the depth-only pass alone: `main_ms + prepass_ms` is the opaque
  geometry's time), and `prepass_tris=` and `prepass_draws=` at the frame line's end, only on frames that drew a
  prepass (a frame without keeps its line as before). Pass frames (`BTBH_GPU_COST_PASSES=1`) add `prepass_ms=` (less
  the floor, as their steps), `prepass_tris=` and `prepass_draws=`; a model's line (`BTBH_GPU_COST_MODEL`) adds
  `prepass_ktris=` when the prepass drew it (the rank still counts the main, shadow and cascade-source triangles).
- **The package telemetry:** `prepass_run_draw_count`, the prepass's draws that continued its run.

#### Tests
- **`btbh_gpu_scene_prepass_smoke`** (new; again with `BTBH_GPU_SCENE_RUNS=verify`, and with the cost log): a kit city
  (walls with frames reaching into their slabs on a table over a persistent buffer, glass 0.0005 in front, lit panes,
  lifted street plates with and without a table, bollards with `CULL_FRONT`, billboards, the cover on) flagged, around
  unflagged ground first and last, coplanar decals, a stencil writer and skipper, alpha-cut, dissolving, skinned,
  transparent, refracting and soft-particle batches. Three windows present the same frames: the flagged one must equal,
  to the byte, the reference that draws the flaggable batches at `LESS_EQUAL` (with depth writes) without a prepass (no
  hole, no z-fighting, the same final depth), through five post chains (the fifth with lit volumes and distortion), the
  opaque sort, the ground first and last, FSR 3 over five frames, FSR 1, two split views with their own visibility and
  sun map, a render into a target and a target view. Against the plain frames it differs only at exact ties (counted).
  Also: the four kinds of tie, each against a render of the surface that should show; the stencil writer hidden behind a
  flagged wall; the hole finder (the city: only the sky turns magenta); `BTBH_GPU_SCENE_PREPASS=0`; every refusal; the
  reports and telemetry; the prewarms (a flagged present makes the prepass's 6 pipelines and 7 opaque ones without depth
  writes, the prewarm those 13, after it nothing); the cost log's fields (frame, pass and model lines). A flagged plate
  with instance alpha -1: no magenta with the hole finder, and drawn as the unflagged plate with alpha 0 to the byte
  (the unflagged plate with -1 is discarded). A flagged and an unflagged neighbour, identical but for the bit: the
  shadow and cascade-source runs are the plain frame's, and with `BTBH_GPU_SCENE_PREPASS=0` so are the opaque runs, the
  draws and the pixels. Every prewarm form makes exactly the 13 pipelines, `_prewarm_render_to_target` included;
  `dug_by` refused through the present and the prewarm. The finders: mode 2 is the normal frame to the byte, the ground
  first and last; with the prepass's view moved by 0.6 pixel (a test-only internal offset), mode 1 shows holes magenta
  inside the city and mode 2 differs from the normal frame along the flagged pieces' edges. Mutations caught: the run
  key without a field (the verify mode), the opaque pass at `LESS` (7,049 pixels), the opaque pass clearing the depth
  again (the stencil), the cut-off left at the batch's (the plate magenta), the bit back in the shared key (the shadow
  runs), the opaque key without it (7,298 pixels; the verify mode names the pipeline).
- **`btbh_gpu_scene_order_test`:** the bit's value and macro, the report's and the telemetry's layouts, the refusal
  predicate on every field it reads, the prepass's run key (every byte flipped, the table and the lift by what draws),
  the shared key without the bit and the opaque key with it while the prepass runs.
- **`btbh_gpu_scene_flags_smoke`:** flags2 bit 4 is no longer an unknown bit.
- **The frame bench:** the kit modes' `+prepass` (the bit on every kit draw, the ground without it) and the presets
  `4k-native` (4K at render scale 1 through FSR 3) and `4k-plain` (native 4K, no upscaler);
  `tools/frame_bench_summary.py --group main+prepass` (a group a line doesn't print counts 0; a name no split line
  prints fails, as a mistyped one).

#### Measured
The frame bench's `kit4+arena` (2.16 million triangles in 1,504 draws, the ground last) against `+prepass`, on this
PC's RTX 3070 Ti under the perf lock, 30 interleaved rounds (RFC 0016, "Phase 1 as built", has the tables):
- **The frame, net:** 4K High (FSR 3 from 2560 x 1440) **-0.62 ms** in one view and -0.06 split; 4K at render scale 1
  (FSR 3) **-1.16** and **-0.66**; native 4K (no upscaler) **-0.89** and **-0.65**; the Deck preset +0.29 and +0.42.
  With the ground drawn first (more overdraw) 4K High gains 1.21 ms. By decision 13's 0.2 ms gate: on at 4K High in one
  view, at render scale 1 and at native 4K; off at the Deck preset (and in 4K High's split, -0.06).
  Re-measured after the review's run-key and cut-off changes: 4K High in one view -0.61 ms, the same.
- **The opaque pass** at 4K High: 2.378 to 1.335 ms (-44 %); the first build, with depth writes on, gained only 0.39 ms
  (-16 %) and the frame +0.05 ms.
- **The depth-only pass costs 0.42-0.49 ms** whatever the resolution or the split (the RFC estimated 0.25-0.35): the
  kit's triangles' setup, twice the sun map's pass over them.
- **The CPU:** 0.05 ms of geometry encode a frame at the Deck preset for the 1,504 prepass draws (they continue one run).

### The global medium's own cap

From Be The Bullet Hell v2, which carries its distance haze on the lit volumes since 0.19.1 (`global_start`,
`global_ramp`) and lit it only at 0.4: past the farthest ground in view the global medium keeps thickening out to
`far_distance`, and `maximum_opacity`, which would cap it as its HDR composite's `fog_maximum_opacity` capped the fog,
caps the fields (its fog of war) and the local volumes too. On `feature/0.20.0-haze-cap` (from master `b409560c`).
Additive and opt-in: a game that doesn't set the new bit draws as 0.19.1, to the byte, on the same passes, and no struct
changes size. Shaders: rebuild them (107, two new names; 5 of the 105 change bytes).

#### Added
- **Lit volumes: `BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL`** (volumes flag bit 4,
  `BTBH_GPU_SCENE_HAS_VOLUME_GLOBAL_CAP`, RFC 0019 item 21): `maximum_opacity` caps the global medium alone
  (`global_density` and the height fog), as the composite's `fog_maximum_opacity` caps its fog, its in-scattered light
  scaled with the cap as `maximum_opacity` scales light without the bit; the fields and the local volumes take no cap,
  as with `maximum_opacity` 0, so the bit doesn't change their look. At every quality, `ANALYTIC` and the `IN_VOLUMES`
  variants included. With `maximum_opacity` 0 or 1 it changes nothing (the plain frames, on the plain passes). Bit 2
  stays refused, and so does every bit from 5 up.
  - **The model**, along a pixel's ray: `T_g` the global medium's own transmittance and `T_r` the rest's; `S_g` the
    global medium's light, seen through both as without the bit; `S_r` the rest's, seen through `T_r` and through `T_g`
    held at `1 - cap` once it gets there; `A` the global medium's opacity seen through the rest (the integral of
    `T_r T_g` times its extinction) and `A_cap` the part of `A` gathered while `T_g` is above `1 - cap`. Past the cap
    the pixel takes `S_r + S_g * A_cap / A` and `T_r * (1 - cap)` (short of it `S_r + S_g` and `T_r T_g`): the global
    medium's light is what it sent short of the cap, its colour averaged as `maximum_opacity` averages it, so haze that
    a field hides doesn't dim the haze in front of the field, and for a colour that doesn't change the haze's light
    never falls with depth. Where the rest doesn't change over the global medium `A_cap / A` is `cap / (1 - T_g)`,
    `maximum_opacity`'s rule. The global medium alone draws what `maximum_opacity` alone draws of it
    (`dst (1 - cap) + its colour * cap` once it reaches the cap); the rest alone draws the frame of `maximum_opacity` 0
    (to the byte on the RTX 3070 Ti; other drivers may round the variant's light differently); a field behind thick haze
    shows through it at `1 - cap`, as the composite's fog over the volumes left v2's fog of war. `ANALYTIC` takes the
    global medium and the fields as evenly mixed along the ray, as it takes their colours, in closed form.
  - **Composite parity:** with 0.19.1's recipe (`global_density = 2 * ramp * fog_density^2`, the composite's start, the
    ramp reaching `far_distance`) and the bit with `maximum_opacity = fog_maximum_opacity`, the haze's opacity along the
    view's axis is the composite's capped fog, `min(1 - exp(-((d - start) * fog_density)^2), fog_maximum_opacity)`, for
    a `fog_maximum_opacity` above 0 (at 0 the composite draws no fog, where `maximum_opacity` 0 caps nothing: draw no
    global medium then); 0.19.1's limits stay (off the axis, the background, surfaces past `far_distance`, the start's
    steps).
  - **The passes:** from `QUALITY_LOW` up a capping setting runs **`production_volume_froxel_global_cap.comp`** and
    **`production_volume_integrate_global_cap.comp`** (the two passes' sources with `BTBH_VOLUME_GLOBAL_CAP`) instead of
    the plain pair, made by its frames and its prewarm; a present or prewarm that needs one and can't find it fails with
    `BTBH_GPU_INVALID_ARGUMENT`, naming it. The grid's memory is the same: where a froxel holds the global medium the
    froxel variant folds the emission into the light so that the emission texture can hold the global medium's colour
    (its source per unit of its own extinction) and its extinction, and the local volumes' share of the rest's
    extinction (the fields' and theirs, for FSR 3's reactive mask) goes into the sun visibility texture's free g
    channel, with b marking such froxels; the integrate variant keeps the two media's light and transmittance apart down
    each column and writes them combined and capped, so the apply pass and the `IN_VOLUMES` variants read the grid with
    cap 1 and don't change. `ANALYTIC` (`production_volume_analytic.frag` and the four `IN_VOLUMES` variants) takes the
    cap in its block's `scales[1]` and branches on it.
- **The volumes bench** takes `BTBH_VOLUMES_BENCH_CAP=<maximum_opacity>`, `BTBH_VOLUMES_BENCH_GLOBAL_CAP=<cap>` (with
  the bit) and `<cap>,pair` (the "off" configurations then draw the same volumes without the bit, so the paired
  difference is the bit's cost), and `BTBH_VOLUMES_BENCH_SHADERS=<directory>` (another build's shaders).

#### Known
- **Composite parity is along the axis**, as 0.19.1's recipe is: off the axis, on the background, past `far_distance`
  and at a start between 255ths the volumes' haze still parts from the composite's fog; the cap matches where the rest
  does.
- **The pipelines follow the setting:** a capping setting makes the two variants, and a setting that doesn't the plain
  pair; a game that switches between them makes the other pair on its first frame unless a prewarm with that setting
  made it.
- **Mixed froxels:** the global medium's share of a froxel's light is its density times its albedo times the light the
  froxel takes, with the froxel's phase (its media's average) and with the lamps and point lights (the global medium
  takes them), so where it shares a froxel with a field of another phase, or with media that skip the local lights, its
  share is the froxel's light split by albedo rather than its own. In a froxel holding the global medium the local
  volumes' share of the rest's extinction is rounded to 255ths for FSR 3's reactive mask (half a level: 0.2 % of the
  rest's extinction).
- **Emission in a froxel with the global medium** is stored with the light per unit extinction, so it too stops at 65504
  a unit of opacity there (0.19.1 doesn't limit emission). Not in the plain passes.
- **A field's light in a froxel it shares with the haze** may take a half-float rounding of the haze's source (the
  variant subtracts the haze's source from the froxel's), seen uncapped; it grows with the haze's optical depth past the
  cap, about 0.45 % of the capped haze's light at 10 and about 1.4 % at 30 (the review's finding 4; not changed).
- **`ANALYTIC`** mixes the media evenly along the ray (as it did for their colours), so a fog of war near the ground
  under the haze takes more of its own light than the grid gives it once the haze is capped.

#### Measured
On `feature/0.20.0-haze-cap` (Windows, Vulkan, RTX 3070 Ti; the measurements under the perf lock):
- **Checks:** `check.ps1` 55/55 (107 shaders, SPIR-V and MSL) and the Swift suite 306 tests (2 skipped, 0 failures).
- **Shader bytes** against the base build's (`b409560c`'s shaders compiled by the same `shadercross`): five change,
  SPIR-V and MSL: `production_volume_analytic.frag`, `production_particle_lit_volumes.frag`, its `_2d_shadows_volumes`
  and `_unshadowed_volumes` siblings and `production_model_unlit_volumes.frag` (the analytic tier's branch). The plain
  `production_volume_froxel.comp` and `production_volume_integrate.comp` are the same bytes, and so are the other 98
  (but for the three FSR 3 files whose MSL changes in every build); the two variants are new.
- **The bit off draws today's pixels:** the volumes smoke's reference-shader check against the base build's shaders,
  five frames (the grid case at `LOW` and `HIGH`, `ANALYTIC`, the `IN_VOLUMES` quads at `LOW` and `ANALYTIC`): 0 pixels
  differ, and 0 again with `maximum_opacity` 0.25 capping every medium. Identity against 0.16.0's build in the four
  modes (plain, shared meshes, no runs, run verify): 421 images a mode, 0 px different, 0 run-verify mismatches, the
  same through `present_views` with one view, and in plain and verify with the cost log and its pass frames; the views
  smoke passes in the four modes, and so do the volumes, HDR, distortion and cover smokes.
- **The new checks:** the volumes test: bit 4 accepted with the others, bit 2 and bits 5 up refused, alone or with it;
  the flag resolved (0 and 1 cap nothing); down six columns of the grid's variants, the global medium alone is the plain
  column's `btbh_volume_cap` within 4.9e-4 (the folded light's half-float rounding), the rest alone the plain column to
  the bit, both together within 5.3e-6 of the model's quadrature; a like-coloured field's froxels give the global medium
  the froxel's colour in every channel and its own extinction (within rounding; 0 here); at `ANALYTIC` the global medium
  alone is `maximum_opacity`'s cap within 2e-6, the rest alone the old pixel to the bit, both within 1.7e-7 of the
  evenly mixed model's quadrature, continuous across the cap (2.2e-5); composite parity along the axis, the analytic
  tier within 6.6e-8 of the composite's capped fog at 40 depths (25 capped) and the grid's column within 9.7e-5 at 48
  slice ends; the review's two cases (white haze, black field, cap 0.35): haze, a field to `T_r` 0.1, then haze, the
  grid's light ending at 0.1601 (`A_cap` 0.1601; the first build fell to 0.079), and haze and field evenly mixed, 0.2888
  in the grid and 0.2888 at `ANALYTIC` (0.2888; the first build fell to 0.175), never falling with depth. The volumes
  smoke, on the GPU against the CPU reference: the grid case with the bit at `LOW` and `HIGH` (every froxel, 0 outliers;
  the visibility's g and b, the local volumes' share and the mark of the froxels holding the global medium, a level off
  in 0 of 147,456 and 8 of 1,843,200 values, the GPU's division at a rounding boundary; every column's capped
  integration, 0 outliers), its picture, `ANALYTIC` and the `IN_VOLUMES` quads at `LOW` and `ANALYTIC` (0 outliers); the
  global medium alone with the bit draws what `maximum_opacity` alone draws (within 0.0010 at `LOW`, 0.0005 at
  `ANALYTIC`) and is capped (152,149 values cut by over 0.02); a field alone draws the frame of `maximum_opacity` 0 (to
  the byte here, the HDR picture too; the smoke allows a level elsewhere), where `maximum_opacity` alone cuts all 57,600
  pixels; the bit with `maximum_opacity` 0 or 1 draws the plain frames and makes no variant; down every column of two
  grids at `LOW` in the review's shapes (thin haze, a dense slab, haze; haze and field mixed) the haze's light never
  falls beyond a half float's rounding (0 falls in 2,304 columns each, the largest change 0.00012, a half float's
  rounding); composite parity at the screen's centre at four fog densities (8 of 16 pixels capped) within 0.0006
  (`LOW`), 0.0008 (`HIGH`) and 0.0005 (`ANALYTIC`); after a prewarm the first frames make nothing (29 things without it,
  the 2 variants among them, each covered); a shader directory without the integrate variant fails a capping frame
  naming it, where the plain grid draws, and one without the plain froxel pass draws a capping frame.
- **GPU cost** of the build with the review's fixes (the volumes bench under the perf lock, the GPU idle and no game
  running, though another project's jobs kept the CPU busy, 94 % at the start; the full setting with the start and ramp
  at 64 and 191, `maximum_opacity` 0.35, medians, one view / split, ms):
  - **The bit, against the same volumes without it** (the whole frame, paired rounds): the Deck preset (`LOW`, 960 x 600
    to 1280 x 800) 0.008 / 0.014, and 0.007 / 0.014 over 48 rounds; 4K High (`HIGH`, 2560 x 1440 to 3840 x 2160, FSR 3)
    0.074 / 0.037, and 0.064 / 0.053 over 48 rounds (10th percentiles 0.007 / 0.029 and -0.017 / 0.024); `ANALYTIC` at
    1440p 0.005 / 0.000, and 0.009 / -0.001. (The first build, on an idle machine: 0.006 / 0.007, 0.051 / 0.021 and
    0.005 / -0.001.)
  - **The grid's passes by themselves** (the cost log's `volume_ms`, without / with the bit, three runs a preset): 4K
    High 0.616 / 0.594, 0.589 / 0.599 and 0.588 / 0.594 (split 0.960 / 0.919, 0.886 / 0.919, 0.886 / 0.915); the Deck
    preset 0.229 / 0.238, 0.229 / 0.240 and 0.233 / 0.241 (split 0.281 / 0.297, 0.279 / 0.293, 0.283 / 0.295).
  - **The volumes against none:** with the bit 0.080 / 0.139 (the Deck preset), 0.495 / 0.763 (4K High), 0.228 / 0.234
    (`ANALYTIC`); without it (`maximum_opacity` capping every medium) 0.078 / 0.133, 0.450 / 0.735, 0.238 / 0.228; the
    same with the base build's shaders 0.080 / 0.135, 0.444 / 0.730, 0.234 / 0.223.

  So the bit costs up to about 0.07 ms at 4K High with one view (0.04-0.05 split; the grid's passes alone about 0.01 and
  0.03, the rest within the frame's noise), about 0.01 at the Deck preset and nothing measurable at `ANALYTIC`. Without
  it nothing costs more: the grid's passes are the same bytes, and the analytic tier with its new branch measures what
  the base build's shaders do (each within the others' 10th-90th percentiles). The grid's memory doesn't change; a
  setting with the bit makes two more compute pipelines.

### The Mac's check of v0.19.1

From the Mac's `tools/check.sh` on Apple silicon (macOS 27.2, Metal) against v0.19.1: 47 of 53 native tests passed, two
didn't compile under clang's `-Werror`. On `feature/0.20.0-mac-fixes` (from master `ac9457a9`). One fix on Metal (a NaN
light factor), the tests' expectations on Metal, documentation and a diagnostic accessor for the smokes. No frame changes
on Vulkan, to the byte. Shaders: rebuild them (24 of 105 change bytes: `production_model*.frag` and
`production_rc_material_source.frag`, the light factor's clamp; the 9 scene, cascades-source and shadow vertex shaders
that read the instances' custom floats).

#### Fixed
- **Light factor on Metal: a NaN in custom x drew the full light** (`BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR`, whose
  NaN is 0). Metal compiles the metallibs with fast math, which assumes no NaN and may take `x > 0 ? min(x, 1) : 0` as a
  clamp whose min returns a NaN's other operand, 1; factors 0 and below were right (v2's blackouts work on Metal).
  `production_light_factor.hlsli` now clamps on x's bits (integer operations fast math can't fold), with the same factor
  for every x where the comparison is honoured: Vulkan draws the same. And since a NaN let through still reached the
  picture by other float uses of custom x (a branch's arithmetic, a clamp), the vertex shaders that read the instances'
  custom floats make a NaN in x 0 right after the read (`btbh_instance_custom`, `production_surface.hlsli`, on the bits
  too), for every batch: nothing downstream sees it. Other values are kept, bit for bit. `btbh_gpu_scene_flags_smoke`
  checks 0, -1.5 and NaN apart too.
- **Tests under clang `-Wall -Wextra -Werror`:** `btbh_gpu_scene_target_view_smoke`'s `ViewShot` initializers name
  `mirror` (`-Wmissing-field-initializers`); `btbh_gpu_scene_views_smoke`'s old-shader helpers, used only on the SPIR-V
  path, are left out on Apple with the case that uses them (`-Wunused-function`). The same patterns elsewhere, in two
  smokes built without `-Werror`: `btbh_gpu_sdf_terrain_smoke`'s `RenderOptions` initializers name their last field,
  and a name in `btbh_gpu_world_detail_smoke`'s refusal list is no longer two literals (`-Wstring-concatenation`).
  Every test and core source now passes clang 19's `-fsyntax-only -Wall -Wextra -Wpedantic`, with and without
  `__APPLE__`.
- **`btbh_gpu_hdr_smoke` on Metal:** the scRGB encode's CPU reference takes the renderer's scale, 1 where luminance is
  relative (Apple's EDR: 1.0 is the system's SDR white), not paper white / 80 nits; the tolerance stays 2e-3 (both sides
  are halves: one rounding is at most 2^-10). The worst value is printed. The HDR tail's FSR 3 case expects FSR 1 on
  Metal, which keeps FSR 1.
- **`btbh_gpu_scene_cover_smoke` on Metal:** the case of a cover shader without the cover's block runs on SPIR-V only. A
  Metal library is only checked for being there, as every other feature's old shaders are (a byte search of a metallib
  could refuse a valid library built by another toolchain); the missing cover shaders are still refused on Metal.
- **`btbh_gpu_scene_prewarm_smoke` on Metal:** where FSR 3 falls back to FSR 1 (the B prewarm's report says FSR 1), B's
  frames ran FSR 1 already, so the FSR 1 prewarm makes no pipeline; elsewhere it still makes some.

#### Added
- **Diagnostics for the radiance cascades** (`btbh_gpu_scene_flags_smoke`, `BTBH_SCENE_FLAGS_RC_DIAG=<directory>`), made
  when the Mac's flags failure looked like `NO_RC_SOURCE` on the cascades (it was the light factor's NaN, above): for
  `check_no_rc_source`'s renders the smoke prints the cascades reports, writes and compares, texture by texture, the
  textures the cascades read and wrote, renders the flagged and dark scenes in other orders and through every cascades
  debug view. On Metal they showed the cascades alike, as on Vulkan. The textures come from a smoke-only accessor,
  `btbh_gpu_window_scene_cascade_textures` (`btbh_gpu_internal.h`), never called by the renderer.

#### Documented
- **The scene pass's colour targets per pixel**, before `BTBHGPUScenePost`: 8 bytes, 36 with auxiliary outputs (the SSAO,
  the HBAO, the reflections, the cascades), 40 with FSR 3. Metal's families Apple2 and Apple3 (the iOS simulator
  reports Apple2) allow 32 bytes, so a host turns those off there; SDL 3.4.2's GPU API exposes neither the limit nor
  the family, so the renderer can't detect it or fall back by itself.

### The candidate's Mac run

From the Mac's run of `candidate/v0.20.0` (`87aafdf6`; macOS 27.2.1, M4 Pro): RFC 0016's position invariance holds on
Metal (every post chain of `btbh_gpu_scene_prepass_smoke` byte for byte as the `LESS_EQUAL` reference, both finders,
the ties, the neighbours, the refusals); three test failures and one clang `-Werror` break, none of them in a frame. No
frame or shader changes.

#### Fixed
- **The lazy creation log named Metal pipelines after other shaders** (`BTBH_GPU_LOG_LAZY_CREATION`, the windows' lazy
  creation reports). The log names a pipeline's shaders from a table of the shaders made, by handle, and the renderer
  releases a pipeline's shaders just after making it. SDL's Metal backend frees a shader at its release (Vulkan's waits
  for the pipelines that use it), so the next shader could take the same address; the table kept the released
  shader's entry, the first match won, and a pipeline was logged with another one's file. On the Mac RFC 0016's opaque
  pipelines showed up as `fs=production_shadow_fast.frag` with the opaque pass's colour targets, and the prepass smoke
  counted them as the prepass's (the pipelines themselves were right: the frames matched the reference). Making a
  shader now drops an older entry with its handle. `btbh_gpu_lazy_creation_smoke` checks the table with made-up handles
  (`btbh_gpu_lazy_creation_test_shader_name`, `btbh_gpu_internal.h`, test-only); the prepass smoke's counts (6 and 7)
  are the same on every backend: the prepass's pipelines have no colour target on Metal either.
- **`btbh_gpu_scene_prepass_smoke`'s cost-log run off Windows:** it restores stdout with `dup2`, which returns the new
  descriptor on POSIX (Windows' `_dup2` returns 0); the check is now against -1.
- **`btbh_gpu_volumes_smoke` under clang `-Werror`:** an unused `names` array in the global cap's parity check is gone.
  Every test source passes clang 19's (the Swift 6.2.3 toolchain's) `-fsyntax-only -Wall -Wextra -Wpedantic` with its
  target's definitions and include directories, with and without `__APPLE__`.

## [0.19.1] — 2026-11-29

0.19.1: a patch on 0.19.0 from Be The Bullet Hell v2's tests. The lit volumes skip a frame with nothing to draw (no
pass, `BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY`, the history kept through the gap for up to 60 frames) and write their
grids without cycling (a 0.19.0 bug: SDL's extra copies, about 70 MiB on a new 4K High grid); they gain a start and ramp
for the global and height fog, fields counted by height spanned, a light scale on fields and an opt-in prewarm of the
`IN_VOLUMES` variants. With them come the small asks from 0.17.0 and 0.18.0: the HDR state's change cause and overrides,
`btbh_gpu_texture_info`, the cover's batch tint, cover bits ignored where a batch can't take a cover, the prewarm's
created count and the distortion debug view per view; and the cost log's CPU timers no longer count its own GPU waits.
Rust bindings: see the paragraph after v2's. Shaders: rebuild them (105, no new names; 12 change bytes).

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 55/55, the Swift suite 306 tests
(2 skipped, 0 failures), and identity against 0.16.0's build in four modes (plain, shared meshes, no runs, runs
verified): 421 images a mode, 0 px different, 0 run-verify mismatches, the same through `present_views` with one view
and with the cost log and its pass frames on; the views smoke passes in the four modes. Three independent reviews (the
small asks; the empty frames with the grids' cycling; v2's volume asks) found nothing high or medium; their low findings
(the HDR line's truncation, the history restarting after a gap, `EMPTY` hiding `DEVICE`, the fog ramp's precision near
the horizon, the cost log's waits in the timers) and nits were fixed before the candidate.

Be The Bullet Hell v2's test of the candidate (`20a5aec3`; Windows, Vulkan, RTX 3070 Ti, under the perf lock) passed,
and v2 adopts it. `shaders-191`: exactly the 12 files named changed. Its pixel scenes equal 0.19.0's within its
run-to-run noise, 887 tests and its golden hashes pass, and a 0.19.0 two-player replay plays the same. The small asks
all work: `change_cause` drives its "Restart to apply" and `overrides` its "Test switch in force" note,
`btbh_gpu_texture_info` shows its HDR pause backdrop in `RGBA16_FLOAT` (`BGRA8_UNORM` in SDR), and with
`BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES` always on its template copies and its second prewarm are gone: one prewarm
makes 162 objects at High and 155 on the Deck preset, and nothing is made after frame 1 at High, on the Deck preset, on
a stage empty until its first blast or in the split. An empty frame reports `EMPTY` and costs what volumes off cost (4K
7.749 against 7.751 ms, Deck 1.329 against 1.330), so its Off workaround is gone; a 4K High run's video memory no longer
grows by the grid copies. Its distance haze now runs on the volumes with `global_start` and `global_ramp` from the
composite's fog start, within 1.4 levels of the composite over the top half by day on its classic camera, for 0.002 ms
on the Deck preset and 0.030 at 4K; its fog of war on `BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT` measures 0.046 / 0.086 /
0.204 per tenth of the screen against its old sheets' 0.045 / 0.09 / 0.2, the bottom corners included. `light_scale_256`
works and stays at 1 in its looks; `BTBH_GPU_SCENE_COVER_LAYER_BATCH_TINT` works, and v2 keeps its own tint for now.
With volumes off its frames equal the adoption build's, no trail shows under FSR 3 at 4K, the split shows no seam, and
no look's heavy-fight salience falls more than 0.03 under the plain city.

From v2's tests of 0.17.0 and 0.18.0, on `feature/0.19.1-small-asks` (from `release/0.19.0`), and of 0.19.0's volumes,
on `feature/0.19.1-empty-volumes` (from the small asks), with v2's volume asks after 0.19.0's release (the global
medium's start and ramp, fields by height, a field's light scale, the `IN_VOLUMES` prewarm). All additive and opt-in but
the volumes' empty frames, which apply to every game with volumes on: on a frame with nothing to draw `IN_VOLUMES`
batches now draw as without volumes (they differed by a few pixels), the volume report says `EMPTY` with quality `OFF`
(it said `NONE` with the asked quality, or `ORTHOGRAPHIC` where nothing could show), and the grid's history is kept
through the empty stretch for up to 60 frames (0.19.0 kept it converged by running the grid; past 60 frames it now
restarts). A game that uses none of it draws byte for byte as 0.19.0, and no struct changes size (the HDR state's new
bytes take its first reserved word, the scene report's count its tail padding, the volume report's empty frame a new
fallback value, the volumes' start and ramp their `reserved16`, a field's light scale its reserved bytes). Rust
bindings: `BTBHGPUWindowHDRState.reserved` is `[u32; 4]` now (was 5), after the new bytes, and a host built against
0.19.0's header sees its first reserved word non-zero once the state changes (those bytes are `change_cause` and
`overrides`); `BTBHGPUSceneReport` gains a field at its end; `BTBHGPUSceneVolumes.reserved16` is `global_start: u8` and
`global_ramp: u8` now, and `BTBHGPUSceneVolumeField.reserved: [u8; 2]` is `light_scale_256: u16`. 0.19.0 refused those
bytes unless 0 and 0.19.1 reads them: a host that leaves them uninitialised now draws a garbage start, ramp or light
scale, so zero the structs.

### Added
- **HDR: the cause of the last change** (`BTBH_GPU_HAS_HDR_CHANGE_CAUSE`, RFC 0017 as built item 24):
  **`BTBHGPUWindowHDRState.change_cause`** (offset 76, in the first reserved word) is a **`BTBHGPUHDRChangeCause`**:
  `CLAIM` 0 (nothing since the claim), `HOST` 1 (`btbh_gpu_window_set_hdr`, a switch it asked for that fell back
  included), `SYSTEM` 2 (an SDL HDR or display event), `FALLBACK` 3 (the renderer's own fall back to SDR: `lost`, failed
  acquires, the encode unavailable), `RECHECK` 4 (the renderer's re-check found what SDL reports changed with no event:
  AUTO's frame-start re-check with its switch, or `hdr_state`). Read it when the snapshot's `hdr_changed` is 1, or
  compare `serial` with the one `set_hdr` returned. The HDR line has `cause=` after `serial=`.
- **HDR: the debug overrides** (item 25): **`overrides`** (offset 77) holds `BTBH_GPU_HDR_OVERRIDE_MODE`
  (`BTBH_GPU_HDR` sets the mode and composition: the host's don't take effect), `_NITS` (`BTBH_GPU_HDR_NITS`) and
  `_SIMULATE` (`BTBH_GPU_HDR_SIMULATE`). The line has `overrides=` after `cause=`. Bytes 78-79 are `change_reserved`.
- **`btbh_gpu_texture_info(texture, info)`** (`BTBH_GPU_HAS_TEXTURE_INFO`, item 26): **`BTBHGPUTextureInfo`** (32 bytes:
  width, height, layer_count, mip_count, `format` as a `BTBHGPUTextureFormat`, flags `BTBH_GPU_TEXTURE_INFO_RENDER_TARGET`
  and `_HEIGHTFIELD`, reserved[2]) from the renderer's own record: a `FRAME_FORMAT` render target says whether it got
  `RGBA16_FLOAT`. NULL texture or info: `BTBH_GPU_INVALID_ARGUMENT`, info zeroed.
- **Cover: `BTBH_GPU_SCENE_COVER_LAYER_BATCH_TINT`** (layer flag bit 1, `BTBH_GPU_SCENE_HAS_COVER_BATCH_TINT`, RFC 0020
  item 12): the layer's colour times each batch's colour factor (`albedo_red`, `_green`, `_blue` over 255), so one
  layer follows each surface's tint. The factor travels in `world_detail_mode.w` only for such a layer's batches.
  Only the six `production_model_cover*.frag` variants change bytes; older cover shaders ignore the flag.
- **Prewarm: `BTBHGPUSceneReport.prewarm_created_count`** (`BTBH_GPU_HAS_PREWARM_CREATED_COUNT`; offset 556, in the
  report's tail padding: still 560 bytes on 64-bit): in the report of `btbh_gpu_window_scene_prewarm`, `_prewarm_views`,
  `_prewarm_render_to_target` and its `_view` form, the GPU objects the call made (graphics and compute pipelines,
  samplers, textures, buffers; not the shaders it releases after its pipelines, nor upload buffers). 0: it covered
  nothing new; a present's report has 0. Counted per thread. With `BTBH_GPU_LOG_LAZY_CREATION=1` a prewarm prints each
  creation (`BTBH_GPU_PREWARM_MADE kind=... ms=...`, named as the lazy creation log names it, kept in no window's log)
  and the counts by kind (`BTBH_GPU_PREWARM call=... made=...`).
- **Lit volumes: `BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY`** (4, `BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_EMPTY`, RFC 0019 item
  15): the volume report of an empty frame (below): quality `OFF`, no grid or view, every volume in `volumes_culled`,
  `history_reset` 0, and `cpu_encode_milliseconds` what finding it empty took (about 0.0001 ms; at most 0.004 in the
  smoke). On the `DEVICE` fallback, where `ANALYTIC` can't draw what the setting would show at the asked quality (local
  volumes, fields not along the view), it keeps `DEVICE` with quality `ANALYTIC` and `view_count` 0. The report is
  still 32 bytes.
- **The volumes bench** takes `BTBH_VOLUMES_BENCH_SET=empty` (the quality, near and far alone) and `typical` (height fog
  and six local volumes), and prints the "on" frames' CPU encode, apart for the frames whose history started afresh,
  the run's very first one, and how many were empty. `BTBH_VOLUMES_BENCH_FIRST=<trials>` measures a new grid's first 8
  frames after a prewarm instead: each one's CPU encode and the process's local video memory (DXGI on Windows);
  `BTBH_VOLUMES_BENCH_FIRST_WAIT=<n>` waits for the GPU every n frames, as a visible window's frames in flight do.
- **Lit volumes: the global medium's start and ramp** (`BTBH_GPU_SCENE_HAS_VOLUME_HAZE`, RFC 0019 item 19; asked for by
  Be The Bullet Hell v2, so that its volumes can carry its distance haze): **`BTBHGPUSceneVolumes.global_start`**
  (offset 6) and **`global_ramp`** (7), in what was `reserved16`. The global medium (`global_density` and the height
  fog) starts at view depth `far_distance * global_start / 255` and rises linearly from nothing to its full density
  over the next `far_distance * global_ramp / 255` (0: at once), at every quality: the grid, `ANALYTIC` (in closed
  form) and the `IN_VOLUMES` variants. Both 0 draw as before, to the byte. The fields, the local volumes and the
  height fog's dimming of the sun aren't shaped by it. The HDR composite's distance fog (opacity
  `1 - exp(-((depth - fog_start_distance) * fog_density)^2)` at a view depth) is this medium with
  `global_density = 2 * ramp * fog_density^2`, the same start and the ramp reaching `far_distance`
  (`global_ramp = 255 - global_start`), along the view's axis, short of `far_distance`, off the background and at a
  start in steps of `far_distance / 255` (Known).
- **Lit volumes: `BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT`** (field flag bit 4): the field's density counts per unit of
  height a ray crosses, not per unit of its length (its extinction times the ray direction's `|y|`), so a ray takes
  from the field what it would from a stack of horizontal sheets of the field's profile, whatever its angle: the fog
  of war fogs the screen's top, where rays run flatter and longer, no more than its middle. At every quality; with
  `ALONG_VIEW` the texel is still read where the ray meets `anchor_height`.
- **Lit volumes: `BTBHGPUSceneVolumeField.light_scale_256`** (offset 110, in what was `reserved[2]`): scales the light
  the field scatters, not its emission, by `light_scale_256 / 256` (0: 1, as before; 512 twice, 64 a quarter), so a
  palette's dark albedo can light up without leaving 0..1. The renderer folds it into the albedo it packs for the
  shaders, which don't change for it. The scattered light stops at 65504 (Fixed).
- **Lit volumes: `BTBH_GPU_SCENE_VOLUMES_PREWARM_IN_VOLUMES`** (volumes flag bit 3; bit 2, the first 0.19.0 build's
  composite fold, stays refused): a prewarm with the volumes set also makes the `IN_VOLUMES` variants' pipelines of
  every batch that could take them, with the bit or not (a lit particle not skinned, a batch the fast unlit shader
  draws in the transparent pass), so a game that sets the bit on some draws of a kind needs no template with it.
  `prewarm_created_count` counts them; presents ignore the flag.
- **The volumes bench** takes `BTBH_VOLUMES_BENCH_PUFFS=<n>`, `_SHOTS=<m>` and `_PUFF_BITS=1` (lit particle puffs, with
  `IN_VOLUMES` or not, among fast unlit shots) and then prints each configuration's renderer CPU from the scene report
  (the sum v2 reads, its parts, the target ensure and the volumes' encode); `BTBH_VOLUMES_BENCH_HAZE=<start>,<ramp>`,
  `_BY_HEIGHT=1` and `_LIGHT_SCALE=<n>` set the asks above on the setting.

### Changed
- **Lit volumes: an empty frame runs no volume pass** (asked for by Be The Bullet Hell v2, which keeps its volumes on
  through stages without fog; RFC 0019 item 15). A frame is empty when its setting, at the quality the frame runs, has
  no `global_density`, no `height_density`, no field with a `density` (with a texture or without one, a slab; at
  `ANALYTIC` no `ALONG_VIEW` one) and no local volume with a density, not `CLEARS`, that reaches a view's grid (none
  counts at `ANALYTIC`). Emission is per unit of density and a clearing only thins the global medium and the fields, so
  neither shows alone. The frame skips the froxel, integrate, apply (and reactive apply) and analytic passes and draws
  as a frame without volumes, to the byte, `IN_VOLUMES` batches included: they draw with their plain pipelines, which
  every frame with volumes (and the prewarm) makes anyway, so frames switching between empty and drawn make nothing
  and no shader changes. What the setting made stays (an empty frame makes it as a drawn one would, so a prewarm with
  an empty setting covers the drawn frames of its quality). The grid's history (the sun's visibility, which doesn't
  depend on the medium) is kept through the empty stretch and reprojected by the first frame that draws, as close to
  0.19.0 (which ran the grid and kept it converged) as costs nothing; past 60 empty frames in a row, or across a camera
  cut on one, that frame starts afresh (`history_reset` 1). A setting with no density anywhere isn't packed; views with
  no slices (near past far) and only local volumes are empty too. The decision is the frame's: a split with something
  in one view draws both grids.
- **The volume report's `cpu_encode_milliseconds` leaves out the cost log's wait** (RFC 0019 item 16): with
  `BTBH_GPU_COST_LOG=1` a split frame's figure took in the submit and wait the log makes after the grids' passes (0.2
  ms at 4K High where the CPU took 0.02).

### Fixed
- **Lit volumes: the grids are written without cycling** (a 0.19.0 bug, RFC 0019 item 17). The froxel and integrate
  passes wrote the grid textures (scatter, emission, the visibility being written, integrated, local) and the upload
  wrote the records' buffer with `cycle` true, so SDL made a copy of each whenever the last frame still held it, on a
  grid's second and later frames, and kept them all: one more grid a frame in flight (`HIGH`: up to another 31.6 MiB a
  view at two frames in flight; more in a flow SDL doesn't throttle).
  They are now written with `cycle` false: SDL orders each write after the reads before it (on Vulkan with the same
  barrier it gave a cycled write, so the GPU's time is the same; on Metal the textures are hazard-tracked), and the
  history's ping-pong never reads and writes one texture in a pass. The records go up through four transfer buffers in
  turn (more than the 3 frames in flight SDL allows a window its swapchain throttles, made by the ensure and the
  prewarm), so that such frames make none; a hidden or minimized window's frames aren't throttled, and there a slot
  may still be in flight, so each is mapped with `cycle` true and SDL then makes a 32 KiB copy. The volumes' memory is
  now what 0.19.0 stated (36 bytes a froxel a view, `HIGH` 31.6 MiB), plus 96 KiB for the three more transfer buffers.
- **The scene report's CPU timers with the cost log** (RFC 0019 items 19-20): with `BTBH_GPU_COST_LOG=1` they took in
  the log's waits: the geometry phase the submits and waits of its splits (the SSAO's, the volumes' apply's, the second
  view's) and of a pass frame's steps (`BTBH_GPU_COST_PASSES=1`: AO, SSR), a view's time its split, the post its steps
  (FSR 3's too), the cascades' encode their `RC_SOURCE` and `RC_FIELD` splits, and the upload the log's frame start,
  which waits out its warming and the GPU (about 10 ms). So turning volumes on (and so the apply's split) added 0.10 ms
  at the Deck preset and 0.155 at 4K High to the geometry encode that the CPU didn't spend encoding. Every timer now
  leaves the log's waits out (one counter that the log's submits and frame starts add to): with the log on the upload
  takes 0.021 ms (10.4 before, the warming), v2's sum 0.15-0.22 ms (10.6-10.9 before), and volumes add 0.010-0.024 ms to
  the geometry encode, pass frames included (the log's waits leave the caches colder: with it the geometry encode takes
  0.06-0.13 ms, 0.03-0.06 without it). Without the log nothing changes. Most likely the source of v2's renderer CPU
  +0.115 ms at 4K High (Known).
- **Lit volumes: the scattered light stops at half float's largest** (RFC 0019 item 20): a light scale (a volume's
  `light_scale`, a field's `light_scale_256`, `sky_scale`, `local_light_scale`) could make a medium scatter past 65504,
  and where a GPU's stores to half float round to infinity (Vulkan leaves it open; this PC's saturate) the grid or the
  picture took an Inf for the temporal history and bloom to spread. The froxel pass now writes at most 65504 per unit of
  extinction and the analytic tier (with the `IN_VOLUMES` variants at `ANALYTIC`) at most that per unit of opacity, so a
  pixel stays finite; below the limit the values are the same bits. Emission isn't limited.
- **Lit volumes: no `_volumes` pipeline with the auxiliary outputs** (a 0.19.0 waste; RFC 0019 item 20): with TAA,
  FSR 3, SSAO, HBAO or the cascades on, a fast unlit batch with `IN_VOLUMES` got its variant made twice, the second with
  the auxiliary outputs, which the transparent pass (the only one that draws the variants) never writes: at its first
  frame (with FSR 3 the smoke's first frame with the bit made 21 things, now 12) and its prewarm, and with
  `PREWARM_IN_VOLUMES` for every such batch. It is made once now.
- **Cover bits on batches that can't take a cover are ignored, not refused** (RFC 0020 item 13): a lit particle, a
  refracting batch and a batch the fast unlit shader would draw (both bits included) draw, join runs and prewarm as
  without them, so a fast unlit kind may inherit a template's bit (its prewarm failed). Both bits on a batch that takes
  a cover are still refused.
- **An SDL HDR or display event takes a new serial at the poll that sees it** (cause `SYSTEM`), and the next frame's
  start takes another only when what SDL reports changed since (it logged the event with a new serial every time). An
  event, then the host's own `set_hdr` before the next frame, leaves the state the host's, with `set_hdr`'s serial,
  when that `set_hdr` changes the mode or composition (it asks SDL) or the event changed nothing SDL reports; after a
  `set_hdr` of nits alone (which doesn't ask SDL), a change the event made reaches the state at the frame start as
  `SYSTEM`, with a new serial.
- **`BTBH_DEBUG_DISTORTION` on a split frame** (RFC 0018 item 15) shows each view's field in a box in a corner of its
  half (a third of the frame each way, smaller where a third doesn't fit), the scene round it, instead of over both
  halves. A frame without views keeps the whole-frame field. Debug only; no shader changes.
- **The frame bench** takes `+tiny`, `+nobump`, `+nonoise` and `+walls` on `cover-full` and `cover-coarse`, which take
  `COARSE`'s saving apart (Known).

### Known
- **`COARSE` saves little where few covered pixels hold the layer** (investigated, not changed; RFC 0020 item 14): about
  half the full cover's cost is fixed, paid by every pixel of a covered batch even past the reach, and three quarters of
  that is the noise code compiled into the cover variant (its register footprint), which a uniform flag can't drop.
  `COARSE` saves the second octave and the relief inside the reach only: 0.115 ms at 4K and 0.03 at the Deck preset on
  the bench's mostly level city, so v2's 0.04 at 4K means about a third of its covered pixels lie inside the reach. A
  `COARSE` shader variant would cut the fixed part for `COARSE` batches (at most about 0.15 ms at 4K, 0.04 at the Deck
  preset on a fully covered frame); it is the next step if v2 wants it, measured before it is kept.
- **`FALLBACK` from `lost`** isn't reachable on this PC (it needs a swapchain that loses its HDR composition); it takes
  the encode fallback's path, which the smoke checks.
- **Cover shaders from 0.18.0 or 0.19.0 ignore `BATCH_TINT`** and draw the layer's own colour: the flag reads a field
  those shaders already have, so there is no name to check for.
- **Lit volumes: a grid's first frames still take 0.25-1 ms of CPU each until SDL has used each of its command buffers
  for them** (v2's 0.41-0.52 ms, which it read on a history reset; RFC 0019 items 16-17): SDL fills a command buffer's
  uniform buffers and descriptor pools the first time it encodes these passes, as it does for every pass, so at two
  frames in flight frames 1 and 2 pay it and frame 3 on takes 0.01-0.05 ms. A reset frame takes 0.03-0.05 ms. Nothing
  the renderer makes is behind it any more (no copies since the fix above); only a prewarm that encoded the passes in
  each of SDL's command buffers could take it earlier.
- **Lit volumes: the empty decision is the whole frame's,** so a split with something to draw in one view runs both
  views' grids.
- **Lit volumes: v2's renderer CPU with volumes on (+0.115 ms at 4K High) doesn't reproduce with the cost log off**
  (RFC 0019 item 19): the volumes bench's typical setting with 6 lit smoke puffs among 40 fast unlit shots, their
  `IN_VOLUMES` bit off and on, one view and split, changes the sum v2 reads (prepare, upload, shadow, geometry and post
  encode) by -0.005 to +0.005 ms at the Deck preset and 4K High. The grids' encode (0.009-0.016 ms) is outside that
  sum, and the `IN_VOLUMES` puffs cost nothing measurable. With the log on the geometry encode took in the log's waits
  (Fixed), the likeliest explanation; if v2 sees it with the log off, its own frame holds the answer.
- **Lit volumes: no light scale for the global medium:** `BTBHGPUSceneVolumes` has no bytes left (its `reserved16`
  took the start and the ramp) and keeps its size. `global_albedo` goes to 1, `sky_scale` and `local_light_scale`
  scale those lights for every medium, and `global_emission` can brighten the haze; a scale on the sun's light would
  need the struct to grow.
- **Lit volumes: where the volumes' haze and the composite's fog part:** the match holds along the view's axis only: a
  ray off it crosses more of the medium, which the volumes count and the composite's fog (a function of depth) doesn't
  (1.15 times the optical depth at the edge of a 60-degree vertical field, 1.54 in a 16:9 frame's corners). The
  background takes the volumes' haze up to `far_distance`, where the composite leaves it unfogged; a surface past
  `far_distance` gains no more haze from the volumes, where the composite's keeps growing; and the start goes in 255ths
  of `far_distance` (at 400 m, steps of 1.6 m), so a `fog_start_distance` between two steps isn't matched exactly. The
  volumes' haze is also lit and shadowed, where the composite's is a flat colour.

### Measured
On `feature/0.19.1-small-asks` (Windows, Vulkan, RTX 3070 Ti):
- **Checks:** `check.ps1` 55/55 (105 shaders, SPIR-V and MSL) and the Swift suite 306 tests (2 skipped, 0 failures).
- **Shader bytes:** against 0.19.0's build, only the six `production_model_cover*.frag` variants differ (SPIR-V and
  MSL); the other 99 are the same (but for the three FSR 3 files whose MSL numbers an atomic's buffer differently in
  every build, as before).
- **Identity** against 0.16.0's build in the four modes (plain, shared meshes, no runs, run verify): 421 images a mode,
  0 px different, 0 run-verify mismatches; the same through `present_views` with one view, in plain and verify with the
  cost log and its pass frames (54 frame lines and 8 pass frames each, as 0.19.0), and in plain and verify with
  `BTBH_SMOKE_COVER=1 BTBH_SMOKE_DISTORTION=1`. The views smoke passes in the four modes, and so do the HDR, distortion,
  cover and volumes smokes.
- **The new checks:** the HDR smoke's causes and overrides; the texture info of SDR, frame-format and capture
  textures; the cover smoke's tinted layer (each facet its own factor, within 1 level of the reference), ignored bits
  (the same frame to the byte, as many run draws, 0 run-verify mismatches, a prewarm that makes nothing more); the
  prewarm smoke's counts (118 for the first prewarm, 51 of them pipelines; 82 for the target's; 0 for each second
  call and every present); the distortion smoke's split debug view (two 106 x 60 boxes at the top corners, 0 pixels
  outside them different); the order test's run-key cases.

On `feature/0.19.1-empty-volumes` (the same PC):
- **An empty setting's GPU cost** (the volumes bench, `BTBH_VOLUMES_BENCH_SET=empty`, paired on-off medians, one view /
  split, under the perf lock): `LOW` at the Deck preset 0.041 / 0.062 ms before, 0.002 / -0.001 after; `HIGH` at 4K
  High 0.212 / 0.279 before, 0.029 / -0.009 after (noise); `MEDIUM` at 4K 0.140 / 0.147 before, 0.023 / -0.009 after.
  With the cost log, its `volume_ms` was 0.159 and 0.321 ms (v2's figures: 0.133 and 0.261) and is gone; the whole
  frame's on-off delta went from 0.034 to 0.002 ms and from 0.149 to -0.005. A typical setting (height fog and six
  volumes) costs what it did (0.056 and 0.059 ms at the Deck preset, 0.334 and 0.326 at 4K High).
- **The CPU encode** (one view, medians): empty frames 0.0000 ms (below 0.0001; the smoke's worst 0.004), from 0.013
  (Deck) and 0.017 (4K High) before, and 0.030 and 0.050 on reset frames; a typical setting 0.012-0.016 steady and
  0.023-0.044 on reset frames, as before; with the cost log on, 0.036-0.040 instead of 0.10-0.30.
- **Checks:** `check.ps1` 55/55 (105 shaders) and the Swift suite 306 tests (2 skipped, 0 failures). **Shader
  bytes:** none differ from 0.19.1's small asks (the three FSR 3 MSL files that change every build aside).
- **Identity** against 0.16.0's build: plain, shared meshes, no runs and run verify, 421 images a mode, 0 px
  different, 0 run-verify mismatches; the same four through `present_views`; plain and verify with the cost log and
  its pass frames (54 frame lines and 8 pass frames each, as before, none with `volume_ms`). The views smoke passes in
  the four modes, and so do the HDR, distortion, cover and volumes smokes.
- **The grids without cycling** (the bench's `BTBH_VOLUMES_BENCH_FIRST`, 5 fresh processes a configuration, under the
  perf lock; before is the renderer with `cycle` true): at two frames in flight, the process's video memory after a new
  `HIGH` grid's 8 frames grew +70 MiB at frame 2 in every run before (the copies, in a new 64 MiB page) and +6 MiB
  after; at `LOW` +2 both ways (its copies fit in pages already there). Without the throttle (a hidden window's frames
  aren't bounded) +334 MiB before and +142 to +208 after at `HIGH` (the rest is other passes' copies). The CPU encode is
  the same: frames 1-2 0.25-1 ms (SDL's first use of each command buffer), frames 3-8 0.01-0.05 ms. The steady GPU cost
  of the full setting is unchanged: 0.072 / 0.069 ms at the Deck preset, 0.488 / 0.496 at 4K High (one view), 0.129 /
  0.133 and 0.842 / 0.850 split (before / after).
- **The new checks:** the volumes test's definition of what shows; the volumes smoke's empty settings at `LOW`,
  `MEDIUM`, `HIGH` and `ANALYTIC` (one view, every kind of `IN_VOLUMES` quad, split) against the frame without volumes
  to the byte (without the skip the quads differed in 10 pixels), reported `EMPTY` with no pass; volumes outside the
  grids with a clearing inside, and at `ANALYTIC` a volume in view and a field that isn't along the view, are empty;
  height fog, global fog, a slab, a volume in view and `ANALYTIC`'s along-view field are not; after a prewarm that
  draws, frames going empty, drawn, empty, drawn, drawn, empty make nothing, and the first drawn frame after an empty
  one keeps its history; after a prewarm with an empty setting the first drawn frame makes nothing;
  6 frames of a moving camera with the history (`HIGH`, `IN_VOLUMES` quads) submitted back to back, in flight together,
  are the same to the byte as the frames waited on one by one, and make nothing after the prewarm. The history over 10
  empty frames against 0.19.0's path (`BTBH_DEBUG_VOLUMES_NO_EMPTY_SKIP=1`, the empty frames running the grid), the
  sun through a plate onto a box volume: the next drawn frame differs by 0.00015 on average (0.010 at most) in the HDR
  picture, where the same frame with its history reset differs by 0.0013 (0.089); 60 empty frames keep the history, 61
  or a cut drop it. Without storage textures, local volumes alone keep `DEVICE`; views with no slices and only local
  volumes are empty; the split empty frames carry the `IN_VOLUMES` quads too.

On `feature/0.19.1-empty-volumes`, v2's volume asks (the same PC, under the perf lock; the volumes bench, 24 rounds of 8
frames, paired on-off medians, one view / split):
- **The asks' GPU cost:** the full setting at the Deck preset (`LOW`) 0.070 / 0.129 ms; with the start and the ramp
  (64, 191) 0.071 / 0.121, the fog of war by height 0.074 / 0.130, both fields' light scale 512 0.072 / 0.132. At 4K
  High (`HIGH`, FSR 3) 0.491 / 0.824; 0.443 / 0.714, 0.488 / 0.841 and 0.492 / 0.825. `ANALYTIC` at 1440p 0.212 one
  view; 0.231 with the start and the ramp, 0.215 by height. Each within the others' 10th-90th percentiles: nothing
  measurable.
- **The renderer's CPU** (the typical setting, 6 lit smoke puffs among 40 fast unlit shots, medians of 192 frames; the
  sum v2 reads, volumes off / on, one view): the Deck preset 0.0689 / 0.0699 ms (the puffs without `IN_VOLUMES`),
  0.0665 / 0.0611 (with it); 4K High 0.0961 / 0.0995 and 0.0915 / 0.0960; split within 0.004 either way. The volumes'
  encode, outside the sum: 0.009-0.012 ms one view, 0.014-0.016 split. With the cost log, the geometry encode's on-off
  difference was 0.10 and 0.155 ms before the fix, 0.023 and 0.010 after.
- **Checks:** `check.ps1` 55/55 (105 shaders, SPIR-V and MSL) and the Swift suite 306 tests (2 skipped, 0 failures).
  **Identity** against 0.16.0's build: plain, shared meshes, no runs and run verify, 421 images a mode, 0 px different,
  0 run-verify mismatches; the same four through `present_views`; plain and verify with the cost log and its pass frames
  (54 frame lines and 8 pass frames each, as before, none with `volume_ms`). The views smoke passes in the four modes,
  and so do the HDR, distortion, cover, prewarm and volumes smokes.
- **Shader bytes:** against the small asks' build (`cb815f34`; this branch changed no shader before the asks), six
  differ, SPIR-V and MSL: `production_volume_froxel.comp`, `production_volume_analytic.frag`,
  `production_particle_lit_volumes.frag`, `production_particle_lit_2d_shadows_volumes.frag`,
  `production_particle_lit_unshadowed_volumes.frag` and `production_model_unlit_volumes.frag`; the other 99 are the same
  (the three FSR 3 MSL files that change every build aside). With the new fields at 0 the six draw what the old ones do
  (below).
- **The new checks:** the volumes test's closed form of the start and the ramp against a 200000-step quadrature (60
  cases: a uniform medium and height fog, rays up, level and down, the start before near, inside the segment and past
  it, with and without a ramp) within 5e-6 relative, and 0.19.0's formula without them; a field by height within 1e-5 of
  4000 sheets of v2's fog of war profile at 10 angles (by length the flattest ray takes 3.88 times as much); the light
  scale's packing; the new bits accepted. The volumes smoke: the start and the ramp at `LOW` (froxels, integration, the
  apply) and `ANALYTIC`, and the `IN_VOLUMES` quads at both, against the CPU reference (the near ground at 22.2 % of the
  fog without them); the fog of war by height fogs 0.695 of the ground in every tenth of the screen, as the CPU's sheets
  do (worst 0.0002 at `ANALYTIC`, 0.0004 at `LOW`), where by length it runs from 0.963 at the top to 0.752 at the
  bottom; a light scale of 512 draws as the albedo doubled and 256 as 0, to the byte, at `LOW` and `ANALYTIC`; the
  prewarm flag makes 52 things where the same prewarm without it makes 48 (the four `_volumes` pipelines), and frames
  with the bit then make 0 (12 without the flag); five frames (grid `LOW` and `HIGH`, `ANALYTIC`, `IN_VOLUMES` quads at
  both) with the new fields at 0 against the shaders before the asks (`BTBH_VOLUMES_SMOKE_REFERENCE_SHADERS`): 0 pixels
  differ. Before the change the new bits and bytes were refused, so the checks that set them fail without it; the two
  identity checks (0.19.0's formula, the old shaders) guard the other way.

On `feature/0.19.1-empty-volumes`, the volume asks' review fixes (the same PC):
- **The ramp's precision:** the volumes test's ramp within 9.7e-7 of a double Simpson integral (80 cases: slopes 1e-4 to
  0.6 up and down, around the old limit and the new; the old form fails it: 5.9 % off at slope -2e-4 in a float
  emulation), its shares within 6.7e-6 of double with exp up to 6 ulp off either way (the old closed form 151 % off);
  the asks' asserts now near their measured size (the start and ramp within 5e-5 of quadrature, measured 7.2e-7; by
  height within 1e-4 of the sheets, 5.2e-6).
- **The CPU timers:** the volumes bench's typical setting with 6 lit smoke puffs among 40 shots (medians of 192 frames,
  under the perf lock), with the cost log on: the upload 0.021 ms against 10.44-10.65 before (the log's frame start),
  the sum v2 reads 0.15-0.22 ms against 10.6-10.9, and the geometry encode's volumes on-off difference 0.010 / 0.013 ms
  at the Deck preset and 0.024 / 0.024 at 4K High (one view / split), 0.021 / 0.016 and 0.013 / 0.016 with pass frames;
  without the log as before (v2's sum 0.067-0.110 ms, volumes on within 0.01 of off).
- **The pipelines:** the smoke's 12 `IN_VOLUMES` quads (3 fast unlit kinds and a lit particle): the flag's prewarm adds
  4 pipelines without the auxiliary outputs (52 against 48) and 4 with them, FSR 3 (95 against 91; 7 before the fix), as
  a prewarm of the batches with the bit does; frames with the bit then make 0.
- **The light's limit:** the volumes test's CPU reference with an infinite light scatters 65504 a unit of opacity; the
  smoke's slab at `light_scale_256` 65535 under `sky_scale` 1000 and 1e38 draws a finite picture at `LOW` and `ANALYTIC`
  (largest 65472); the old shaders' picture is finite on this PC too, its stores to half float saturating.
- **GPU cost** (the volumes bench under the perf lock, paired on-off medians, one view / split): the full setting at the
  Deck preset 0.071 / 0.130 ms, with the start and the ramp (64, 191) 0.070 / 0.118; at 4K High 0.477 / 0.833 and
  0.447 / 0.720; `ANALYTIC` at 1440p 0.204 and 0.226 (one view). The asks measured 0.070 / 0.129, 0.071 / 0.121,
  0.491 / 0.824, 0.443 / 0.714, 0.212 and 0.231: the same within noise.
- **Checks:** `check.ps1` 55/55 (105 shaders) and the Swift suite 306 tests (2 skipped, 0 failures); identity against
  0.16.0's build, the ten runs (plain, shared meshes, no runs and run verify, the same four through `present_views`,
  plain and verify with the cost log and its pass frames): 421 images each, 0 px different, 0 run-verify mismatches, 54
  frame lines and 8 pass frames, none with `volume_ms`; the views smoke in the four modes; the volumes smoke with the
  shaders before the asks: 0 pixels differ.
- **Shader bytes:** against the build before the asks, the same six differ as after the asks (their bytes changed again:
  the froxel pass for the limit, the analytic pass and the four `IN_VOLUMES` variants for the ramp's series and the
  limit); the other 99 are the same (the three FSR 3 MSL files that change every build aside).

## [0.19.0] — 2026-11-28

0.19.0: lit volumes (RFC 0019 phase 1), asked for by Be The Bullet Hell v2 and CHIMERA, opt-in. Global and height fog,
up to two fields the game shapes with a texture over the world (fog of war with a blend between its writes, gas) and up
to 128 small analytic volumes (smoke, steam, dust, explosions lit from inside), lit by the sun through its shadow map
and the clouds, the sky, the lamps and the point lights. A froxel grid per view at LOW, MEDIUM and HIGH, and a per-pixel
ANALYTIC tier, also the fallback without 3D storage textures; applied to the opaque image before the transparent pass,
with `BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES` for lit particles and fast-unlit transparent batches that take the volumes
at their own depth. A game that never calls `btbh_gpu_window_scene_set_volumes` and sets no `IN_VOLUMES` bit draws every
frame byte for byte as 0.18.0. Shaders: rebuild them. 105 are built (0.18.0's 96, whose bytes are unchanged, and 9 new
ones a game adds to its list).

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 55/55, the Swift suite 306 tests
(2 skipped, 0 failures), and identity against 0.18.0 in four modes (plain, shared meshes, no runs, runs verified): 421
images a mode, 0 px different, 0 run-verify mismatches, the same through `present_views` with one view and with the cost
log and its pass frames on; the views smoke passes in the four modes. The volumes smoke checks the grid tiers and
ANALYTIC against a CPU reference (0 outliers at HIGH), the fog of war's blend, a shadow under a plate, no trail behind a
moving volume, the reactive mask, `IN_VOLUMES` quads in front of, inside and behind a volume, and a diagonal and a
near-negated split with 0 outliers at the line. Two independent reviews: the first's history reset and four small
findings, and the second's high one (an `IN_VOLUMES` push left the next table batch's cached uniform stale, now caught
by a test) were fixed before the candidate; the second also led to the composite fold's removal.

Be The Bullet Hell v2's test of the candidate (`16821cde`; Windows, Vulkan, RTX 3070 Ti, under the perf lock) passed,
and v2 adopts it. With volumes off: `shaders-190` (105) all in its list, no pipeline after frame 1 at High by day and
night or on the Deck preset, its pixel scenes equal below 4K and within 0.18.0's own run-to-run noise at 4K, 879 tests
and its golden hashes pass, and a two-player replay from 0.18.0 plays the same. With volumes on: its fog of war is now
field 0 (unlit, replacing five sheets, matched on screen within 0.05 of clear light per tenth of the screen, the heavy
fight's salience within 0.001), Egypt's khamsin a lit field with wind noise, each biome's air a slab or a lit haze
(jungle mist, desert storm, blizzard, flood haze, a lamp-lit night mist), and the local effects volumes (explosions as
growing Gaussians, the breath and the flamethrower as chains of ellipsoids, collapse dust, ice steam, Gas Leak as boxes,
lit smoke `IN_VOLUMES`; 33 at a heavy fight's peak, 64 with Gas Leak). Nothing trails under FSR 3 at 4K, the split shows
no seam upright or diagonal, and no pipeline appears after the prewarms with volumes on or off, a fog-free stage turning
them on at its first blast included. The volume pass costs 0.14-0.16 ms on the Deck preset and 0.31-0.37 ms at 4K High
with four weapons at +7; the GPU frame rose 0.023 ms on the Deck and fell 0.15 ms at 4K, where the sheets it replaced
cost 0.23 ms in the transparent pass. Known: an empty setting pays the whole grid (0.13 ms on the Deck, 0.26 at 4K
High), so v2 sends Off on frames with nothing to draw until 0.19.1 skips them.

### Added
- **Lit volumes** (RFC 0019 phase 1, `BTBH_GPU_SCENE_HAS_VOLUMES`; asked for by Be The Bullet Hell v2 and CHIMERA, after
  IO Interactive's Smolder): fog, height fog, media the game shapes with a texture over the world (fog of war, gas) and
  up to 128 small analytic volumes (smoke, steam, dust, explosions lit from inside), lit by the frame's own sun (with
  its shadow map), clouds, sky, street lamps and point lights. A window that never sets them makes no new pass,
  pipeline or texture and draws byte for byte as before (below).
  - **API:** **`btbh_gpu_window_scene_set_volumes(window, volumes, report)`** keeps a **`BTBHGPUSceneVolumes`** (328
    bytes) on the window for its scene presents (`present_instances`, `_with_visibility`, `present_views`) and its
    prewarms, copied at the call with its volumes; NULL or `QUALITY_OFF` turns them off.
    **`btbh_gpu_window_scene_volume_report`** says what the last frame drew (**`BTBHGPUSceneVolumeReport`**, 32 bytes:
    the quality that ran, a fallback reason, the grid, the views, volumes drawn and culled, a history reset, the CPU).
    **`BTBHGPUSceneVolumeQuality`**: `OFF`, `ANALYTIC` (no grid: the global medium and the along-view fields in closed
    form per pixel, unshadowed), `LOW` (64 froxels across, 32 slices), `MEDIUM` (96, 48), `HIGH` (160, 64, four shadow
    taps); a host may set the grid's width and depth. **`BTBHGPUSceneVolume`** (128 bytes): an ellipsoid, a box or a
    Gaussian on any three half-axes, its density, edge, noise (strength, frequency, an offset the host moves), albedo,
    Henyey-Greenstein phase, emission with a falloff, a light scale, and the flags `UNLIT`, `NO_LOCAL_LIGHTS`, `CLEARS`
    (it thins the global medium and the fields: a clearing), `SUN_SHADOW` and `HERO` (accepted for phases 2 and 3).
    **`BTBHGPUSceneVolumeField`** (112 bytes, two a setting): a linear RGBA8 texture of the window over a world
    rectangle (or none: a slab), a channel, a height profile (bottom, top, soft top, `h^k`), albedo, phase, emission,
    noise, and `ALONG_VIEW` (read where the eye's ray meets `y = anchor_height`, so every point along a pixel's ray
    takes one value: fog of war), `INVERT`, `UNLIT`, `NO_LOCAL_LIGHTS`. **CHIMERA's requirement:** `previous_texture`
    and `write_blend` read the field as `lerp(previous_texture, texture, write_blend)`, so a field written at 10 Hz
    doesn't step. The setting also holds the global medium (albedo, density, emission, phase), the height fog (density,
    base, falloff), the slices (`near_distance`, `far_distance`, `slice_curve`), `temporal_blend`, `maximum_opacity`,
    `reactive_scale`, `sky_scale`, `local_light_scale` and the flags `NO_TEMPORAL` and `GLOBAL_UNLIT`. Refusals name
    the field, the volume or the field by index and leave the setting as it was. A field's texture going away
    (`btbh_gpu_texture_destroy`) drops that field.
  - **What it does:** per view, a froxel pass (`[numthreads(4, 4, 4)]`) evaluates the media at each froxel's centre
    (the local volumes culled by their boxes on the CPU) and lights them: the sun through its shadow map and the
    clouds, with the height fog's sun-ward transmittance and a Henyey-Greenstein phase; the sky (its SH band 0, or the
    flat ambient); the lamps and point lights as the lit particles take them. An integrate pass (`[numthreads(8, 8, 1)]`)
    sums each column front to back (energy-conserving). The apply pass then lays the result over the opaque picture
    before the transparent pass (after the SSAO resolve and the distance pass): `dst * T + S`, with the opacity capped.
    Transparent batches draw over the volumes; bloom and the HDR composite see them. Under FSR 3 the apply also writes
    the reactive mask from the local volumes' opacity times `reactive_scale` (the transparent pass then adds to it).
    A column's ray runs from the camera to the far plane, so far froxels hold their place with the camera far out.
  - **`IN_VOLUMES`** (**`BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES`**, flags2 bit 1; v2's lit smoke and flamethrower and
    plasma puffs): a transparent batch that the lit particle or the fast unlit shader draws takes the volumes in front of
    it at its own depth instead of drawing over them: straight alpha writes `colour * T + S`, premultiplied
    `colour * T + alpha * S`, additive `colour * T`, multiplied `lerp(1, colour, T)` (a filter fades into the fog in
    front of it), from the view's grid at the fragment's depth or the analytic media. It draws with the shader's
    `_volumes` variant on pipelines of its own; on a frame without volumes the bit changes nothing, to the byte. Refused
    on a batch the opaque pass draws; silently ignored where neither shader draws the batch (a soft particle, the full
    scene shader, an unlit batch under the radiance cascades unless `ADDITIVE_CASCADES_KEEP_HBAO` draws it with the fast
    unlit shader and it has no `KEEP_CASCADES_LOOK`).
  - **`ANALYTIC`** is laid by its own pass before the transparent pass, as the grid is: shots, telegraphs, discs and
    pickups stay over the volumes at every tier (v2's decision 4).
  - **Over time:** only the sun map's share is kept: read at a point jittered within the froxel and blended with the
    last frame's at the reprojected point (`temporal_blend`, the kept value dithered by half an 8-bit level; dropped when
    the grid, the camera's history or the slices break, the slices compared within a thousandth so that a near plane
    taken from the camera keeps it). Extinction, emission and every other light are each frame's own, so a moving
    volume leaves no trail.
  - **Scene views:** a grid per view; each pixel takes one view's apply (the first view keeps its half and the line, the
    second its half only), also by an angled line. Views that aren't perspective draw none (reported).
  - **Fallback:** a device without 3D RGBA16F and RGBA8 storage textures runs `ANALYTIC` and reports it
    (`BTBH_DEBUG_VOLUMES_NO_STORAGE=1` forces it). Renders into targets draw no volumes and leave the frame's history
    alone.
  - **Shaders:** nine new built files: `production_volume_froxel.comp`, `production_volume_integrate.comp`,
    `production_volume_apply.frag`, `production_volume_apply_reactive.frag`, `production_volume_analytic.frag`,
    `production_particle_lit_volumes.frag`, `production_particle_lit_2d_shadows_volumes.frag`,
    `production_particle_lit_unshadowed_volumes.frag` and `production_model_unlit_volumes.frag`, with
    `production_volume.hlsli`, `production_volume_analytic.hlsli` and `production_volume_in.hlsli`. The lit particle's and
    the fast unlit shader's sources gain preprocessor blocks only: no existing shader changes, the 96 compile to the same
    SPIR-V. 105 shaders are built. A missing volume shader fails the present, naming it.
  - **Prewarm:** the prewarm with volumes set makes their pipelines (compute, the apply in the frame's form, the
    `_volumes` variants of batches with `IN_VOLUMES`), the grids for its views and the buffers; a first frame then makes
    nothing.
  - **The cost log:** a new group `volume` (the grids after the shadow maps, plus the apply), printed only on frames
    that draw volumes, so every other line keeps its fields.
  - **Field textures:** destroying a field's `texture` drops the field; destroying its `previous_texture` clears that
    alone (the field reads its texture).
  - **Memory:** 36 bytes a froxel a view (`LOW` 2.5 MiB, `MEDIUM` 8.5, `HIGH` 31.6), 64 KiB of buffers.
  - **Tests:** `btbh_gpu_volumes_test` (the layouts, 62 refusals, the CPU reference `src/gpu/btbh_gpu_volumes.h`: slices,
    noise, shapes, fields, integration, the analytic integrals, the ray far out, the owner rule, the `IN_VOLUMES` colour)
    and `btbh_gpu_volumes_smoke` (the GPU's grids, picture and analytic tier against the CPU reference;
    `IN_VOLUMES` quads in front of, inside and behind a volume at each tier, in four blends; a table batch after an
    `IN_VOLUMES` puff; the sun's shadow and its settled history; views, an angled split, a near-negated pair of halves;
    the temporal rules and a far-out pan with `near_distance` 0; the reactive mask; refusals;
    the fallbacks; prewarm, also with `ANALYTIC` and `IN_VOLUMES` batches; a missing shader; identity without volumes).
    `btbh_gpu_volumes_bench` measures the cost per tier, one view and split.

### Known
- **`IN_VOLUMES` on soft particles, the full scene shader and unlit batches under the radiance cascades** isn't honoured
  (RFC 0019 phase 2): such a batch draws as without the bit.
- **`IN_VOLUMES` multiplied** is an approximation: `lerp(1, colour, T)` fades a filter into the fog in front of it; the
  exact `colour * dst + S * (1 - colour)` isn't a multiply.
- **Volumes, not run on Metal:** their shaders build to MSL (compute on 3D storage textures and a comparison sampler in
  compute are new there); the smoke runs on Windows/Vulkan only.
- **Volumes' memory** is 36 bytes a froxel a view (`HIGH` 31.6 MiB a view), above RFC 0019's 24 MiB estimate.
- **The fog of war's plane on hills:** `ALONG_VIEW` reads the texture at one height, so on terrain with relief the
  ground and the plane part by the hill's height (RFC 0019 phase 2's heightfield anchor).
- **`ANALYTIC` costs about 0.2 ms at 1440p,** not RFC 0019's 0.03: its pass's read and blend of the scene colour and
  the closed-form media's arithmetic per pixel (0.05 ms of it the fog of war's noise). If v2 or CHIMERA need it cheaper,
  a quarter-size media pass upsampled by depth is the phase 2 path. (A fold into the HDR composite was built and
  removed: it saved about 0.05 ms at this fallback tier, fogged every transparent batch, and its make-up for
  `IN_VOLUMES` batches was unbounded behind opaque fog.)

### Measured
Lit volumes, on `feature/0.19.0-volumetrics` (Windows, Vulkan, RTX 3070 Ti), on `6c4328bf` (the second review's fixes,
the composite fold removed, master's v0.18.0 merged):
- **Checks:** `check.ps1` 55/55 (the 53, `btbh_gpu_volumes_test` and `btbh_gpu_volumes_smoke`; 105 shaders) and the
  Swift suite 306 tests (2 skipped, 0 failures).
- **Identity** without volumes against 0.16.0's build in the four modes: 421 images a mode, 0 px different, 0 run-verify
  mismatches; the same through `present_views` with one view, and in plain and verify with the cost log and its pass
  frames (54 frame lines and 8 pass frames each, none with `volume_ms`). The views smoke passes in the four modes, and so
  do HDR's, distortion's and the cover's smokes. The 96 shaders built before compile to the same SPIR-V (and MSL, but
  for three FSR 3 files whose MSL numbers an atomic's buffer differently in every build, this branch or not), the lit
  particle's, the fast unlit shader's and the composite's among them.
- **The volumes smoke** (against the CPU reference): at `LOW` every froxel's light within 0.11 of its tolerance,
  extinction 0.12, emission 0.05, the integration 0.22 and the picture 0.32 (73,718 froxels with a medium, 0
  outliers); the field's two-write blend at 0, 0.5 and 1 the same; `HIGH` 0 outliers of 2.76 million froxels (the ray
  from the camera: the first build had 5); `ANALYTIC` 0.10; each view's grid and half in a split 0.08-0.34, an angled
  split 0.37 away from the line and 0.25 within a pixel of it, also with the second view's half near, not exactly, the
  first's negation (0 outliers: no pixel fogged twice or missed); `IN_VOLUMES` quads in front of, inside and behind a
  volume (the fast unlit shader straight, added and multiplied, a lit particle) within 0.05 of the tolerance at
  `LOW`, `MEDIUM`, `HIGH` and `ANALYTIC` (1,597 pixels each, 0 outliers), and without volumes the bit changes nothing;
  a table batch after an `IN_VOLUMES` puff keeps its pixels (912, 0 differ; 580 differed before the fix); the sun's
  shadow (184 froxels under a plate unlit, 12,892 beside it lit) and its history settled over 16 frames; a pan 311
  units out with `near_distance` 0 keeps the history over 11 moving frames (the near plane took 3 values); a moved
  volume leaves no trail; the reactive mask within 0.04; a destroyed previous write leaves the field on its texture.
  Prewarms leave nothing to make for a first frame, with one view or two (26 things without them), also with
  `ANALYTIC` and `IN_VOLUMES` batches (12 without).
- **The native test:** a column's ray 3.7 mm off at 90 deep with the camera 500 out (the first build's 11.7); the owner
  rule leaves no pixel shared or unowned, for exactly and nearly negated halves; the `IN_VOLUMES` colour by blend.

The cost (`btbh_gpu_volumes_bench`, on `85585022`, whose passes the later commits leave as they are but the
`IN_VOLUMES` variants and one more comparison a pixel in a split's apply: a 48 x 48 city under the sun with its map, 40
lamps and 32 point lights; global and height fog, an along-view fog of war over most of it, a mist slab and 24 noisy
local volumes; the cost log under the machine's perf lock, 13:39 to 13:47, 24 rounds; `volume_ms` less its pieces'
submit floor; medians with the 10th and 90th percentiles; one view, then split):
- **`ANALYTIC`** at 2560 x 1440, bloom on: 0.199 ms (0.190-0.212), split 0.192. RFC 0019 estimated 0.03 (Known).
- **`LOW`** at the Deck preset (960 x 600 to 1280 x 800): 0.069 ms (0.057-0.091), split 0.124; the target 0.10.
- **`MEDIUM`** at 1920 x 1080: 0.169 ms (0.156-0.210), split 0.294; at 2560 x 1440 0.198 (0.182-0.280, another process
  on the GPU at the 90th), split 0.333; the target 0.25.
- **`HIGH`** at v2's 4K High (2560 x 1440 to 3840 x 2160, FSR 3): 0.468 ms (0.450-0.548), split 0.844; at 3840 x 2160
  native 0.573 (0.551-0.639), split 0.931; the target 0.6.
- So about 3 % of the Deck preset's frame, 4 % of a 1440p frame at `MEDIUM` and 5 % of v2's 4K High; a split frame
  draws two grids, 1.6 to 1.8 times one view.

## [0.18.0] — 2026-11-28

0.18.0: two answers to Be The Bullet Hell v2's requests after the owner's seventeenth play-test, both opt-in. **The
distortion pass** (RFC 0018): up to 240 world-placed rings, discs and strips a frame bend the scene (shockwaves, heat
haze, lensing) inside the HDR composite, the UI never; `BTBH_GPU_SCENE_POST_DISTORTION` turns it on. **The cover and
still ice** (RFC 0020): two procedural layers a window (snow, sand, mud with puddles) laid on every up-facing surface of
the batches that pick one, and a still-ice surface variant for frozen water. A game that calls neither setter and uses
no ice draws every frame byte for byte as 0.17.0. Shaders: rebuild them. 96 are built (0.17.0's 86, whose bytes are
unchanged, and 10 new ones a game adds to its list).

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 53/53, the Swift suite 306 tests
(2 skipped, 0 failures), and identity against 0.17.0 in four modes (plain, shared meshes, no runs, runs verified): 421
images a mode, 0 px different, 0 run-verify mismatches, the same through `present_views` with one view and with the cost
log and its pass frames on; the views smoke passes in the four modes. Distortion's field matches its CPU reference
within 0.023 px, a 2D fold check keeps every colour unfolded (2.2 million points, the least determinant 0.010), and a
source on a split's other side draws nothing; the cover and the ice match theirs within a level. Each branch was
reviewed independently: distortion's two medium findings (culling by the view's half, the fold clamp) and the cover's
four visual ones were fixed before the candidate.

Be The Bullet Hell v2's test of the candidate (`06218902`; Windows, Vulkan, RTX 3070 Ti, under the perf lock) passed,
and v2 adopts it. With everything off: `shaders-180` (96) all in its list, no pipeline after frame 1 at High by day and
night or on the Deck preset, its pixel scenes equal below 4K and within 0.17.0's own run-to-run noise at 4K, 874 tests
and its golden hashes pass, and a two-player replay from 0.17.0 plays the same. Distortion, at up to 96 sources a frame
(rings on blasts, stomps and landings; haze over fires, along beams and in the desert; lenses on hazard orbs and
portals): nothing lingers under FSR 3 after a ring, the split's line shows no seam, bullets inside rings stay round and
readable, the heavy fight's salience is unchanged within 0.003, and it costs 0.022 ms on the Deck preset and about 0.11
at 4K (0.14 in the desert). The cover and ice in its four biomes (snow settling over the ice stage, moss and mud with
puddles, sand, flood mud; ice on frozen water and cells; units, the kaiju, effects, water and anything moving never
covered): no biome is pixel-equal, the layers pass its palette rule, no pipeline appears after frame 1 even when a
weapon freezes a canal mid-stage, every biome's heavy-fight salience stays within 0.021, and the frozen river reads by
day and night with shots crossing it. The settled ice stage costs +0.065 ms on the Deck preset and +0.37 ms at 4K High;
`COARSE` saved little in its scenes, so High stays full.

### Added
- **Screen-space distortion** (RFC 0018 phase 1, `BTBH_GPU_SCENE_HAS_DISTORTION`; asked for by Be The Bullet Hell v2
  after the owner's seventeenth play-test: shockwave rings on blasts and kaiju stomps, heat haze over fires, beams and
  the desert, lensing energy orbs). A frame that draws no source is byte for byte as before (below).
  - **API:** **`btbh_gpu_window_scene_set_distortion`** sets up to `BTBH_GPU_SCENE_MAX_DISTORTION_SOURCES` (240)
    sources for the window's next scene present (`present_instances`, `_with_visibility`, `present_views`), copied at
    the call; that present takes them, drawn or not. **`BTBHGPUSceneDistortionSource`** (64 bytes): a world position,
    a radius, a strip's second end, a ring's width, a strength in pixels of a 1080-line frame (so it reads the same at
    any resolution and render scale), chroma 0..1, the haze's scale and speed, a **`BTBHGPUSceneDistortionShape`**
    (ring, disc, strip), a **`BTBHGPUSceneDistortionMode`** (push: the scene moves out from the shape, or in with a
    negative strength; haze: an animated noise) and `BTBH_GPU_SCENE_DISTORTION_FLAT` (lying on the ground; else facing
    the camera). **`BTBH_GPU_SCENE_POST_DISTORTION`** (post flags, bit 3) draws them; without it they are dropped (a
    preset's or a player's switch), and with it the prewarm makes the distortion's pipelines and field.
    `BTBHGPUSceneReport.distortion_sources_drawn` takes the byte after `upscale_mode` (the report keeps its size;
    `upscale_reserved` is two bytes now). Refusals name the source and the field.
  - **What it does:** each view draws the sources that meet its frustum and its half of the frame, into an offset
    field (RGBA16F at half the render size, added up), and the HDR composite shows the scene displaced by it:
    fog and bloom read at the displaced point, the vignette on the pixel, red and blue apart by the chroma, the sum
    clamped to 64 pixels of a 1080-line frame. That is before the grading, the tone map, the anti-aliasing and the
    upscaling (HDR output reads the displaced picture); the canvas is never displaced. A frame with sources runs the
    composite whatever fog, bloom and the vignette say; a pixel with no displacement reads itself. Renders into targets
    draw none and leave them for the frame. A frame whose sources all draw nothing (skipped, culled, a pushing source
    whose centre is behind the camera) is as without them, to the byte.
  - **The fold clamp:** a pushing source's strength is clamped so that no colour's picture (red's at 1 + 0.35 chroma
    times the displacement) folds anywhere on the shape: the Jacobian of p -> p - k d(p) stays positive, from the
    profile's steepest slopes and the shape's projection where it is thinnest and most slanted on screen. About 0.26
    of a facing disc's or strip's radius on screen and 0.29 of a ring's width without chroma, less with chroma and for
    flat shapes under a tilted camera.
  - **FSR 3:** the displaced composite also writes the reactive mask, min(1, the length of the displacement the pixel
    shows (summed, clamped) / 6 render pixels) times `temporal_reactive_scale` (refraction's rule), blended with max;
    the motion vectors stay the scene's.
  - **Scene views:** each view culls its sources by its half and clips them to it; the displacement fades to nothing
    within 8 render pixels of a view's edge, and no displaced read crosses the line (it stops at the reflections'
    margin).
  - **The clock:** `time_seconds` is a float: past about 36 hours of game time its steps pass a 60 Hz frame and the haze
    moves in steps; a `haze_speed` changed between frames moves the pattern at once.
  - **Shaders:** four new built files, `production_distortion.vert`, `production_distortion.frag`,
    `production_hdr_composite_distort.frag` and `production_hdr_composite_distort_reactive.frag` (the composite's
    source with `BTBH_DISTORTION` 1 and 2), and `production_distortion.hlsli`. The composite's source gains preprocessor
    blocks only; its SPIR-V and MSL are byte for byte 0.17.0's. 90 shaders are built.
  - **The cost log:** a pass frame that draws sources prints `distortion_ms` (the source pass; the displaced composite
    stays in `composite_ms`); the others print as before.
  - **Debug:** `BTBH_DEBUG_DISTORTION=1` shows the field instead of the scene.
  - **Tests:** `btbh_gpu_distortion_test` (the struct's layout, the setter's checks, the CPU reference
    `src/gpu/btbh_gpu_distortion.h`: profiles, the fold clamp's Jacobian at every pixel of 84 cases, the haze, culling
    by the frustum, the half and behind the camera, the views' rules) and `btbh_gpu_scene_distortion_smoke` (identity
    without sources; each shape and mode's field and frame against the CPU reference; scene views by the line, the band
    by it untouched by a far source, a source on the other view's side culled to the byte; FSR 3's reactive mask;
    refusals; prewarm; a missing shader). The smokes'
    presents take `BTBH_SMOKE_DISTORTION=1` (the flag and two sources that draw nothing) for the identity runs; the
    frame bench takes the modes `dist-none`, `dist-off`, `dist-typical`, `dist-worst` and the preset `4k`.
- **A cover by facing** (RFC 0020 phase 1, `BTBH_GPU_SCENE_HAS_COVER`; asked for by Be The Bullet Hell v2 for its
  biomes after the owner's seventeenth play-test: snow on every ledge, sill and roof by its slope, sand, mud). A window
  that sets no cover, or a batch without the bits, draws byte for byte as before (below).
  - **API:** **`btbh_gpu_window_scene_set_cover`** keeps a **`BTBHGPUSceneCover`** (136 bytes: two
    **`BTBHGPUSceneCoverLayer`**s of 64 bytes) on the window until the next call (NULL clears it), for every scene
    present and render into a target. A layer: a linear colour, an amount, the steepest slope it holds, the edge's width
    and the noise's reach in degrees, the noise's scale, a roughness, a relief (`bump`), how far normal maps lean its
    facing (`normal_influence`), a **`BTBHGPUSceneCoverPattern`** (`SNOW`, `SAND`, `MUD`) and
    `BTBH_GPU_SCENE_COVER_LAYER_COARSE` (one noise octave, no relief: the Deck-class setting); `base_height`,
    `base_fade` and `wind` are phase 2's and refused unless 0. A batch takes a layer by
    **`BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0`** or **`_COVER_1`** (`flags2` bits 2 and 3; bit 1 stays RFC 0019's).
    Refused: both bits, a lit particle, a refracting batch, a batch the fast unlit shader draws.
  - **What it does:** in the cover variants of the scene fragment shader (below), after the normal is composed and
    before F0, a uniform branch lays the layer where the face turns up: by the slope of the vertex normal (leaning
    toward the shading normal by `normal_influence`), within amount x slope (plus or minus the noise's reach, which
    grows with the amount up to 0.25), fading over the edge, shaped by the pattern (SNOW crisp, SAND a dusting, MUD
    blotchy with glossy puddles that `surface_wetness` makes glossier). It replaces the albedo, the roughness, the
    metalness (0), the occlusion (1), a glass detail's reflectance and the normal (the vertex normal tilted by the
    cover's own relief), so the lighting, SSR, the HBAO and SSAO and the radiance cascades see snow as snow; a
    see-through batch takes it opaque. The emission, shadows, depth and motion stay. Value noise over the flat world x-z
    on the procedural detail's integer hash, faded by the footprint; where it fades, the edge is averaged over what it
    lost (a far face as patchy as a near one), and MUD's puddles fade to their share of the gloss (with
    `edge_noise_degrees` 0 there are none). A face past the farthest the layer reaches (a wall) returns before the
    noise. No texture, no pass.
  - **Shaders: cover variants** (RFC 0020's question 14 fallback: the branch in the shared shaders was not provably
    free with the cover off). Six new files, `production_model_cover.frag` and its `_2d_shadows`, `_unshadowed`, `_rc`,
    `_rc_2d_shadows` and `_rc_unshadowed` siblings, are `production_model.frag` with `BTBH_COVER` (a fourth uniform
    buffer, b3: the two layers, 128 bytes, pushed before a pass's first covered batch); `production_cover.hlsli` is
    new. 96 shaders. The 90 before compile to the same SPIR-V, byte for byte, as 0.18.0-distortion's. A batch whose
    layer is on, and a still-ice batch, draw with the cover variant of the shader the frame picks, on pipelines of
    their own. Every other batch, a batch whose layer is off included, draws with the shaders and pipelines it had.
    `btbh_gpu_window_scene_prewarm` makes both for a batch with a bit, and the cover variant's for still ice. A frame
    that draws a covered or still-ice batch where the cover variant is missing (shaders from before 0.18.0) or doesn't
    name the cover's block fails, naming the file.
  - **Debug:** `BTBH_DEBUG_COVER=1` draws c in place of a covered pixel's colour (red the first layer, green the
    second).
- **Still ice** (RFC 0020, `BTBH_GPU_SCENE_HAS_SURFACE_ICE`; v2's frozen rivers): **`BTBH_GPU_SCENE_SURFACE_ICE`** (12;
  the count is 13), a case of the surface variants in the cover variants of the scene shader. Plates in a world-space
  Voronoi pattern parted by bevelled cracks that catch the light, a tilt per plate, a finer craze of hairline cracks,
  frost in patches; the surface's colour lifted in the cracks and frost; its own roughness (clear 0.06 by default, frost
  0.6: the batch's roughness factor doesn't scale it), so SSR reflects the city in the clear plates. Thin cracks fade
  out rather than alias, the craze too as a pixel outgrows it; the border distance is the nearest border's (a second
  pass over the neighbours), so the cracks don't notch where three plates meet. `surface_parameters0`: plate size, crack
  width, the lift, plate tilt; `surface_parameters1`: frost share and patch size, the two roughnesses; zero values
  default; refused when not finite, negative, or a share or roughness past 1. Drawn with the cover variants, so it needs
  this release's shaders (checked as for the cover).
  - **Tests:** `btbh_gpu_cover_test` (the structs' layout, the setter's checks, the CPU reference
    `src/gpu/btbh_gpu_cover.h`: the block, the facing, the noise and its gradient, the relief, MUD's puddles, the ice's
    plates, cracks and frost) and `btbh_gpu_scene_cover_smoke` (identity without a cover or with layers at amount 0;
    SNOW, SAND, MUD, COARSE, the second layer, `normal_influence` and the debug view against the CPU reference, pixel by
    pixel, also under each shadow set and with noise finer than a pixel; the roughness, occlusion and normal the
    screen-space passes read and the albedo the radiance cascades read; SSR on a glossy floor gone under rough snow;
    see-through batches; still ice unlit and lit; runs (a bit whose layer is off joins a run of batches without one)
    and the run verifier; scene views; a render into a target; prewarm with and without the bits; refusals; cover
    variants without the block or missing), also run as `btbh_gpu_scene_cover_smoke_runs_verify`. The native test also
    checks the far coverage against the near mean, the craze's fade, and the border distance against an exact one;
    the order test the run key's cover cases. The smokes'
    presents take `BTBH_SMOKE_COVER=1` (a cover that lays nothing and the bit on every batch that may take one) for the
    identity runs; the frame bench takes the modes `cover-off`, `cover-bits`, `cover-full`, `cover-coarse` and
    `cover-ice`. `btbh_gpu_phase2_shader_test` checks the cover variants' reflection (16, 15 and 10 samplers, four
    uniform buffers) and the scene shaders' three.

### Known
- **Distortion, not run on Metal:** its shaders build to MSL (and the Mac's metallibs come from its `check.sh`); the
  smoke runs on Windows/Vulkan only.
- **Distortion under FSR 3** marks displaced pixels reactive by refraction's rule; whether a growing ring or boiling
  haze leaves trails in v2's scenes is v2's check at 4K High and Medium (`BTBH_DEBUG_MOTION_VECTORS=2`, RFC 0018
  decision 4).
- **Distortion is not depth-tested** (RFC 0018 decision 8): what stands in front of a source is displaced with the rest,
  bullets too (decision 3).
- **The cover costs more than RFC 0020 estimated:** over the frame bench's whole city, 0.33 ms on the main pass with
  noise and relief and 0.23 with `COARSE` at 4K (the estimate was 0.10 and 0.05), 0.09 and 0.06 at the Deck preset
  (0.016 estimated; 7 % of its 1.3 ms frame). v2's own cost log on its ice stage decides where `COARSE` goes.
- **A host that turns a layer on mid-game** makes the cover variants' pipelines at that frame unless it prewarmed with
  the bits on its batches (the lazy creation log names them).
- **The cover on skinned, lifted and table batches** is drawn through pipelines picked as the plain ones are, but no
  smoke draws them covered; nor does one pan a camera over the ice at the Deck preset's size for crack aliasing.
- **Cover and ice, not run on Metal:** their shaders build to MSL (the Mac's metallibs come from its `check.sh`); the
  smoke runs on Windows/Vulkan only.

### Measured
Screen-space distortion, on `feature/0.18.0-distortion` with the review's fixes (Windows, Vulkan, RTX 3070 Ti):
`check.ps1` 50/50 (the 48 and the two new tests; 90 shaders), the Swift suite 306 tests (2 skipped, 0 failures),
identity against 0.16.0's build in the four modes: 421 images a mode, 0 px different, 0 run-verify mismatches, the same
through `present_views` with one view and with `BTBH_SMOKE_DISTORTION=1` (the flag and two sources that draw nothing),
and in plain and verify with the cost log and its pass frames (54 frame lines and 8 pass frames each, none with
`distortion_ms`); the views smoke passes in the four modes and HDR's smoke with the rest. `btbh_gpu_distortion_test`
checks the fold clamp at 2.2 million pixels of 84 cases: each colour's Jacobian determinant stays above 0 (the lowest
0.010), and 2.5 times the clamp folds a flat disc (-0.26). In `btbh_gpu_scene_distortion_smoke` the field read back
matches the CPU reference within 0.023 px at every covered texel (peaks 1.2-9.4 px) and the frame the undisplaced one
resampled within 1 level, for 13 cases of every shape and mode; with the split, a disc far from the line leaves the band
by it byte for byte (3,946 pixels changed elsewhere), and one just past the line on the other view's side draws nothing
and changes no pixel; FSR 3's reactive mask matches min(1, |d| / 6) x 0.8 to the level (1,254 pixels).
The distortion's cost (the frame bench on the first commit, before the review's fixes, which change no pass's work on
the GPU: the clamp and the culling run in the pack, 57 microseconds of CPU for 240 sources in two views; under the
machine's perf lock, 08:20 to 08:23; four windows interleaved over 120
rounds; medians with the 10th and 90th percentiles; `dist-typical` covers 15 % of the frame, `dist-worst` 91 % at 1.8
layers, both with v2's bloom as is `dist-none`):
- **The Deck preset** (960 x 600 to 1280 x 800, FSR 1, HBAO, FXAA): a frame 1.432 ms (1.396-1.482) with no source,
  1.432 (1.395-1.517) with the flag alone, 1.438 (1.407-1.500) typical, 1.451 (1.415-1.512) worst; `post` 0.279, 0.280,
  0.287 and 0.298 ms.
- **4K High** (2560 x 1440 to 3840 x 2160, FSR 3): a frame 5.475 ms (5.429-5.694), 5.476, 5.495 and 5.469 (within
  noise); the source pass 0.010 ms (-0.012-0.034) typical and 0.051 (0.027-0.075) worst, the composite 0.072, 0.080 and
  0.105 ms.
- So about 0.01 / 0.02 ms (typical / worst) at the Deck preset and 0.02 / 0.08 ms at 4K here, under RFC 0018's
  estimates; nothing measurable without a source.

The cover and still ice, on `feature/0.18.0-cover-ice` with distortion's review fixes merged (Windows, Vulkan, RTX 3070
Ti):
- **Checks:** `check.ps1` 53/53 (the 50, `btbh_gpu_cover_test`, `btbh_gpu_scene_cover_smoke` and its `_runs_verify`;
  96 shaders) and the Swift suite 306 tests (2 skipped, 0 failures).
- **Identity** against 0.16.0's build in the four modes (plain, shared meshes, no runs, runs verified): 421 images a
  mode, 0 px different, 0 run-verify mismatches. The same through `present_views` with one view, with
  `BTBH_SMOKE_COVER=1` (a cover that lays nothing and the bit on every batch that may take one), and in plain and
  verify with the cost log and its pass frames (54 frame lines and 8 pass frames each). The views smoke passes in the
  four modes, and so do HDR's and distortion's smokes.
- **The cover variants:** the 90 shaders built before compile to 0.18.0-distortion's SPIR-V byte for byte.
- **The cover smoke:** each pattern's frame within 1 level of the CPU reference at every pixel (noise finer than a
  pixel too; the debug view within 3), the targets' roughness within 0.001 and normal within 0.008, the ice within 1
  level. A bit whose layer is off draws in as many runs as no bit, and the same frame.
- **The native test:** the far coverage within 0.025 of the near mean at every footprint (the noise-free line was 0.22
  off), MUD's far wet roughness within 0.005, the craze's largest step 0.006 over a footprint sweep (it was 0.6), and
  the crack distance within 6e-8 of the exact one at 50,631 points near a border.
- **A prewarm** with the bits and still ice (the layers off) leaves nothing to make for a first frame with the layers
  on or off.

The cost (the frame bench under the machine's perf lock, 10:39 to 10:40, with the review's fixes; five windows
interleaved over 80 rounds; v2's snow at its starting values on every kit piece and the ground; the main pass paired by
round against the cover off on 0.18.0-distortion's shaders; medians with the 10th and 90th percentiles):
- **The cover off:** with the bits set, the main pass moves -0.002 ms (-0.023..+0.015) at the Deck preset and -0.003
  (-0.040..+0.031) at 4K High; without them the shaders are the same bytes. The first build, with the branch in the
  shared shaders, measured +0.0014 (-0.017..+0.051) and +0.014 (-0.044..+0.126), hence the variants.
- **The Deck preset** (960 x 600 to 1280 x 800): a frame 1.294 ms (1.275-1.325) off, 1.391 (1.354-1.453) full, 1.361
  (1.330-1.416) `COARSE`, 1.302 (1.283-1.338) ice; the main pass +0.087 ms (+0.057..+0.140) full, +0.057
  (+0.037..+0.120) `COARSE`, +0.006 (-0.013..+0.024) ice.
- **4K High** (2560 x 1440 to 3840 x 2160): a frame 5.243 ms (5.179-5.313) off, 5.621 (5.587-5.812) full, 5.495
  (5.459-5.697) `COARSE`, 5.275 (5.221-5.449) ice; the main pass +0.325 ms (+0.284..+0.417) full, +0.225
  (+0.190..+0.310) `COARSE`, +0.023 (-0.013..+0.069) ice.
- So the cover costs nothing when off, and over a fully covered city 0.09 ms (`COARSE` 0.06) at the Deck preset and
  0.33 ms (0.23) at 4K: three to five times RFC 0020's estimates (Known). The early-out for faces past the reach took
  about 0.1 ms off 4K (the first build: +0.432 and +0.309) and nothing measurable off the Deck preset (+0.086 and
  +0.062). The ice costs 0.01-0.02 ms, as estimated.

## [0.17.0] — 2026-11-28

0.17.0: HDR output, which the owner asked Be The Bullet Hell v2 for after its seventeenth play-test (RFC 0017 phase 1).
A window stays SDR until its host calls `btbh_gpu_window_set_hdr` (Off, Auto or Force, with peak and paper white in
nits); then the frame is RGBA16F after the unchanged SDR tone map, highlights above its knee are lifted toward the peak,
and an encode pass writes HDR10 (PQ) or scRGB with the UI at paper white. A host that never calls it gets every frame
byte for byte 0.16.1's, with no new pipeline or wait. Shaders: rebuild them. 86 are built (0.16.1's 79, whose SDR bytes
are unchanged, and 7 new ones a game adds to its list). Not yet seen on a real HDR display: the Steam Machine run with
the owner (`docs/handoff/v2-hdr-steam-machine-test.md`) feeds phase 2 (0.17.x).

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 48/48 (0.16.1's 46, the HDR test
and the HDR smoke), the Swift suite 306 tests (2 skipped, 0 failures), and identity against 0.16.1 in four modes (plain,
shared meshes, no runs, runs verified): 421 images a mode, 0 px different, 0 run-verify mismatches, the same through
`present_views` with one view and with the cost log and its pass frames on; the views smoke passes in the four modes.
HDR offscreen, simulated, against a CPU reference of every curve: HDR10 within 0.56 of a 10-bit code, scRGB within
0.001, the gain within 0.19 %, peak equal to paper white the SDR picture within a code, the toggle making no pipeline
after its first round. Its cost at 4K, simulated: +0.28 to +0.30 ms of GPU. An independent review found nothing serious;
its eight findings were fixed before the candidate.

Be The Bullet Hell v2's test of the candidate (`cfd10eb2`; Windows, Vulkan, RTX 3070 Ti, under the perf lock) passed
everything it could test here, and v2 adopts it. HDR off: `shaders-170` (86) all in its list, no pipeline after frame 1
at High by day and night or on the Deck preset, its nine pixel scenes with no stable change, 869 tests and its golden
hashes pass, and a two-player replay from 0.16.1 plays the same. HDR on, simulated, and back: seven switches in 2,400
frames at High and on the Deck preset, 0.2-1.7 ms each, nothing created after frame 1 beyond SDR's, a switch while
paused rebuilding the backdrop, and a backdrop in the frame format keeping its highlights. Its cost in a stage-3 fight:
4K High (FSR 3 at 0.67) 8.147 to 8.249 ms a frame, the Deck preset 1.631 to 1.707; the 4K GPU 7.51 to 7.96 ms, of which
the encode and the simulated blit (absent on a real display) are 0.34. v2's Display row (HDR Off, or On as Auto; Off by
default until the owner's Machine run), its calibration panel (paper white 80-400 nits, peak Auto or 400-4000) and the
reasons beside the row are built on it.

### Added
- **HDR output** (RFC 0017 phase 1, `BTBH_GPU_HAS_HDR_OUTPUT`; asked for by Be The Bullet Hell v2 after the owner's
  seventeenth play-test, on a 4K TV and the Steam Machine). A window is SDR until its host turns HDR on; SDR frames are
  byte for byte 0.16.1's (below).
  - **API:** **`btbh_gpu_window_set_hdr`** with **`BTBHGPUWindowHDRSettings`** (32 bytes: a mode, a composition, paper
    white and peak in nits), **`btbh_gpu_window_hdr_state`** with **`BTBHGPUWindowHDRState`** (224 bytes: what SDL
    reports, whether HDR is available, what is in use, why not), **`btbh_gpu_window_hdr_describe`** (one log line),
    **`BTBHGPUHDRMode`** (off, auto, force), **`BTBHGPUHDRFallback`**, `BTBH_GPU_HDR_DEFAULT_PAPER_WHITE_NITS` (203),
    `BTBH_GPU_HDR_DEFAULT_PEAK_NITS` (1000), `BTBH_GPU_HDR_DESCRIBE_CAPACITY` (512).
    `BTBHGPUSwapchainComposition` gains `BTBH_GPU_SWAPCHAIN_HDR10_ST2084` (2) and
    `BTBH_GPU_SWAPCHAIN_HDR_EXTENDED_LINEAR` (3), appended. `BTBHGPUPlatformSnapshot.hdr_changed` takes its first
    reserved byte (offset 47; the size stays 56).
  - **Captures and read-backs:** **`btbh_gpu_window_render_target_create_ex`** with
    `BTBH_GPU_RENDER_TARGET_FRAME_FORMAT` (a target in the frame format, RGBA16F while HDR is on: v2's pause backdrop)
    and **`btbh_gpu_window_readback_presented_frame_rgba16f`**. `capture_pending_scene_texture` gives the frame format;
    `copy_pending_scene_texture` copies the same format, blits an SDR frame into an RGBA16F colour target, and folds an
    HDR frame's highlights under paper white into an SDR target. The RGBA8 read-back of an HDR frame is clamped at paper
    white.
  - **The tone map:** the scene is tone mapped and graded exactly as in SDR (the LUT never sees a value above 1), then
    a gain lifts highlights toward the peak: 1 at and below the tone map's knee (0.6 of the SDR curve's output, 0.76 for
    PBR Neutral), C1 there, toward peak / paper white, from the scene's heat (exposure times its largest channel); the
    SDR hue kept. At peak = paper white the HDR picture is the SDR one. `BTBH_GPU_HDR_KNEE` and `BTBH_GPU_HDR_SHOULDER`
    tune it.
  - **The frame:** while HDR is on the window's post tail, the canvas's screen passes and the frame are RGBA16F,
    sRGB-encoded with highlights above 1; an encode pass writes HDR10 (BT.2020, PQ, dithered at 10 bits) or scRGB
    (linear, 1.0 = 80 nits; Apple's EDR: 1.0 = the system's SDR white), decoding the SDR range with gamma 2.2 at paper
    white. The UI shows at paper white. Render targets and `render_to_target` stay SDR. The renderer picks HDR10, else
    extended linear (extended linear first on Apple).
  - **Availability and changes:** HDR is available where the swapchain offers an HDR composition and the OS reports HDR
    (under Wine/Proton the swapchain alone: gamescope offers HDR only while its output is HDR; on Apple a headroom above
    1). Auto follows SDL's HDR and display events at the next frame's start, and asks SDL again there once a second
    (every frame while a change is pending) for lists that change with no event. A swapchain that loses its HDR
    composition, or fails 3 acquires in a row in HDR, drops those frames and goes on in SDR (fallback `lost`, logged);
    an encode pass that can't be made sends the window to SDR at the next frame (fallback `switch_failed`, logged), and
    no HDR swapchain is ever given unencoded values. A frame's paper white and peak are latched at its start: a change
    of nits reaches the next frame and raises no `hdr_changed`. A switch waits for the GPU once and resets the temporal
    history; switching back and forth makes nothing anew after the first time (two classes of the post tail's
    pipelines). `set_hdr`, and the window's scene prewarm while HDR is on, make the frame texture, the encode and fold
    passes and the canvas's RGBA16F pipelines; the prewarm makes the HDR post tail.
  - **Shaders:** seven new built files: `production_post_hdr.frag`, `production_tilt_shift_hdr.frag`,
    `production_lut_hdr.frag`, `production_cas_hdr.frag`, `production_upscale_fsr_rcas_hdr.frag` (their SDR sources
    with `BTBH_HDR_OUTPUT`), `production_hdr_encode.frag` and `production_hdr_fold.frag`; and `production_hdr.hlsli`.
    The SDR sources gain preprocessor blocks only. 86 shaders are built (0.16.1's 79 and the seven new); the 79's SPIR-V
    is byte for byte 0.16.1's, and so is their MSL, but for an atomic buffer index SPIRV-Cross numbers differently in
    three FSR 3 compute shaders whose SPIR-V is unchanged (they don't build for Metal, which runs FSR 1).
  - **Debug switches** (read at the claim): `BTBH_GPU_HDR_LOG=1` (the HDR line at the claim and every change),
    `BTBH_GPU_HDR=off|auto|force|hdr10|scrgb`, `BTBH_GPU_HDR_NITS=<paper>,<peak>`, `BTBH_GPU_HDR_SIMULATE=hdr10|scrgb`
    (the HDR path with the swapchain left SDR, encoding into a simulated swapchain: how HDR is tested on an SDR
    display), `BTBH_GPU_HDR_DITHER=0`, `BTBH_GPU_HDR_DEBUG=heat`.
  - **Tests:** `btbh_gpu_hdr_test` (the curves on the CPU, `src/gpu/btbh_gpu_hdr.h`, huge and infinite heat, and the
    structs' layout) and `btbh_gpu_hdr_smoke` (simulated HDR10 and scRGB: the encode against the CPU, the gain, P = 1
    against SDR, the toggle, a change of nits during a frame, Auto with and without SDL events, an encode that can't be
    made, refusals, captures, copies, the tail at an exposure past the largest half). The views bench takes
    `BTBH_VIEWS_BENCH_SHOWN=1` and prints its CPU frames.
  - **The Steam Machine test** v2 deploys and the owner runs: `docs/handoff/v2-hdr-steam-machine-test.md`.

### Known
- **SDL 3.4.2 sends no HDR metadata** (it never calls `vkSetHdrMetadataEXT`); `metadata_set` stays 0 and the TV uses
  its own or gamescope's values.
- **SDL 3.4.2 doesn't update a window's HDR properties when it moves to another display** (SDL issue #16068, fixed for
  3.6.0): `os_hdr_enabled`, `sdr_white_level` and `hdr_headroom` may be the old display's; `available` follows the
  swapchain's colour spaces there.
- **Under Proton, SDL reports HDR only with `DXVK_HDR=1`, and an SDR white of 80 nits** (Wine has none); the renderer
  trusts the swapchain there and paper white defaults to 203.
- **gamescope fixes the HDR colour spaces when the surface is made:** HDR turned on in SteamOS while the game runs
  probably needs a restart (the Machine test's step 6 decides whether phase 2 adds a surface re-make).
- **Not run on an HDR display:** this PC's monitor connection has no HDR. Everything above is verified offscreen
  (simulated) on Windows/Vulkan; Metal compiles only; the Steam Machine path is researched, not run.
- **FSR 3 keeps its LDR build** and receives values up to the tail's peak in HDR; whether highlights ghost is phase 2's
  check on real content.
- **An additive canvas batch whose sum passes 1** shows above paper white in HDR (no 8-bit clip).

### Measured
The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on `feature/0.17.0-hdr`: `check.ps1` 48/48 (the 46 and the two new
tests), the Swift suite 306 tests (2 skipped, 0 failures), and identity against 0.16.0's build (one-view images equal
0.16.1's) in four modes (plain, shared meshes, no runs, runs verified): 421 images a mode, 0 px different, 0 run-verify
mismatches; the same through `present_views` with one view (`BTBH_SMOKE_PRESENT_VIEWS=1`), and in plain and verify with
the cost log and its pass frames (`BTBH_GPU_COST_LOG=1 BTBH_GPU_COST_PASSES=1`; 1,425 and 1,427 `BTBH_GPU_COST` lines);
the views smoke passes in the four modes.

HDR, offscreen (`BTBH_GPU_HDR_SIMULATE`; this PC's monitor connection has no HDR), in `btbh_gpu_hdr_smoke`:
- **The encode** against the CPU reference, every pixel: HDR10 within 0.56 of a 10-bit code (dither off), scRGB within
  1e-3 relative (halves), at P = 1 and P = 1000/203.
- **The gain:** the P = 4.93 frame over the P = 1 frame, in display light, is the CPU gain of the heat the output pass
  wrote: within 0.19 % over 8,089 lifted pixels; no value at or below the knee moved.
- **P = 1 against SDR,** no anti-aliasing or upscaling: within 1 code (12,451 channels one apart: SDR's dither). The
  identity smokes forced into simulated HDR at P = 1: of 54.6 million channels 97.8 % equal, 2.0 % one apart, 0.25 %
  more (up to 43 codes, on edges of the prewarm smoke's SMAA and FSR 1 frames: the tail filters unquantized values);
  render-to-target and canvas-target scenes byte for byte.
- **The toggle:** SDR and HDR 10 times with a prewarm after each switch: no pipeline made after the first round, every
  SDR frame the first one's to the byte. Auto followed a simulated OS change both ways at the next frame's start.

The cost at 4K (the views bench's city, 3840 x 2160, its window shown so that the canvas and the encode run; under the
machine's perf lock, 04:34:52 to 04:39, pairs interleaved, 3 runs a side, 228 frames each; medians with the 10th and
90th percentiles). GPU by the cost log, CPU the scene present's (36 frames a side):
- **SMAA medium:** a frame 7.860 ms (7.801-7.939) in SDR, 8.159 (8.112-8.267) in HDR: +0.30 ms. `post` 0.969 and 1.011;
  `ui` 0.155 and 0.427 (the scene's blit into the RGBA16F frame, the encode, and the simulation's extra blit to the SDR
  image). CPU 0.414 ms (0.384-0.451) and 0.425 (0.371-0.484).
- **FSR 3 at scale 1** (v2's 4K High): 10.971 ms (10.934-11.014) and 11.247 (11.210-11.321): +0.28 ms. `post` 3.506 and
  3.546; `ui` 0.174 and 0.429. CPU 0.476 (0.444-0.564) and 0.489 (0.421-0.577).
- So HDR costs about 0.3 ms at 4K here (3-4 %), below the RFC's estimate of 0.5-0.7; a real HDR swapchain has no extra
  blit, so somewhat less.

## [0.16.1] — 2026-11-28

0.16.1: the reflections by the split line that Be The Bullet Hell v2 asked for after its 0.16.0 test, and RFC 0015
phase 1a, the frame thread's groundwork; no API change, nothing to set. A split's reflections fade within 24 render
pixels of the line, not 1/12 of the frame, and their march ends just before the line instead of missing what lies
behind near it; the SSAO's denoise keeps its taps off the band on a diagonal. The presents read the window once,
through a frame context, and the canvas present runs in three steps. Every frame with one view is byte for byte
0.16.0's. Shaders: rebuild them. 79 are built; 2 changed (`production_ssao_resolve.frag`,
`production_ssao_denoise.frag`), their pictures with one view not.

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 46/46, the Swift suite 306
tests (2 skipped, 0 failures), and identity against 0.16.0 in four modes (plain, shared meshes, no runs, runs
verified): 421 images a mode, 0 px different, 0 run-verify mismatches, the same through `present_views` with one view
(`BTBH_SMOKE_PRESENT_VIEWS=1`) and with the cost log and its pass frames on; the views smoke passes in the four modes,
its split chains now reflecting. Both branches were reviewed; every finding was fixed before the candidate.

Be The Bullet Hell v2's test of the candidate (`54f9be3c`; Windows, Vulkan, RTX 3070 Ti, under the perf lock) passed all
four asks, and v2 adopts it. A clean build with `shaders-161` (79: 77 as 0.16.0's, the two changed) makes no pipeline
after frame 1 at High by day and night or on the Deck preset. With no split its pixels are 0.16.0's within its noise
(six 1600 x 900 scenes with no stable change; three 4K FSR 3 scenes 344-2,469 px at 2 levels or less against 0.5-1.9
million px from run to run), its golden hashes pass, a two-player replay from 0.16.0 plays the same, and its 697 crate
tests pass. Split at 4K High, the facades by the line keep their reflections: the second view's glass reflects up to the
divider where 0.16.0 left it dark, only glass changed (93-97 % of the changed pixels within 256 px of the line), and no
hard edge or flicker shows at or past the divider in its four pairs by day and night. Its frame went from 9.06-9.40 ms
to 9.17-9.49 at native size and from 6.12-6.13 to 6.14-6.21 at 67 %, where SSR took 0.42 ms and then 0.43. On the Deck
preset nothing moved: a stage-3 fight 1.612-1.644 ms against 1.618-1.622, the split 1.61-1.63 and one view 1.67 on both,
every CPU phase of the renderer within 0.005 ms.

### Changed
- **The scene and canvas presents read the window through a frame context, and the canvas present is in two halves**
  (RFC 0015 phase 1a; no API change, nothing to set). Phase 1b encodes a frame on a thread of the renderer's while the
  window's thread keeps the window and the swapchain; this is what it needs first, done with no thread.
  - **What a present read from the window, the call that presents now reads once and passes in** (an internal
    `BTBHGPUFrameContext`, filled by `btbh_gpu_window_frame_context_fill`): the drawable size
    (`SDL_GetWindowSizeInPixels`: the frame's output size and FSR 3's), the logical size (`SDL_GetWindowSize`: the
    canvas's projection of its screen passes) and the swapchain's format (`SDL_GetGPUSwapchainTextureFormat`: the post
    chain's last targets and pipelines, the canvas's pipelines, its target passes' check and a read-back frame). The
    window's presents (`present_instances`, `_with_visibility`, `present_views`), the renders into targets, the four
    prewarms, the canvas present and `present_clear` fill it with those queries; the present paths make none of their
    own any more (two size queries and nine format queries in the scene, a size query and three format queries in the
    canvas). Still asking: `present_clear` reads the window's sizes for its report after its submit (and when
    minimized), and `capture_pending_scene_texture`, `copy_pending_scene_texture` and `render_target_create`, which run
    between presents, ask for the format themselves. A read-back frame's format is now read before the swapchain is
    acquired, as every other format query was.
  - **`btbh_gpu_window_canvas_present`'s body is split.** The draw half records the pending scene's blit, the
    vertices' upload and the passes into a command buffer and a target; the present half acquires the command buffer
    and the swapchain image before it, and blits a read-back frame into the image and submits after it. Unthreaded
    they run in that order, the swapchain acquired first as before, so the GPU's work is unchanged; a failure drops
    the frame and reports as it did.
  - **Every image is byte for byte 0.16.0's:** identity against 0.16.0's build in four modes (plain, shared meshes, no
    runs, runs verified), 421 images a mode, 0 px different, and the same through `present_views` with one view
    (`BTBH_SMOKE_PRESENT_VIEWS=1`); 0 run-verify mismatches; the views smoke passes in the four modes. `check.ps1`
    46/46 (79 shaders, none changed); the Swift suite 306 tests (2 skipped, 0 failures).
- **Scene views: a reflection fades within 24 render pixels of the line between two views, not 1/12 of the frame**
  (`production_ssao_resolve.frag`; shaders: rebuild). Asked for by Be The Bullet Hell v2, whose test of 0.16.0 found the
  fade wide at 4K: a hit within 1/12 of the frame of the line faded, 320 px across a vertical line at 4K where v2's
  divider covers 8 px each side, so the facades by the line lost their reflections in a broad strip. The width is now
  fixed in render pixels, the same at any resolution, and measured from the view's edge (its half widened by a quarter
  of a render pixel toward the other view, as 0.16.0 draws it: the edge lies a quarter pixel past the line): a hit fades
  from whole 24 render pixels from the edge (23.75 from the line) to nothing at the margin, where the march stops. 24 is
  three times what v2's divider covers each side at 4K (4.5 times at its Auto render scale of 0.67), so what shows past
  the divider is a ramp, not a cut.
  - **The margin** is 0.5 + |nx| + |ny| render pixels inside the view's edge, n the line's unit normal in render
    pixels: exactly 1.5 for an upright or level line (1.25 from the line), 1.87 at 30 degrees, 1.91 at 45. A bilinear
    read there (the depth, the normals, the scene's colour, the rough reflections' blur taps) takes nothing the other
    view drew: the band both views draw reaches 0.5 inside the edge, and a read's four texels lie within a pixel of it
    each way. 0.16.0's 1.5 everywhere let a read on a diagonal weigh up to 7.7 % of a texel in the band at 30
    degrees, 8.6 % at 45; with the last step (below) every ray that reaches the line reads there.
  - **The march's last step:** so that the narrow fade never ends in a cut, a step that would reach the line now ends
    at the margin (its filtered reads stay on the view's half) and is the march's last. 0.16.0 broke off there as at the
    screen's edge, missing a surface the ray passed behind within a step of the line (tens of pixels at 4K), which the
    wide fade hid. In the views bench's city at 4K, split vertically, the last step adds what the narrow fade alone left
    out to 3,146 pixels by more than 4 levels (504 by more than 16, up to 51), 8 to 512 px from the line. The screen's
    edge, its fade and its march are as they were.
  - **Measured** in that city at 4K (`BTBH_VIEWS_BENCH_SSR=6`, below; no bloom) against its two cameras' one-view frames
    joined at the line. Split vertically, row by row: the split keeps 90 % of their reflection from 47-64 px of the line
    (medians over 1,650-1,840 rows, each side), where 0.16.0 needed 272-299, and half from 41-61 px (146-171). Split at
    30 degrees, by distance along the line's normal (the median over the pixels at each distance): 90 % from 16-28 px,
    where 0.16.0 needed 248-252, and half from 4-24 px (112-132); against the fixed 1.5 margin the diagonal's margin
    changes 7,323 pixels, 290 by more than 4 levels (up to 58), and the vertical split not at all. Most of what is left
    by the line is reflections whose rays cross it, which no fade keeps.
  - A clip normal small enough that its length per render pixel flushes to zero (absurd but accepted) divides by no
    zero: the divisor is held at 1e-30 or more, which leaves every other normal's result as it was.
  - **One-view frames are byte for byte 0.16.0's:** their plane is zero, and neither the fade, the margin nor the last
    step changes anything there. `check.ps1` 46/46; identity against 0.16.0 in the four modes (plain, shared meshes, no
    runs, runs verified): 421 images a mode, 0 px different, 0 run-verify mismatches, the same through `present_views`
    with one view (`BTBH_SMOKE_PRESENT_VIEWS=1`); the views smoke passes in the four modes.
- Tests: the views smoke's split chains (the HBAO or SSAO with SSR) set `SSR_SURFACE_REFLECTIVITY` and
  `SSR_FACING_HITS`, as v2 does, so its splits test reflections (see Fixed). A split's faults now reach 24 px from the
  line at 320 x 180 (the limit is 48; 6 px while nothing reflected), and the taps' control, the HBAO's darkening, has a
  chain of its own without SSR. The views bench: `BTBH_VIEWS_BENCH_DUMP=<dir>` writes its band's frames,
  `BTBH_VIEWS_BENCH_BAND=diagonal` measures the diagonal split, and `BTBH_VIEWS_BENCH_SSR=<n>` (n positive) shows its
  reflections, intensity n with v2's two flags; otherwise its frames keep intensity 0.5 without them, as timed.

### Fixed
- **0.16.0's figures for the reflections' cost in the views bench timed only their early exit.** Nothing in the bench
  set `SSR_SURFACE_REFLECTIVITY`, so without the radiance cascades every surface counted as unlit and the reflections
  returned before marching. That covers its 4K numbers' SSR and the cost log's `ssr_ms` in 0.16.0's entry (0.21 ms in
  its example and its Measured, put down there to matte boxes). Be The Bullet Hell v2's 0.70-1.49 ms on its facades is
  the real cost. The views smoke's split chains had the same gap, and nothing tested the reflections by the line; they
  now reflect (Tests, above).
- **Scene views: the SSAO's denoise keeps its taps off the band by the line on a diagonal** (`ssao_enabled` 1;
  `production_ssao_denoise.frag`, shaders: rebuild). Its eight taps read the half-size occlusion bilinearly, and were
  held 1.5 half-size texels inside the view's edge on any line, so on a diagonal a tap could weigh up to 8.6 % of a
  texel the other view drew. They take the reflections' margin, 0.5 + |nx| + |ny|, in half-size texels: upright and
  level lines are byte for byte as before (exactly 1.5). The SSAO's other reads, and every read of the HBAO's passes,
  take texel centres, each tested on its own, so they never reached the band. In the views smoke, the diagonal by the
  line with the SSAO changes in 102 pixels by one level, and nothing else.

### Known
- On a reflection's first step the march may refine back toward the ray's origin, which isn't tested against the band:
  a shaded pixel within the margin of the line (about 2 render pixels, under any divider) can read what the other view
  drew there.

### Measured
The frame context (above), under the machine's perf lock (23:30:00 to 23:33:03, the CPU 1-2 % busy), on an RTX 3070
Ti (Vulkan), 0.16.0's build against its branch's, a process a turn, interleaved (0.16.0, this, this, 0.16.0, ...).
Medians, with the 10th and 90th percentiles:
- **The frame bench** (the Deck preset's city: 2,001 draws, 2.2 million triangles, 960 x 600 to 1280 x 800 with FSR 1,
  HBAO, FXAA), 6 pairs of 30 rounds of 8 frames. GPU, by the cost log: a whole frame 1.285 ms (1.270-1.312) against
  1.287 (1.271-1.315), 552 frames each, each process's median 1.277-1.290 against 1.278-1.298; of the split frames
  `main` 0.830 against 0.831, `post` 0.177 both, `ui` (the canvas) 0.052 both. CPU (`BTBH_FRAME_BENCH_CPU=1`, 1,440
  frames each): the scene present's call 0.586 ms (0.531-1.910) against 0.560 (0.529-1.937), its preparation 0.055
  both, its geometry encode 0.235 against 0.233. The present's lower median is its shadow encode's (0.256 against
  0.229 ms, at the 10th percentile 0.218 against 0.217), which this change doesn't touch.
- **The views bench** (its defaults: the 4K city, 22 rounds), 2 pairs, GPU ms a frame: one view through the present
  8.24 and 8.33 against 8.31 and 8.32, through `present_views` 8.26 and 8.35 against 8.30 and 8.32; split vertically
  7.44 and 7.52 against 7.49 and 7.49, diagonally 7.34 and 7.40 against 7.37 and 7.40; 0.15.0's way 12.26 and 12.36
  against 12.33 and 12.35 (vertical), 13.44 and 13.57 against 13.49 and 13.49 (diagonal). 0.16.0's two runs differ
  by more than either does from this build's. Neither bench times the canvas call on the CPU; what changes there is
  its queries, three a call (the drawable size's new) where it made the logical size's and a format query for each
  target pass.

## [0.16.0] — 2026-11-27

0.16.0: Be The Bullet Hell v2's split screen in one present, and three answers to its perf round of 2026-11-27, all
opt-in or invisible. **Scene views** (RFC 0014 phase 1) draw both players' cameras into the window's frame in one
present, each clipped to its half; **the cost log** times `ssao` and `post` per pass (`BTBH_GPU_COST_PASSES=1`) and
every render into a target, and `BTBH_SDL_DEBUG_INFO` puts SDL's debug info in its static lib; **bone palettes** cost
3-4 times less CPU for a new pose and a copy for one that comes back, with no API change. Nothing that existed changes
what it draws: every image of the renderer's smokes is byte for byte 0.15.0's. Shaders: rebuild them. 79 are built
(0.15.0's 78 and the new `production_post_view.vert`, which a game adds to its list); 11 changed (the five scene
vertex shaders write a clip distance, the six SSAO and HBAO shaders take the half's plane in words that were zero),
their pictures not.

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 46/46 (0.15.0's 44, the views
smoke and the animation sampler test), the Swift suite 306 tests (2 skipped, 0 failures), and identity against 0.15.0
in four modes (plain, shared meshes, no runs, runs verified): 421 images a mode, 0 px different, 0 run-verify
mismatches, the same through `present_views` with one view (`BTBH_SMOKE_PRESENT_VIEWS=1`) and with the cost log and
its pass frames on; the views smoke passes in the four modes. Each of the three branches was reviewed; every finding
was fixed before the candidate. Its 4K bench (the views bench's city, HBAO, SSR, bloom, SMAA, two sun maps at a period
of 2; quiet, under the machine's perf lock; GPU medians of 40 rounds of 8 frames): one view 8.18 ms through the present
and through `present_views`; split by `present_views` 7.39 ms vertically and 7.28 on a 30-degree diagonal (7.59 and
7.50 with the second view's own sun map), against 12.10 and 13.29 for 0.15.0's way (a present, a target view grown
96 px, composed), 39 and 45 % less, with the calls' CPU from 0.51-0.59 ms to 0.25.

Be The Bullet Hell v2's test of the candidate (`ba14f939`; Windows, Vulkan, RTX 3070 Ti, under the perf lock) found
nothing broken, and v2 adopts it. A clean build with `shaders-160` (79: 67 as before, 11 changed, and the new one in its
list) makes no pipeline after frame 1 at High by day and night or on the Deck preset. With no split its pixels are
0.15.0's within its noise on nine scenes, a two-player replay from 0.15.0 plays the same, and its golden hashes pass.
Split by `present_views` in place of its target view (frame ms, three interleaved rounds): at 4K High on Auto (render
scale 0.67 and FSR 3) 11.5-11.7 became 6.2-6.3 (one view 8.6-8.8; part of it is FSR 1 and SMAA in place of FSR 3); at 4K
High at scale 1 with SMAA, its perf round's case of 13.1 ms, 13.05-13.23 became 9.18-9.46 (one view 9.5-9.6), 29 % less
with no upscaler either way; on the Deck preset 2.23-2.24 became 1.60-1.63 (one view 1.68). Its per-view culling saves
0.5 ms at 4K and 0.26 on the Deck. The first split frame after `prewarm_views` at the stage's load creates nothing,
where 0.15.0 made 6 pipelines and 12 shaders. The line shows no AO band or seam, upright, level or diagonal, by day or
night; at night bloom reaches past its divider where its heat ray meets the line (above), and the reflections' fade by
the line looks wide at 4K. In the Deck preset's fights with the army the preparation's CPU fell from 0.136-0.166 ms to
0.074-0.085, its bone step from 1.6-2.0 % of the main thread to 0.5-0.6 %. Its pass frames in a boss fight at 4K High:
on Auto `main` 3.51 ms and `post` 2.79, of which FSR 3 2.34 (accumulate 1.29, at output size at either scale), SSR 0.70,
HBAO 0.52; at scale 1 `main` 5.83, SSR 1.49, HBAO 1.11, and FSR 3 3.36 of `post`'s 4.42. Its facades make SSR about
three times the bench's.

### Added
- **Scene views: two cameras in one present, each clipped to its half of the frame** (RFC 0014 phase 1,
  `BTBH_GPU_SCENE_HAS_VIEWS`): **`btbh_gpu_window_scene_present_views`** with **`BTBHGPUSceneView`** (144 bytes),
  **`BTBHGPUSceneViewReport`** (32), **`BTBH_GPU_SCENE_MAX_VIEWS`** (2), `BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET`,
  **`btbh_gpu_window_scene_prewarm_views`** and **`BTBH_GPU_SCENE_RC_FALLBACK_VIEWS`** (8, appended). Asked for by Be
  The Bullet Hell v2 for its local co-op split screen: with 0.15.0 its second player's view is a whole second scene
  (`render_to_target_view` into a target, laid over the frame), which prepares, uploads and encodes the scene twice and
  runs the post chain twice; at 4K High the split costs v2 13.1 ms against 10.2-10.4 for one view, with the second
  view at 0.67 of the size. Views draw both cameras into the window's frame in one present:
  - **What each view gives:** a camera, its half of the frame as a line in the window's pixels (`clip`, before
    `mirror_horizontal`; all zero for the whole frame with one view), its own `visibility` and `shadow_visibility` (with
    the call's), and an optional `lighting` read only for the sun map's matrix, the spot light with its map, the lamps
    and the point lights; every other lighting field is the call's.
  - **Once for the frame:** validation, preparation, bones, the upload, the targets, bloom, the LUT, CAS, tilt-shift,
    the output pass, SMAA or FXAA, the mirror and FSR 1.
  - **Per view, clipped to its half** (`SV_ClipDistance0` from the scene vertex shaders): its opaque sort, its opaque,
    transparent and refraction draws, in each pass one view after the other; and the passes that read the camera, as one
    pass with a clipped draw per view through the new **`production_post_view.vert`**: the SSAO or HBAO with their
    denoise and resolve, the reflections, the distance pass and the HDR composite. So the distance fog, the world-edge
    fade and the lit particles' fog read each view's camera, as v2 asked. The SSAO's and HBAO's taps on the other half,
    or in the band by the line (below), count for nothing, a reflection stops short of the line and fades within 1/12 of
    the frame of it, as at the screen's edge (0.16.1: within 24 render pixels).
  - **Shadow maps:** the secondary map, and an omni map, are the call's. A sun or spot map is shared by views whose
    matrices are equal byte for byte; else the second view has its own (and its own particle transmittance map), drawn
    with its camera's billboards and its `shadow_visibility`. In the update periods' order a view's own map comes right
    after view 0's, so at v2's sun period of 2 the two sun maps are redrawn on alternate frames: one map a frame.
  - **The line:** each half is widened by a quarter of a render pixel, so no pixel is drawn by neither view. A pixel
    whose centre lies within that of the line is drawn by both, the band by the line: none on a line along pixel edges,
    a column on one through pixel centres, about one pixel a row on a diagonal. There the nearer opaque surface shows
    and the screen-space passes that write a pixel take the second view's, but both views' transparent and additive
    surfaces blend into it, and the HBAO's occlusion (which darkens by blending) can darken it twice. The screen-space
    passes' reads leave the band out: each view's taps, at full and half size, come from pixels and texels it alone drew
    (3/8 of a render pixel or more inside its line). The anti-aliasing and FSR 1 reach across a few pixels and a
    refracting surface as far as it displaces, which v2's divider covers. Bloom reaches farther (a texel of its widest
    level is 1/64 of the frame): at 4K a bright source on the line lifts the other half by 29 steps 20 px from it, 7 at
    60 px and none by 120 px (v2's test, below), past v2's divider at night.
  - **Not with two views (phase 1):** the radiance cascades (off for the frame, `fallback_reason`
    `BTBH_GPU_SCENE_RC_FALLBACK_VIEWS`; once such a frame is drawn their history starts afresh, while a prewarm or a
    refused present keeps it) and FSR 3 (FSR 1 runs, `report.upscale_mode` says so; the next FSR 3 frame starts a new
    history). One view with a `clip` counts as a split.
  - **The report:** the frame's, as the present's (its draws are every view's); `view_reports` gives each view's
    draws, instances (each drawn batch once), the sun and spot maps it read (itself or view 0; `UINT32_MAX` without the
    shadow) and its sort's and encode's CPU time. Under `BTBH_GPU_COST_LOG`'s split frames a second view's geometry goes
    to passes of its own (`view1_main_ms`, `view1_transparent_ms`, printed only on such frames).
  - **Refused** with `BTBH_GPU_INVALID_ARGUMENT`, naming the view, the window left as it was: `views` NULL, 0 or more
    than 2 views, a camera not finite or not invertible, a `clip` not finite, two views without a line or one view's
    `clip` of (0, 0, c) with c not 0, a visibility byte above 1, an unknown flag, `reserved` set, an invalid `lighting`,
    a lifted batch (RFC 0012) that a view's `shadow_visibility` lets into its sun map (as the call's
    `directional_shadow_visibility` may not); and for a split, SPIR-V scene vertex shaders that don't write the clip
    distance (older builds) or no `production_post_view.vert`, naming the file (found once per path, not looked for
    again each frame). Every refusal comes before the present changes anything.
  - **What stays as before:** the present, `_with_visibility`, `render_to_target` (with views and rects), the prewarms
    and every other call. They now go through the same internal function as one view, and one view with a zero clip
    and no visibility or lighting of its own draws byte for byte as `_with_visibility`. Shaders: the five scene vertex
    shaders (`production_model.vert`, its table and lifted siblings, `production_animated_model.vert`) write the clip
    distance (1 for a zero plane), and six screen-space fragment shaders (`production_hbao*`, `production_ssao*`) take
    the half's plane in words that were zero: their SPIR-V and MSL change, their pictures don't. Rebuild the shaders,
    and add `production_post_view.vert` to a game's list (CHIMERA's and Tyrian3D's builds read it from
    `CMakeLists.txt`). The Swift layer doesn't wrap the new calls (Be The Bullet Hell v1 doesn't need them).
  - **Tested** on Windows (Vulkan, RTX 3070 Ti): `check.ps1` passes 45/45 (0.15.0's 44 and the new smoke), all 79
    shaders build (the new `production_post_view.vert`), the public headers compile clean, and the Swift suite runs
    306 tests, 2 skipped, 0 failures (seven of its checks of the scene's source text follow the refactor). Identity
    against a build of v0.15.0: the ten image-dumping smokes write the same 421 images (19.1 million pixels), 0 pixels
    different, in four modes (plain, `BTBH_SMOKE_SHARED_MESHES=1`, `BTBH_GPU_SCENE_RUNS=0`, `=verify` with 0
    mismatches), and again with `BTBH_SMOKE_PRESENT_VIEWS=1`, which sends the window presents of six of them through
    `present_views` with one view: 0 pixels different in all four.
  - **New smoke `btbh_gpu_scene_views_smoke`:** one view byte for byte as `_with_visibility` (six post chains, the
    call's visibility, the opaque sort, FSR 3 from half the size), in the four modes; a vertical split and a 30-degree
    diagonal (also from three quarters of the size) against the two cameras' one-view frames joined along the line;
    no tap crossing it (one view's raised step leaves the other's half byte for byte as it was, where one view of it
    darkens 608 pixels beside it), nor taking the band by the line (the same with the line through a half-size
    texel's centre, and on the diagonal); no pixel drawn by neither view; shared and own shadow maps (one map a frame
    with equal matrices, two with different ones, one a frame at a sun period of 2), a view's own sun, spot and point
    light; the per-view report; the FSR 3 and cascades fallbacks (the cascades' history new after a frame of two
    views, kept after a prewarm for them and a refused present); the prewarm; the refusals, older vertex shaders and a
    missing `production_post_view.vert`. `btbh_gpu_scene_order_test` asserts the structs' layouts and the planes on
    the CPU. The joined frames differ from the split's halves by a level or few here and there, and by an edge pixel
    or two: the rasterizer clips each view's triangles at its line and interpolates from the vertices it makes there,
    a rounding apart (a split of one camera shows the same).
  - **Measured** (RTX 3070 Ti, Vulkan, `btbh_gpu_scene_views_bench`, the target view bench's city: 3840 x 2160 rendered
    at its size, 2,304 boxes of 768 triangles in 97 batches, two sun maps under periods of 2 (v2's while split), HBAO
    with contact AO, SSR, bloom, fog, vignette and SMAA medium; two cameras with one lens 16 units apart; each view
    culled by its frustum and, split, its half-plane, as v2 culls; 0.15.0's way draws the two frustums' union in both
    calls). GPU time a frame, median of 37 rounds of 8 frames [10th-90th percentile]; the CPU of the calls a frame
    (median of 12, the GPU idle); the draws (each view's or each call's):

    | Frame | GPU | CPU | Draws |
    | --- | --- | --- | --- |
    | one view, the present | 8.535 ms [8.296-8.721] | 0.424 ms | 94 |
    | one view, `present_views` | 8.566 [8.318-8.696] | 0.422 | 94 |
    | two views, vertical split | 7.837 [7.549-32.6] | 0.523 | 67 + 51 |
    | two views, 30-degree diagonal | 7.646 [7.421-16.8] | 0.515 | 47 + 48 |
    | 0.15.0's way, vertical (present, target view grown 96 px, composed) | 12.639 [12.296-12.887] | 0.899 | 94 + 94 |
    | 0.15.0's way, diagonal | 13.943 [13.519-14.115] | 0.879 | 94 + 94 |

    Two views cost what one does (here a little less: each draws only its half's geometry, and the second camera's half
    holds less of the city), 4.8 ms (38 %) less than 0.15.0's way split vertically and 6.3 ms (45 %) diagonally, with
    42 % less CPU and 37 % (vertical) to 49 % (diagonal) fewer draws. With the second view's own sun map (the two maps
    taking turns): 8.019 [7.938-8.102] and 7.925 [7.831-8.024] against 12.844 and 14.110 for 0.15.0's way, one view
    8.653. One view through `present_views` costs the present's to within the spread (the new vertex shaders' clip
    output against 0.15.0's shaders wasn't measured). The machine's CPU was saturated by other work all along (the
    bench ran at high priority); the splits' 90th percentiles carry a few slow samples (an earlier run at normal
    priority had medians within 0.7 ms of these and wider spreads everywhere). At 4K the split against the two
    cameras' whole frames joined: within 263 px of the line more than 2 steps apart with bloom (80 px without: the
    whole frames' HBAO reaching across), more than 32 steps only within 7 px (1 px without bloom); elsewhere at most 2
    steps (the clipping's rounding). (Measured before the AO passes' reads left out the band by the line, which adds
    a few instructions a tap; not measured again.)

- **The cost log in more detail: `post` and `ssao` per pass, an `ssr` step, renders into a target timed** (asked for by
  Be The Bullet Hell v2's perf round of 2026-11-27: at 4K its `post` group takes 4.0-4.6 ms with FSR 3 at render scale
  1 against about 1.5 ms with SMAA, and SSR and HBAO 1.2-1.4 ms each inside `ssao`). `BTBH_GPU_COST_LOG` stays a
  measurement mode: with it off nothing changes (the same command buffers, the same images), and with it on the
  `BTBH_GPU_COST` lines (`split=0`, `split=1`) keep their fields, their meaning and their frames.
  - **Pass frames, opt-in: `BTBH_GPU_COST_PASSES=1`** with the log. Of the split frames about every other one (the
    sequence {k sqrt 2} >= 0.5 over them) is also cut at each pass of the `ssao` and `post` groups, and prints a
    `BTBH_GPU_COST_PASSES` line instead of its `BTBH_GPU_COST` line, so `ssao_ms` and `post_ms` stay totals measured in
    one piece each, as before: each extra cut adds a submission's latency to its piece (about 0.06 ms on the RTX 3070
    Ti; at 4K with FSR 3 a pass frame's 19 pieces add up to 0.75 ms more than a split frame's 7), which would have read
    as FSR 3's own cost. With the variable set, a quarter of the frames are pass frames, a quarter `split=1` and half
    `split=0`. The line, every field always printed (0 for a pass that didn't run):

    ```
    BTBH_GPU_COST_PASSES gpu_ms=<the frame's pieces> pieces=<n> floor_ms=<f> ao_ms ssr_ms bloom_ms composite_ms lut_ms
      cas_ms output_ms fxaa_ms smaa_ms fsr3_prepare_inputs_ms fsr3_luma_pyramid_ms fsr3_shading_change_pyramid_ms
      fsr3_shading_change_ms fsr3_prepare_reactivity_ms fsr3_luma_instability_ms fsr3_accumulate_ms fsr3_rcas_ms
      fsr1_easu_ms fsr1_rcas_ms lanczos_ms
    ```

    For example (4K, FSR 3 at render scale 1, HBAO, SSR, CAS):

    ```
    BTBH_GPU_COST_PASSES gpu_ms=12.5636 pieces=19 floor_ms=0.0583 ao_ms=0.9535 ssr_ms=0.2060 bloom_ms=0.2562
      composite_ms=0.1605 lut_ms=0.0000 cas_ms=0.1530 output_ms=0.1224 fxaa_ms=0.0000 smaa_ms=0.0000
      fsr3_prepare_inputs_ms=0.4139 fsr3_luma_pyramid_ms=0.0616 fsr3_shading_change_pyramid_ms=0.3559
      fsr3_shading_change_ms=0.0363 fsr3_prepare_reactivity_ms=0.4715 fsr3_luma_instability_ms=0.3356
      fsr3_accumulate_ms=1.3072 fsr3_rcas_ms=0.1243 fsr1_easu_ms=0.0000 fsr1_rcas_ms=0.0000 lanczos_ms=0.0000
    ```

    (one line in the log; wrapped here).

    A step is its piece's submit-to-fence time less `floor_ms`, that frame's submission floor (an empty command buffer's
    submit-to-fence time, the median of three, the GPU idle as before every piece), so a pass that costs nothing reads
    about 0 (a hair below is possible). A group's steps add up to its time less one floor: at 4K the medians of the
    `split=1` frames' `post_ms` and of the pass frames' `post` steps plus `floor_ms` agree to 0.01-0.05 ms (3.807
    against 3.796 with FSR 3, 1.117 against 1.110 with SMAA; a second run 3.820 against 3.772 and 1.145 against 1.121),
    and `ssao_ms` with `ao` + `ssr` + the floor (1.222 against 1.228; 1.177 against 1.164).
    What each step holds: `ao` the HBAO's three passes or the SSAO and its denoise (and the SSAO's resolve without
    reflections); `ssr` the lighting resolve with the reflections (with HBAO it runs for the reflections alone; with
    the SSAO it also lays the occlusion); `bloom` its downsample and upsample levels; `composite` the HDR composite (fog,
    bloom, vignette); `lut` the LUT pass, which then grades; `output` the output pass (tone map, the grading without a
    LUT, dither), or tilt-shift with it; `smaa` its edges, weights and blend; FSR 3's seven dispatches as
    `btbh_gpu_fsr3_encode` issues them (`fsr3_prepare_inputs` with its clears; `fsr3_prepare_reactivity` is the one
    that reads the transparent pass's reactive mask, which has no pass of its own); `fsr3_rcas` the RCAS after it (and
    its mirror); FSR 1's EASU and RCAS, or Lanczos. Mirror Curse's blit without FSR 3 has no step of its own: it counts
    in the step that ran before it, `smaa`, `fxaa`, or `output` without anti-aliasing.
  - **Renders into a target are timed:** `btbh_gpu_window_scene_render_to_target` and `_view` (which submit their own
    command buffer) are, with the log on, submitted with the GPU idle and waited for, one line a call:
    `BTBH_GPU_COST_TARGET gpu_ms=<t> view=<id, or none without a view> target=<w>x<h> render=<w>x<h> main_tris=<n>
    shadow_tris=<n>`. One piece, never split. Its triangles also still count in the next frame's line (as before),
    whose time doesn't hold the render's. It waits for the warming the last frame's line left, and warms nothing
    itself: the log still warms once a host frame, after the frame's line, for the host's own gap between frames,
    while what follows a render into a target is the next call's encoding, the same short gap as between a split
    frame's pieces. Measured at 4K: the frame after a target view costs what one without does (11.426 against 11.423
    ms whole with FSR 3, 7.989 against 7.984 with SMAA), and the target view itself 4.04 and 3.97 ms, as with a warming
    after every render (an earlier state of this branch, which added 12 ms of waiting a render).
  - **A frame consumed outside the canvas prints no line and leaves nothing behind:** a scene frame copied or captured
    out (`btbh_gpu_window_copy_pending_scene_texture`, `btbh_gpu_window_capture_pending_scene_texture`), dropped, or
    whose canvas submit failed now clears the log's split and pass state (`btbh_gpu_cost_abandon_frame`, internal).
    Before, a split frame captured as a pause backdrop left its state to the next canvas-only frame, which printed a
    `split=1` line of the old frame's pieces (with pass frames it would have printed a pass line). A render into a
    target saves and restores all of the frame's state around it, not only the split.
  - **How:** `btbh_gpu_cost_step` (internal) begins a step and is a no-op outside pass frames; a group's split ends its
    last step. `btbh_gpu_fsr3_encode` (internal) takes the command buffer by pointer, as the cascades' encode does,
    pushes its uniforms again into a new one, and makes its first cut before it changes any state (a failed cut leaves
    its first frame's clear for the next frame). One check of the scene's source text in the Swift suite follows the
    call.
- **`BTBH_SDL_DEBUG_INFO`** (CMake option, `OFF` by default): SDL's objects carry their debug info inside them in every
  configuration (`/Z7` on MSVC, `-g` elsewhere), so a sampling profiler names SDL's functions from `SDL3-static.lib`
  alone; v2's sampler couldn't see inside SDL's Vulkan backend (its `tools/stage_prebuilt.py` copies the lib from a
  build of this CMake). On MSVC the configurations' own `/Zi` is taken out of SDL's directory's flags so that Debug and
  RelWithDebInfo don't warn about the override, and SDL3-static's `MSVC_DEBUG_INFORMATION_FORMAT` is `Embedded` (ignored
  today, as CMP0141 is set after `project()`; should it take effect, CMake's own flag is `/Z7` too). The code doesn't
  change: `SDL3-static.lib` built with and without it
  (Release) has the same `.text$mn`, `.rdata`, `.data`, `.pdata` and `.xdata` sizes and the same instruction bytes at
  the same offsets (577,618 lines of `dumpbin /disasm` compared; only the local jump targets get names from the debug
  info). With it the lib carries `.debug$S` (9.6 MB) and `.debug$T` (7.3 MB), a `.debug$S` per function
  (`SDL_gpu_vulkan.c.obj`: 245 for its 244), and weighs 35.0 MB against 13.7. The README now lists the CMake options.
- **`btbh_gpu_scene_views_bench`** takes `BTBH_VIEWS_BENCH_UPSCALE=fsr3` (FSR 3 at the frame's size in place of SMAA),
  `BTBH_VIEWS_BENCH_CAS=<sharpness>` and `BTBH_VIEWS_BENCH_CONFIGS=<names>`; with `BTBH_GPU_COST_LOG=1` it ends each
  frame with a canvas present (which the log times) instead of the copy, and marks each sample's lines.
- **Tested** (Windows, Vulkan, RTX 3070 Ti): `check.ps1` passes 45/45; the Swift suite ran 306 tests (2 skipped, 0
  failures) before the review's fixes, which change no text it checks. Identity against v0.15.0's build: the ten
  image-dumping smokes write the same 421 images (19.1 million pixels), 0 pixels different, in four modes (plain,
  `BTBH_SMOKE_SHARED_MESHES=1`, `BTBH_GPU_SCENE_RUNS=0`, `=verify` with 0 mismatches), and again in plain mode with
  `BTBH_GPU_COST_LOG=1 BTBH_GPU_COST_PASSES=1`. The render-to-target, target view, views, lit particle and prewarm
  smokes pass with the log and pass frames on and off. The lazy creation smoke asserts under the log in its frame
  telemetry test (the log's submit replaces frame telemetry's), as v0.15.0's does. Under the log the mesh queue smoke,
  which copies frames out between canvas frames, now prints `split=0` lines for its canvas frames where it printed 7
  `split=1` and 7 pass lines carried over from the copied frames.
- **Measured** (the same PC, quiet, under the shared perf lock): `btbh_gpu_scene_views_bench`'s city at 3840 x 2160
  rendered at its size (2,304 boxes of 768 triangles, two sun maps at a period of 2, HBAO with contact AO, SSR, bloom,
  fog, vignette, CAS 0.5, ACES), one view through the present, the log with pass frames; medians of 37 rounds of 8
  frames (149 whole, 71 split, 76 pass frames), in ms:

  | | SMAA medium | FSR 3 at render scale 1 |
  | --- | --- | --- |
  | whole frame (`split=0` `gpu_ms`) | 7.93 | 11.41 |
  | `post_ms` (`split=1`) | 1.117 | 3.807 |
  | bloom / composite / CAS / output | 0.241 / 0.160 / 0.148 / 0.123 | 0.251 / 0.165 / 0.152 / 0.125 |
  | SMAA | 0.382 | |
  | FSR 3's dispatches | | 2.924 |
  | - prepare inputs (with the clears) / luma pyramid | | 0.408 / 0.058 |
  | - shading change pyramid / shading change | | 0.342 / 0.033 |
  | - prepare reactivity / luma instability | | 0.467 / 0.323 |
  | - accumulate (at the output size) | | 1.293 |
  | RCAS after FSR 3 | | 0.117 |
  | `ssao_ms` (`split=1`): `ao` (HBAO) + `ssr` | 1.180: 0.922 + 0.205 | 1.222: 0.955 + 0.211 |
  | `floor_ms` | 0.056 | 0.062 |

  FSR 3 at render scale 1 is 3.04 ms of the post chain's 3.81 (its dispatches 2.92, a third of that accumulate, and its
  RCAS), against SMAA's 0.38: the 2.69 ms between the two chains. The 0.15.0 way's target view (view 1, the right half
  grown 96 px, at 4K) takes 3.92-4.04 ms a call (`BTBH_GPU_COST_TARGET`, 296 calls a run). This city's reflections
  are cheap (0.21 ms: matte boxes, a ground of roughness 0.25); Be The Bullet Hell v2's 1.4 ms comes from its kit's
  facades. (0.16.1: they reflected nothing, so this timed the early exit; see 0.16.1's Fixed.)

### Changed
- **Skinned palettes cost less CPU: each animation sampler is decoded at load, and palettes are kept across presents**
  (no API change; Be The Bullet Hell v2's perf round of 2026-11-27, renderer item 3, where
  `btbh_gpu_scene_prepare_bones` took 5–11 % of its one busy thread at the Deck preset). Every key time and value was
  read through cgltf's generic accessor reader inside a binary search, per channel, per pose, per frame.
  - `btbh_gpu_animation_library_load` decodes what sampling reads, once: each channel's key times and values as flat
    floats (read through `cgltf_accessor_read_float`, so normalised and integer outputs convert as they did; channels
    whose times are the same floats share them), each skin's joints and inverse bind matrices, and the nodes' rest
    transforms. A sample finds where its time falls once for each set of key times, with the same comparisons and
    binary search, and computes every channel from it with the same arithmetic in the same order (step, the cubic
    spline with its tangents, the shortest slerp, the linear blend): palettes are the same to the bit. A clip or skin
    whose accessor can't be read fails as before, and so does a skin with fewer inverse bind matrices than joints
    (0.15.0 read past the accessor). The decoded arrays are about the size of the clips' own data (0.9–1.25 times): 1
    KB for the smokes' skinned quad, 104 KiB for v2's rocket spider (24 joints, 3 clips), 415 KiB for its bruiser (41
    joints, 4 clips), 870 KiB for its kaiju (123 joints, 10 clips).
  - **Each window keeps the palettes its scenes sampled** (its frame and its renders into targets alike), under the
    library, clip, time (its bits), skin and joint count, or a blended pose's samples; a pose of one sample shares its
    library's. A pose that comes back (a paused game, frozen bodies, corpses on a time grid, a second view of the same
    frame) is copied, not sampled. A palette unused for 8 of the window's frames goes, also while nothing skinned is
    drawn (the cache itself goes once it is empty). Its blocks, the spare blocks it keeps for palettes of their size
    included, never hold more than 32,768 matrices (2 MiB): past that the spares go first, then the palettes unused the
    longest. A frame's batches with the same pose still share one palette in the bone buffer, found by a hash lookup
    now instead of a scan of every earlier pose.
- Tests: `btbh_gpu_animation_sampler` compares the decoded sampler with 0.15.0's cgltf reads, value by value and
  palette by palette, on every fixture with clips (the new `Tests/Fixtures/animation-samplers.gltf` has every kind of
  sampler: step, linear and cubic spline, normalised and integer outputs, repeated and single keys, clips that can't be
  read) at every key time, either side of it, outside the range and at random times, and blends through a pose; the
  kept palettes against a model of them; and the scene's palettes with the kept ones against those without.
  `btbh_gpu_bone_bench` (a measurement): an army of skinned bodies in v2's buckets of clip, rate and phase.

### Measured
Under the machine's perf lock (19:23:19 to 19:26:20), on an RTX 3070 Ti (Vulkan): `btbh_gpu_bone_bench`, 300 bodies
of one v2 model in 72 buckets (its first 3 clips, 8 rates, 3 phases: 72 poses a frame), the median over 300 frames of
the present's `cpu_prepare_bone_sample_milliseconds`, in two rounds, v0.15.0 (the release built out of tree, the bench
built against it) then 0.16.0 each round.

| Model (joints, nodes) | moving: every pose new | held: every pose back | split: the present after a render to a target |
| --- | --- | --- | --- |
| v2's rocket spider (24, 30) | 1.11 / 1.29 → 0.33 / 0.46 ms | 1.07 / 1.28 → 0.080 / 0.075 ms | 0.70 / 1.18 → 0.062 / 0.062 ms |
| v2's bruiser (41, 54) | 2.31 / 1.95 → 0.78 / 0.41 ms | 2.19 / 1.85 → 0.042 / 0.013 ms | 1.98 / 1.99 → 0.025 / 0.019 ms |
| v2's kaiju (123, 125) | 2.52 / 3.68 → 0.98 / 1.12 ms | 2.50 / 2.80 → 0.109 / 0.112 ms | 2.40 / 2.74 → 0.106 / 0.101 ms |

A new pose costs 2.6 to 4.7 times less (5–6 µs for the spider, 6–11 for the bruiser, 14–16 for the kaiju, against 15–18,
27–32 and 35–51); a pose that comes back is a copy. After the review's fixes (a hard budget, uses counted by frames),
again under the lock (20:44:50 to 20:46:32, a quieter machine): moving 0.57 / 0.57 → 0.17 / 0.17 ms (spider), 0.91 /
0.84 → 0.24 / 0.26 (bruiser), 2.00 / 1.93 → 0.65 / 0.61 (kaiju); held 0.57 / 0.56 → 0.027 / 0.027, 0.87 / 0.87 → 0.006 /
0.007, 1.94 / 1.80 → 0.094 / 0.083: 3.1 to 3.8 times less for a new pose, the same as before. The kaiju's moving army
holds the cache at its budget: 2.15 MB in all (2 MiB of palette blocks, the rest its table). Every image of the
renderer's smokes is byte for byte 0.15.0's in four modes (plain, shared meshes, no runs, runs verified), before and
after the fixes: 421 images a mode, 0 px different, 331 of them from the smokes that draw a skinned model (flags, height
lift, prewarm, runs, world detail, lit particle).

### Known
- **Metal: the clip distance was never run on a GPU.** The MSL carries `[[clip_distance]]` (and SPIRV-Cross's
  `user(clip0)` copy) in the five scene vertex shaders, which every present now draws with (writing 1 with one view),
  and in `production_post_view.vert`. Until the Mac's `check.sh` builds the metallibs and runs
  `btbh_gpu_scene_views_smoke`, Metal is unverified, one view included. Linux and the Steam Deck (RADV has
  `shaderClipDistance`) are unverified too.
- **What phase 1 leaves out:** FSR 3 with two views (FSR 1 runs; phase 2's seam pass and per-view history), the
  radiance cascades with two views (phase 3), bloom's and refraction's reach across the line (phase 3), and both views
  in one draw (phase 4). `BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET` is accepted and does nothing yet.
- **The clipping's rounding:** a split's half differs from a whole frame of its camera by up to a few steps here and
  there, and an edge pixel may fall the other way (the rasterizer clips the triangles that cross the line). A one-view
  frame is untouched (its plane is zero).
- **The run-to-run variance** of some captures on NVIDIA (0.14.2's Known) is unchanged.

## [0.15.0] — 2026-11-27

0.15.0: three additions for Be The Bullet Hell v2's local co-op split screen, all opt-in. A render to a target can now
keep a runtime of its own between calls and shade only a rect (target views), the window opens every gamepad into a
roster of slots, and `btbh_gpu_window_scene_set_shadow_update_periods` is declared in `btbh_gpu.h`. No shader changed
(the 78 built ones are 0.14.2's), and nothing that existed changes what it does: every image of the renderer's
smokes is byte for byte 0.14.2's. A host that declared the shadow-period setter itself drops its declaration.

The renderer's checks (Windows, Vulkan, RTX 3070 Ti) on the merged release: `check.ps1` 44/44 (0.14.2's 42, the
roster test and the target view smoke), the Swift suite 306 tests (2 skipped, 0 failures), and identity against
0.14.2 in four modes (plain, shared meshes, no runs, runs verified): 421 images a mode, 0 px different, 0 run-verify
mismatches. A review of the target views found two low defects, fixed before the candidate.

Be The Bullet Hell v2 tested the candidate (`ef581705`) and adopted all three, on its main at `fc850012`. Its
workspace (1295 tests) and its UI tour, text, pad and replay checks pass.
- No pipeline is made after frame 1 at High by day and night or on the Deck preset; what is made later is 0.14.2's.
  Prewarming view 1 with its rect during a two-player stage's load took the first split frame from about 50 pipelines
  (27 ms with a warm driver cache, 172 ms cold) to 6 (3.5 ms), variants its prewarm doesn't cover yet.
- Unsplit, six scenes three times each: every capture has 0.14.2's hash.
- The split at 4K High (one view 10.2-10.4 ms): the second view as 0.14.2 drew it (0.5 into 0.75, whole) gave a
  12.9-13.2 ms frame. On view 1 with player 2's rect it is 12.0-12.2 ms at the same size, and at full size 15.4 ms,
  3.2 ms less of the second view's 8.3. v2 now renders it at 0.67 inside the rect, in 13.1 ms: 1.8 times the old
  pixels for the same cost. Keeping the view saves about 0.01 ms at v2's sun period of 2. The Deck preset is
  CPU-bound on that PC (3.5-3.8 ms a split frame either way).
- The rect's band: grown 96 px past the divider at 2160 lines, the AO band is gone and no seam shows by day or night;
  bloom's tail stays at 1-2 levels to about 350 px.
- Pads (SDL's virtual ones): identity per slot, presses between frames, rumble per slot, and a pad unplugged and
  plugged back into its slot all work.

### Added
- **A gamepad roster: the window opens every pad, each in a slot** (`BTBH_GPU_WINDOW_HAS_GAMEPAD_ROSTER`), for Be The
  Bullet Hell v2's local co-op split screen. Until now the window opened only the first pad SDL listed, and when that
  pad left it silently opened the next one, so player 1 took over player 2's pad; v2 read player 2's pad through SDL
  itself. Now it opens every pad that connects, up to **`BTBH_GPU_GAMEPAD_CAPACITY`** (8):
  - A pad takes the lowest free slot, in the order SDL reports them connected (the pads present when the window is
    made, in SDL's order, then each as it arrives), and keeps it while it is connected. A pad that leaves empties its
    slot and moves no other; the next pad to connect takes the lowest free slot, so a player whose pad drops and comes
    back gets the seat back. With all 8 slots taken, a ninth pad waits unopened and takes the first slot that frees.
  - **`btbh_gpu_window_gamepad_count`**: the slots up to the highest occupied one (0 without a pad), so `0..count`
    visits every pad; empty slots between read as disconnected. It changes only in `btbh_gpu_window_poll_events`.
  - **`btbh_gpu_window_gamepad_snapshot_at`** and **`btbh_gpu_window_gamepad_rumble_at`**: a slot's
    `BTBHGPUGamepadSnapshot` and rumble. An empty slot reads as all zeros (`instance_id` 0; SDL never gives a pad 0)
    and its rumble does nothing, and both return `BTBH_GPU_OK`. An index at or past the capacity returns
    `BTBH_GPU_INVALID_ARGUMENT` (the snapshot zeroed).
  - **`btbh_gpu_window_gamepad_info_at`** and **`BTBHGPUGamepadInfo`** (256 bytes, no pointers, for bindgen): the pad's
    name and serial (UTF-8 in 128- and 64-byte arrays, cut at a character), SDL's 16-byte GUID, the vendor, product,
    product version and firmware version, **`BTBHGPUGamepadType`** (SDL's kind of pad, value for value, for button
    glyphs), **`BTBHGPUGamepadConnection`** (wired or wireless), **`BTBHGPUGamepadPower`** with the battery's percent
    (-1 unknown), and `BTBH_GPU_GAMEPAD_INFO_RUMBLE`. They are read from SDL at the call; an empty slot reads as all
    zeros. The last 24 bytes are reserved, so the struct never grows. A slot is a seat, not an identity: a game that
    must give a returning pad its own player when several come and go compares the serial and the GUID.
  - Each slot has its own `buttons_pressed`: its pad's button-down events (matched by instance id) and the presses its
    sampling sees, both in `btbh_gpu_window_poll_events`.
  - **What stays:** `btbh_gpu_window_gamepad_snapshot` and `btbh_gpu_window_gamepad_rumble` (Be The Bullet Hell v1's,
    rumble included) read and rumble the lowest occupied slot's pad, and fall over to the next pad when it leaves, as
    before. With one pad nothing changes. With several, two things differ at a hand-over: a pad that connects into a
    lower slot takes those calls back (before, the pad they had fallen over to kept them), and the pad they fall over
    to keeps its own edges (before, the buttons it held came in as presses). Use the `_at` calls to hold one pad per
    player.
  - **What else changes:** the window opens every pad, not only the first, so whatever SDL does when it opens a pad
    (some drivers switch its report mode or set its lights) now happens on each. A host that also opens a pad through
    SDL, as v2 does today for player 2, shares SDL's handle, and both keep working.
  - Swift: `GPUPlatform.gamepadCount`, `gamepad(at:)`, `isGamepadButtonDown(_:at:)`, `wasGamepadButtonPressed(_:at:)`,
    `wasGamepadTriggerPressed(left:threshold:at:)`, `wasGamepadNavigationPressed(_:at:)`, `rumbleGamepad(at:...)`,
    `gamepadInfo(at:)` (`GPUGamepadInfo`, with `GPUGamepadType`, `GPUGamepadConnection` and `GPUGamepadPower`) and
    `GPUPlatform.gamepadCapacity`. The single-pad members and the `GamePlatform` protocol are unchanged.
  - **The test:** `btbh_gpu_gamepad_roster` (no GPU and no display: SDL's virtual gamepads on the dummy video driver,
    as `btbh_gpu_gamepad`, so it runs under `-SkipGpuTests` too), 890 checks. Two pads present when the window is made
    and a third hot-plugged; each one's name, GUID, vendor, product, type and rumble flag against SDL's own answers; a
    pad leaving a hole, then the single-pad calls falling over to slot 2 and back to slot 0 when a pad connects; button
    edges, a tap between polls and axes on one pad that no other sees; rumble reaching only its slot's pad and nothing
    on an empty slot or a pad without motors; a full roster whose ninth pad takes the slot that frees; the argument
    checks. `BTBHGPUGamepadInfo`'s size and offsets are static assertions there. Each of four deliberate breaks (button
    events all to slot 0, the single-pad call stuck on slot 0, no backfill, rumble to the wrong slot) fails it.
    0.14.2's `btbh_gpu_gamepad` passes unchanged.
  - **Tested** on Windows (RTX 3070 Ti): `check.ps1` passes 43/43 (0.14.2's 42 and the new test), all 78 shaders
    build, and the public headers compile clean. The Swift build is clean, and the suite runs 306 tests (301 and 5 new:
    the info struct's layout and decoding, the roster through `GPUPlatform` with and without a window): 2 skipped, 0
    failures. Nothing under `src/gpu/btbh_gpu_scene*` or `shaders/` changed, so every image is 0.14.2's.
  - **Not tested:** real pads (the C test keeps them out; the Swift window test reads whatever is connected and
    rumbles nothing), macOS and the Steam Deck.
- **`btbh_gpu_window_scene_set_shadow_update_periods` is in `btbh_gpu.h`** (`BTBH_GPU_SCENE_HAS_SHADOW_UPDATE_PERIODS`).
  The call is older, but only the renderer's internal package header declared it, so a host on bindgen had to declare
  it itself (Be The Bullet Hell v2 did, to redraw its sun map every second frame while split). Same name, signature and
  behaviour; the header now says how the maps take turns, which matrix a kept map is read with, when a map is redrawn
  whatever its period, and how renders into a target follow it. A host that declared it itself drops its declaration
  (or gates it on the macro), or its bindings declare it twice.
- **Target views: `btbh_gpu_window_scene_render_to_target_view`**, with `BTBHGPUSceneTargetView`,
  `BTBH_GPU_SCENE_TARGET_VIEW_CAPACITY` (8), `btbh_gpu_window_scene_prewarm_render_to_target_view`,
  `btbh_gpu_window_scene_release_target_view` and `BTBH_GPU_SCENE_HAS_TARGET_VIEWS`. Asked for by Be The Bullet Hell
  v2 for its local co-op split screen, which draws the second player's view into a 4K target every frame with
  `render_to_target`: that view cost 82 % of a frame on top (RTX 3070 Ti, High), its shadow pass 0.7 ms, its SSR 1.0,
  its HBAO 2.0, and half its pixels 5.5 ms. The call takes `render_to_target`'s arguments and a view:
  - **A kept runtime** (`view_id` 1 to 8). `render_to_target` swaps in one runtime for every target and starts each
    call afresh, so the second view drew every shadow map every frame, whatever the update periods. A view of its own
    keeps its runtime between calls: its retained shadow maps and its own shadow frame count, so it follows
    `btbh_gpu_window_scene_set_shadow_update_periods` as the window's frames do, and its radiance cascades' history (a
    world-space field, reprojected from the view's last call: from the second call on it traces 2 of its 4 quadrants,
    as the window's frames do). It is made by its first call or its prewarm and freed by
    `btbh_gpu_window_scene_release_target_view` or the window's destroy. It stays non-temporal (FSR 3 runs as FSR 1;
    per-view FSR 3 is RFC 0014's), a failed submit drops what it kept as one does the window's, and it never reads or
    writes the window's runtime or another view's.
  - **A scissor rect** (`scissor_x`, `_y`, `_width`, `_height`, in the target's pixels). Only the rect is shaded: it is
    mapped to the render size (scaled, rounded outward) and to each pass's own size, and limits the opaque,
    transparent and refraction passes, the SSAO and HBAO with their denoise and resolve (the contact AO and the
    reflections with them), the distance pass, the radiance cascades' compose, bloom's levels, the HDR composite, LUT,
    CAS, tilt-shift, the output pass, SMAA or FXAA, and FSR 1's EASU and RCAS or Lanczos. The shadow maps and the
    cascades' field are never limited; the cascades' per-pixel compute passes run whole but stop at once on the
    cleared depth outside. With `mirror_horizontal` the rect is the target's after the mirror.
  - **Outside the rect** the target holds the clear colour, as a clear of the target stores it (an 8-bit UNORM target
    holds `clear_red` and so on, byte for byte; an sRGB one their sRGB encoding): the finished scene is blitted in
    whole, as before, and a 1x1 texture cleared to the colour is blitted over the four bands round the rect. The texture
    is made before the scene is recorded (a prewarm with a rect makes it too), so nothing after the present cancels a
    command buffer that carries the window's queued uploads. Every pass clears its own target first, so what the
    neighbour-reading passes read outside is defined, and the band inside the border differs from a whole render: in the
    smoke, a seam of 3 pixels (the anti-aliasing, CAS, FSR 1 reading the clear; 19 target pixels when FSR 1 doubles a
    half-size render) inside a softer band of 24-34 (the SSAO's and HBAO's reach; bloom's 51). At 4K in the bench: the
    HBAO's within 80 pixels (more than 8 of 255 steps within 57), bloom's within 300 (152), the seam 1 pixel without
    bloom. Grow the rect past what is shown to keep the band out of sight.
  - **What stays as before:** `render_to_target`, its prewarm and every other call are unchanged. A NULL view, or
    `view_id` 0 without a rect, is exactly `render_to_target`. No shader changes. Against a build of v0.14.2, the ten
    image-dumping smokes write the same 421 images (19.1 million pixels), 0 pixels different, with nothing set, with
    `BTBH_SMOKE_SHARED_MESHES=1`, `BTBH_GPU_SCENE_RUNS=0` and `=verify` (0 mismatches). Refused with
    `BTBH_GPU_INVALID_ARGUMENT`, nothing made: a `view_id` over 8, a reserved field set, a rect outside the target.
  - **Measured** (RTX 3070 Ti, Vulkan, `btbh_gpu_target_view_bench`). A 4K target rendered at 4K: 2,304 boxes of 768
    triangles (1.8 million, about v2's city), two 2048 sun maps under periods of 3 frames, HBAO with contact AO, SSR,
    bloom, fog, vignette and FXAA. GPU time a render, median of 22 rounds of 12 renders [10th-90th percentile]:

    | Rect | Afresh (`render_to_target`) | Kept view |
    | --- | --- | --- |
    | none | 7.395 ms [7.355-7.415] | 7.121 [7.082-7.137] |
    | right half (50 % of the pixels) | 4.107 [4.086-4.114] | 3.844 [3.817-3.868] |
    | a 30-degree diagonal's half, its box (66 %) | 5.256 [5.236-5.281] | 5.018 [4.994-5.060] |

    The half saves 3.29 ms (44 %) and the diagonal's box 2.14 ms (29 %); keeping the runtime saves 0.24-0.27 ms more
    (the sun maps drawn on a third of the calls), 0.36-0.41 ms with a 4096 sun map, 0.22 ms under periods of 2. Kept and
    halved, the view costs 48 % less than now. With 12-triangle boxes (a light shadow pass) the rect saves the same
    share (5.298 to 2.896 and 3.725 ms) and keeping the runtime 0.03-0.05 ms.
  - New smoke `btbh_gpu_scene_target_view_smoke` (43 tests in `check.ps1`), and the measurement
    `btbh_gpu_target_view_bench`. The world detail and height lift smokes' copies of old shaders moved to shorter
    directories: with a long build directory the refusal's 255-character message cut the path they look for.

### Known
- **Reflections that leave a target view's rect find nothing there.** With SSR on, a few isolated pixels far from the
  divider, on shiny surfaces, miss a reflection a whole render has (in v2's test up to 45 of 255 levels, on the
  kaiju's chrome by night). A wider rect doesn't hide them. RFC 0014 (views in one present) is where they go.
- **`btbh_gpu_window_gamepad_info_at` reads SDL at every call.** Read it when a pad connects and keep it.
- **The run-to-run variance** of some captures on NVIDIA (0.14.2's Known) is unchanged.
- **Not verified:** macOS (Metal), a real Steam Deck, and real pads (HID, XInput, Bluetooth, Steam Input's twins):
  the roster was tested on SDL's virtual pads.

## [0.14.2] — 2026-11-24

0.14.2: one fix, no derivative after a discard in the scene's model shaders, which Vulkan leaves undefined. The API
and the header are unchanged, and there's nothing to set. Rebuild the shaders: 8 of the 78 built ones differ (the
model shader and its five variants, the unlit one and the radiance-cascades material source). On the NVIDIA GPU it was
tested on, everything draws byte for byte as 0.14.1's.

Be The Bullet Hell v2 tested the candidate (`f07fac64`) against 0.14.1 on its main at `ca8decab`:
- Its shader build gives exactly those 8 files changed. It builds clean, with no warnings, and makes no pipeline
  after frame 1 on its Deck preset or at High.
- Six scenes, 6 captures a build, interleaved: every scene has the same most common image on both builds, and no
  pixel differs in every run. Its reference hashes are unchanged.
- GPU time a fight frame is within noise but in one place: its night sandbox fight at 1080p High is 0.032 ms
  (0.8 %) slower, in all 6 paired rounds. The rain day fight is 0.039 ms faster in all 6, and the Deck preset is
  within ±0.001 ms. v2 has no alpha-masked materials, so cut-out scenes (foliage, fences) weren't measured. Load time
  is within noise.

### Fixed
- **No derivative after a discard in the scene's model shaders.** HLSL's `discard` compiles to SPIR-V `OpKill` (DXC,
  through shadercross). Vulkan leaves the derivatives of a 2x2 quad that a kill has left undefined, and so are those taken
  inside a branch that some of the quad's lanes skip. `production_model.frag` and the five variants built from it had 19
  to 37 derivative or implicit-LOD instructions after their first `OpKill`, and `production_model_unlit.frag` and
  `production_rc_material_source.frag` one each. Now none has any:
  - the surface-variant-4 coverage cut is no longer a discard of its own: it goes with the alpha cut-off's, after the
    surface detail and the rain ripples, which took derivatives after it;
  - the pixel water's two `fwidth` are taken before its per-pixel `if (mask > 0)`, with the waves they read;
  - the surface detail takes its bump's derivatives before its per-pixel early return;
  - the wetness reads the position's derivatives taken near the top of the shading, before the cut-off, and the unlit
    relief's four albedo taps are sampled there;
  - the omni shadow cube and the BRDF table, one mip level each, are read at an explicit level 0;
  - the unlit and radiance-cascades material shaders sample their emission before the cut-off.

  Those values are undefined, so on other GPUs (AMD, the Steam Deck) such quads could differ from run to run or from
  vendor to vendor. `discard` stays `OpKill`: the device SDL makes doesn't enable demote.
  - **What changes:** nothing on the NVIDIA GPU it was tested on (an RTX 3070 Ti). In each of the four identity modes
    (plain, shared meshes, no runs, runs verified), all 421 images are byte for byte 0.14.1's, run twice. Be The
    Bullet Hell v2's smoky day fight is 0.14.1's usual image too.
  - **What it doesn't fix:** the run-to-run variance of that capture (see Known). It is unchanged: in two blocks of 20
    captures a build, 5 and 3 were off the usual image with the fix, 8 and 5 without, with the same few alternative
    lighting results in both.

### Known
- **Some captures vary from run to run on NVIDIA.** Be The Bullet Hell v2's smoky day fight and heat-ray night capture
  sometimes differ by about one float16 step of the opaque pass's lighting at scattered pixels, mostly on thin
  geometry, which the screen-space reflections spread. Everything the renderer hands the GPU is identical at GPU time,
  and a replay of the same commands repeats the odd result until time passes. The cause is most likely in the driver
  or the GPU's state, and is unproven. Compare such captures with a tolerance (seen on an RTX 3070 Ti).
- **macOS (Metal) and a real Steam Deck** aren't verified, so what the fix changes on AMD's GPUs isn't measured.

## [0.14.1] — 2026-11-24

0.14.1: one fix, the last mip levels of textures whose sides differ, which SDL 3.4.2's Vulkan backend left unwritten.
The API, the header and the shaders (78) are unchanged, and there's nothing to set. Only images that sample those levels
change; everything else draws byte for byte as 0.14.0's.

Be The Bullet Hell v2 tested the candidate (`0737d879`) against 0.14.0 on its main at `90d47096`:
- It builds clean and its 914 workspace tests pass. Its logs of pipelines made after frame 1 are identical on both
  builds, at Deck and at High.
- The pixels that change are all on the kaiju, whose skin, normal and ORM maps are 2048x1024. Near-black holes in its
  silhouette, from the unwritten levels, are filled. Nothing else moves by more than 1 level, and every change is the
  same from run to run.
- GPU time a fight frame is within ±0.01 ms, while runs of one build spread up to 0.055 ms. The 500-enemy night fight
  at 1080p High takes 4.033 and 4.042 ms on the two builds, and 1.515 and 1.520 ms on the Deck. Load time is within
  noise.
- The run-to-run variance is unchanged: 21 of 62 captures are off their build's usual image, against 22 of 62 on 0.14.0.

### Fixed
- **The last mip levels of textures whose sides differ are written.** SDL 3.4's Vulkan `GenerateMipmaps`
  (release-3.4.2, and SDL's main so far) sizes each level as the base extent shifted right without clamping it to one
  texel, as its D3D12 backend does. In a texture that isn't square, the levels past the short side's last texel got
  blits of zero height (or width) and kept whatever the memory held: the 1x1 level of a 2048x1024, levels 5-8 of a
  256x16. A sampler reached them on far or steep surfaces and in 2x2 quads across thin edges, and read bytes that could
  differ from one run to the next. `btbh_gpu_texture.c` now blits those levels again after SDL's pass, each from the
  one above with both extents at least one texel: what SDL's clamped blit gives. All four places that make mips go
  through it (created, loaded and updated textures, and texture arrays, every layer). Vulkan only (Metal generates
  its mips natively), and square textures are left as SDL made them.
  - **What changes:** only images that sample those levels. In Be The Bullet Hell v2's night heat-ray capture,
    2,523 pixels (`284bdc` becomes `516d85`); in its smoky day fight, 1,085 (`83cb63` becomes `b0eb75`). Both are byte
    for byte what an SDL patched with the clamp renders. This isn't the run-to-run variance those captures still show
    (the open race).
  - **The test:** `btbh_gpu_texture_mips_smoke` (GPU). It makes one-colour 2048x1024, 64x256 and 256x16 textures, a
    square 256x256 and a 2-layer 128x32 array with the full chain, reads back every level from the one where a side
    runs out, and checks every texel is the colour. Built without the fix, 11 levels come back wrong: zeros, and in the
    array the bytes of a texture destroyed before it.
  - **Tested** on Windows (Vulkan, RTX 3070 Ti):
    - `check.ps1` passes 42/42 (0.14.0's 41 and the new smoke). All 78 shaders build, and the public headers
      compile clean.
    - The Swift build is clean, and the suite runs 301 tests: 2 skipped, 0 failures. The source check
      `testImportedModelTexturesUseLegacyTrilinearMipChain` now looks for the new helper.
    - **Identity:** the eleven smokes in four modes (nothing set; `BTBH_SMOKE_SHARED_MESHES=1`;
      `BTBH_GPU_SCENE_RUNS=0`; `BTBH_GPU_SCENE_RUNS=verify`) write 421 images and 19,113,856 pixels a mode. Against
      v0.14.0's build, 0 differ in each mode, and 0 against v0.14.0 with SDL patched to clamp. No smoke reaches those
      levels.
    - **v2's captures** match the SDL-clamped build byte for byte.

### Known
- **The run-to-run variance** (v2's captures differ between runs with identical input; 0.13.0's "queued-upload race",
  though it varies with queued uploads off too) is still open. It is narrowed to what the opaque pass reads at the
  moment it runs: every binding, pipeline and texture is identical between runs, and a replay of the pass comes out as
  the usual image.
- **macOS (Metal) and a real Steam Deck** aren't verified. Metal makes its mips natively, so the fix doesn't run there.

## [0.14.0] — 2026-11-23

0.14.0: RFC 0013 phase 2, the particle transmittance map, asked for by Be The Bullet Hell v2 once its owner
picked the lit smoke (`LIT_PARTICLE` at albedo gain 0.38) as its default. Batches with a new flag draw their coverage
into a map in sun space. Lit particles read it, so a smoke column's lee side darkens; with `particle_shadow` 2 so do the
surfaces the sun shadows, so the column's shadow falls on the street.

Nothing changes until a host sets the lighting's new byte and flags a batch: with nothing set every frame draws byte for
byte as 0.13.0's. Seven shader variants compile anew (four of the scene fragment shader's, the three lit particle ones)
and two shaders are new (78).

Tested on Windows (Vulkan, RTX 3070 Ti), on `feature/0.14.0-particle-shadow` merged with v0.13.0:
- `check.ps1` from a cold build passes 41/41: 0.13.0's 40 (with the eight `*_runs_verify` runs) and the lit particle
  smoke's own verify run, new. All 78 shaders build (SPIR-V and MSL), and the public headers compile clean under
  `/W4 /WX`.
- The Swift build is clean, and the full Swift suite runs 301 tests: 2 skipped, 0 failures.
- **Identity:** v0.13.0's references come from a build of its release checkout (`b223e7be`), out of tree. Every image
  both builds write (the flags, font, height lift, lit particle, prewarm, RC tops, runs, SDF terrain, scene target and
  world detail smokes): 393 images and 18,655,104 pixels a mode; 0 differ, in each of four modes: nothing set;
  `BTBH_SMOKE_SHARED_MESHES=1`; `BTBH_GPU_SCENE_RUNS=0`; and `BTBH_GPU_SCENE_RUNS=verify` against the plain
  references, where every window logs 0 mismatches (5,172 run draws checked, 4 of them the lit particle smoke's). All
  eleven smokes exit 0 in each mode. The lit particle smoke's 28 new images exist only in the new build.
- **Shader artefacts:** against v0.13.0's build (whose shaders are 0.12.0's), 208 of 231 files are the same bytes.
  `production_model.frag`,
  `production_model_2d_shadows.frag`, `production_model_rc.frag` and `production_model_rc_2d_shadows.frag` differ
  (SPIR-V, MSL, reflection), and so do the three `production_particle_lit*.frag` (the unshadowed one's reflection is the
  same), with the three FSR 3 MSL files that differ between any two builds. The unshadowed scene shaders, the fast unlit
  shader and every other shader are unchanged.
- **The header:** the batch is 288 bytes with `flags` at 253; batch bits 0-6 are taken (bit 7 free); the lighting is
  3,340 bytes with `particle_shadow` at 3,337 (3,339 is still free).

Be The Bullet Hell v2 tested the candidate (`cfcc84f7`; the release adds only this file's v2 results and the version) on
an RTX 3070 Ti, on its main at `d925bdca`, on 0.13.0 with the lit smoke on:
- **Nothing set** (`BTBH_QUEUED_UPLOADS=0` on both sides, for 0.13.0's open race): 0 pixels differ from 0.13.0 in day,
  stage 3 at night, rain, dusk on the Deck preset, the map edge, dusk and the glow's night fight. A smoky day fight's
  frame 2400 varies from run to run on 0.13.0 as well (3,497 pixels against itself, scattered single pixels, at most
  57); the candidate's 2,728 against 0.13.0 are within that, and v2 is tracing it on its side. With queued uploads on,
  the same plus the race.
- **The look:** setting 1 darkens the puffs' lee side, and they read as volumes; setting 2 adds a soft shadow on the
  street, subtle at full frame and clear up close; both are weaker under the moon. The quarter map looks almost the same
  at v2's camera. By day on High, setting 1 changes 7.7 % of the frame's pixels, setting 2 14 %. v2's salience (smoke
  kept in) stays 0.38 by day, 0.43 at dusk and 0.41 at night with setting 2.
- **GPU** (median of 2): a fight on the Deck preset 1.175 ms off, 1.196 with setting 2 (+0.02) and 1.202 with 6
  (`2 | QUARTER`); on High 2.996, 3.052 (+0.056) and 3.044. The map pass is about 0.01 ms and setting 1 is free; the
  ground's read is the cost. With three full-screen smoke cards, setting 2 is within noise on the Deck preset and
  +0.03 ms on High.
- **First frames:** with the flagged smoke in its prewarm, the lazy creation log shows no pipeline after frame 1 at
  settings 0, 2 and 6. The prewarm makes 1,273 batches, 1,274 with the flagged copy. Nothing was refused.
- v2 adopts setting 2 at density 1 on High, and 5 (`1 | QUARTER`) on the Deck preset until it's measured on a real Deck.

### Added
- **`BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW`** (batch bit 4, kept for it since 0.11.0) and
  **`BTBH_GPU_SCENE_HAS_PARTICLE_SHADOW`**. A flagged batch draws into the particle transmittance map on frames where
  `particle_shadow` is set and the sun's shadow is on; otherwise the flag does nothing.
  - The map is drawn every such frame, after the shadow maps, with the sun map's matrix (the retained one when the sun's
    map is kept over frames). A `FRONT` billboard faces the sun there (its quad along the matrix's first two rows), so a
    puff shadows with its whole disc; a `Y_AXIS` one turns round y toward the sun; other batches are drawn as they
    stand. The camera's fades don't apply.
  - A fragment's alpha (the albedo's, the vertex's, the instance's and the material's, with the UV rect) becomes optical
    depth `-ln(1 - min(alpha, 0.999))`, times a lit particle's density (`surface_parameters1[3]`, 0 meaning 1). A
    fragment at alpha 1/255 or less, or below `alpha_cutoff`, adds nothing.
  - Each texel keeps one slab: the summed optical depth, its depth-weighted sum (blended `ADD`) and the nearest depth
    (`MIN`), in one RGBA16F texture. A receiver reads it with one bilinear fetch: all the light before the slab,
    `exp(-sum)` past it, the share of the sum between its front and the receiver inside it (the coverage taken as even
    from the front to twice the mean depth less the front).
  - The `_with_visibility` calls' `directional_shadow_visibility` byte keeps a batch out of it (`NO_SUN_SHADOW` doesn't);
    `scene_visibility` doesn't apply.
  - Only on a static, unlifted, undug batch drawn in the transparent pass, of surface variant `NONE`, `SOFT_PARTICLE` or
    `LIT_PARTICLE`: the present (and the prewarm) fails with `BTBH_GPU_INVALID_ARGUMENT` on any other, naming the
    batch ("GPU scene batch N: flags PARTICLE_SHADOW: ...").
- **`BTBHGPUSceneLighting.particle_shadow`** (byte 3,337 on 64-bit, the old `directional_shadow_reserved[0]`; the struct
  keeps its 3,340 bytes) and its values **`BTBH_GPU_SCENE_PARTICLE_SHADOW_OFF`** (0), **`_PARTICLES`** (1: the lit
  particles read the map), **`_GROUND`** (2: so do the opaque surfaces the sun shadows, lit and unlit modes 2 and 3),
  **`_READERS`** (3, the mask of those) and **`_QUARTER`** (4, or'd in: the map at a quarter of the sun map's size each
  way instead of half). Readers 3 or a bit above 2 fail the present.
  - The map is 1024 x 1024 (8 MiB) at half under the default 2048 sun map, 512 x 512 (2 MiB) at a quarter; 512 and 256
    under a 1024 one. It and its pipeline are made by the first frame or prewarm that draws them, made anew when the
    sun map's or the setting's size changes; a host that never sets the byte holds neither.
- New shaders: **`production_particle_transmittance.vert`** and **`.frag`** (the map's draw), beside the host's static
  vertex shader, and `production_particle_shadow.hlsli` (the slab's read). A frame that draws the map without them fails
  naming the file. 78 shaders.
- Prewarm: the map's texture and pipeline join `btbh_gpu_window_scene_prewarm` and the render target's prewarm, through
  the model pipelines' step. In the smoke, the renders after the prewarm make no pipeline, shader, sampler or texture.
- Tests: the lit particle smoke's particle shadow checks (the lee side and the street against the CPU's slab, half and a
  quarter, runs, flagged and unflagged batches interleaved, the refusals, prewarm, old shaders: 176 checks, 126 before),
  now also run under `BTBH_GPU_SCENE_RUNS=verify` (`btbh_gpu_lit_particle_smoke_runs_verify`); the particle test's slab
  and refusals (22,496 checks); the shader and order tests; the frame bench's `smoke-shadow`, `smoke-ground` and
  `+quarter` modes, `BTBH_FRAME_BENCH_PRESET=high` (1920 x 1080) and `BTBH_FRAME_BENCH_SUN_MAP`.
- Swift: nothing. The Swift layer sets no batch flags and doesn't expose `particle_shadow`.

### Changed
- **`production_model.frag.hlsl`'s shadowed variants** (`production_model.frag`, `_2d_shadows`, `_rc`, `_rc_2d_shadows`)
  take the map in their last free slot: t15 in the full variant (its 16th sampler, SDL's last), t14 in `_2d_shadows`. A
  fallback is bound there when the frame's surfaces don't read it. With `particle_shadow` 2 the map's transmittance
  multiplies the sun's visibility in the lit path and the shadow's visibility of unlit modes 2 and 3, behind
  `directional_shadow_controls.w` (0 before, 0 off). The core makes these pipelines with 16 and 15 samplers (15 and 14
  before). **The full scene shader now binds all 16 of SDL's samplers:** a later texture in it needs one freed first
  (the sun map's second, comparison binding through `GatherCmp`, or the world detail's three maps as one array) or a
  shader of its own, as the lit particle took.
- **`production_particle_lit.frag.hlsl`:** the map after the shadow maps (t9; t8 in `_2d_shadows`; 10 and 9 samplers),
  the sun's share times its transmittance with `particle_shadow` 1 or 2. Its `ParticleFrame` block grows from 176 to 192
  bytes (`particle_shadow_controls`).
- **A lit particle's `surface_parameters1[3]`** is its density in the map; it is refused only below 0 (0.11.0 to 0.13.0
  refused anything but 0).

### Measured
Under the machine's perf lock (18:39:07 to 18:40:45; the off cost 18:56:01 to 18:56:28), on an RTX 3070 Ti (Vulkan):
the frame bench's burning fight (170 lit puffs in one batch, 5 columns of 12 and 110 low ones, every puff flagged), 60
rounds, the paired median and its 90 % interval. The map pass is in `shadow_ms`, the lit particles' read in
`transparent_ms`, the ground's in `main_ms`.

| | Deck preset (960 x 600 to 1280 x 800, 1024 sun map) | 1920 x 1080 (2048 sun map) |
| --- | --- | --- |
| Map pass, half / a quarter | +0.009 / +0.003 ms | +0.013 / +0.007 ms |
| Lit particles' read | +0.000 to +0.001 ms (not resolved) | +0.004 ms |
| Ground's read, half / a quarter | +0.042 / +0.035 ms | +0.084 / +0.077 ms |
| Frame, `particle_shadow` 1, half / a quarter | +0.006 / +0.003 ms | +0.017 / +0.006 ms |
| Frame, `particle_shadow` 2, half / a quarter | +0.048 / +0.045 ms | +0.101 / +0.089 ms |

- The map pass grows with the map's texels: on a 8192 sun map (the map 4096² or 2048²) +0.127 and +0.036 ms.
- The ground's read is a fetch and the slab for every shaded opaque fragment (overdraw included), smoke over it or not,
  so it follows the view's shaded fragments, not the smoke.
- **Off:** nothing to pay. v0.12.0's shaders (v0.13.0's are the same files) against this build's under this core (Deck
  preset, 60 rounds; measured before the merge with v0.13.0, which changed no shader): mode none, the opaque pass
  -0.001 ms [-0.005, +0.007] and the frame +0.001 ms [-0.002, +0.004]; with the lit smoke, the transparent pass
  +0.0006 ms [+0.0004, +0.0013] (the lit particle shader's unread branch).
- An earlier block (18:22 to 18:23) ran while other sessions' unlocked game runs kept the GPU at 100 %; it resolved
  nothing and isn't used.

### Upgrading
- Nothing to set: a host that leaves `particle_shadow` 0 or flags no batch draws as before. Rebuild the scene shaders
  (the seven variants changed, two are new): with 0.13.0's lit particle or scene shaders a frame that draws the map fails
  naming the shader, and without the map's shaders it fails naming them.
- Rust hosts with bindgen regenerate the bindings: `directional_shadow_reserved` (one byte) becomes `particle_shadow`;
  `..Default::default()` leaves it 0. A host that left garbage in it now gets `BTBH_GPU_INVALID_ARGUMENT` for readers 3
  or a bit above 2.
- v2: flag the lit smoke's batch with `BTBH_GPU_SCENE_BATCH_PARTICLE_SHADOW` (the columns' puffs at least; the low smoke
  may stay out of the map), set `particle_shadow` 2 on desktop and 1 on the Deck (or `1 | QUARTER`), and prewarm with
  them. `surface_parameters1[3]` thins or thickens the smoke's shadow without changing its look.

### Known
- **One slab per texel** (decision 11): puffs stacked along a sun ray are one column. Two columns on one ray would share
  a slab, the receivers between them taking part of the far one's shadow.
- **The map is the sun's alone:** the fill, the spot, the omni light, the lamps and the radiance cascades' own passes
  don't read it.
- **The scene shader's sampler slots are full** in its full variant (above).
- **0.13.0's queued-upload race** (v2's heat ray capture varies from run to run) is still open here; it is being fixed
  separately.
- **One start of v2's exited with 136 during its load**, with no log line and no Windows error report: its first run with
  setting 2 after the build (High, 1280 x 720, a first prewarm of 6.1 s). It didn't recur in 21 more starts. Not
  explained.
- **macOS (Metal), the Vulkan validation layers and a real Steam Deck** aren't verified.

## [0.13.0] — 2026-11-23

0.13.0: the renderer's own backlog; nobody asked for these.
- **`BTBH_GPU_SCENE_RUNS=verify`**, a permanent debug mode: every draw that continues a same-material run (RFC 0011)
  checks that the run key covers what the passes read. CTest runs the smokes with runs in it.
- **SDF terrain updates** (Be The Bullet Hell v1's budget spikes, RFC 0007): chunk meshes go through the window's
  upload queue, and a budgeted update meshes one chunk at a time.
- **The Vulkan exit stall** (v1): a Vulkan device starts with a 32 MiB upload staging budget.
- **Descriptor pools after a load** (0.7.0's 25–28 ms frame): the prewarm lets SDL take its descriptor-set caches back.

With nothing set every frame draws byte for byte as 0.12.0's, and no shader changed. (Be The Bullet Hell v2's heat ray
capture varies from run to run in both; see Known.) Three things do change with nothing set, none of them in a frame:
when an SDF terrain's meshes reach the GPU (in the next scene's copy pass, before it draws, instead of in the update),
the memory a Vulkan device keeps for uploads (up to 32 MiB), and a prewarm after uploads, which now waits for the GPU
once.

Tested on Windows (Vulkan, RTX 3070 Ti), on `feature/0.13.0-backlog`:
- `check.ps1` from a cold build directory passes 40/40: 0.12.0's 32 and the eight `*_runs_verify` runs. All 76 shaders
  build (SPIR-V and MSL), and the public headers compile clean under `/W4 /WX`.
- The Swift build is clean, and the full Swift suite runs 301 tests: 2 skipped, 0 failures. One source probe now
  counts the shadow pass's uniform pushes through `btbh_gpu_scene_run_push_vertex_uniforms` instead of
  `SDL_PushGPUVertexUniformData`.
- **Identity:** v0.12.0's references come from a build of the release checkout (`8a5c9e1d`), out of tree; the SDF
  terrain smoke's frames (new in this release) from the new smoke compiled against v0.12.0's header and core. Every
  image both builds write (the flags, font, scene target, height lift, prewarm, runs, RC tops, world detail, lit
  particle and SDF terrain smokes): 383 images and 18,354,048 pixels a mode; 0 differ, in each of four modes:
  - nothing set;
  - `BTBH_SMOKE_SHARED_MESHES=1`;
  - `BTBH_GPU_SCENE_RUNS=0`;
  - `BTBH_GPU_SCENE_RUNS=verify`, against the references with nothing set.

  Every smoke passes in each mode, the mesh queue smoke included. The runs smoke's four waterfront images and the flags
  smoke's six look-runs images exist only in the new build. The craters bench's 16 frames, each rendered after the
  update that switched its crater (so the queued meshes had to be there), are byte for byte v0.12.0's core's.
- **Run verify over the smokes** (each window's totals, 0 mismatches in all): the runs smoke 3,646 run draws checked,
  flags 82, world detail 771 (five windows), RC tops 422, SDF terrain 86, mesh queue 139, scene target 22, lazy
  creation 650. The height lift, lit particle, prewarm, font and model texture share smokes draw no run.
  - With `roughness` dropped from the run key on purpose, the flags smoke logs `fragment uniform slot 0
    (BTBHGPUSceneFragmentUniforms): material_factors (+8)` and fails.
  - With `flags2` dropped instead, the flags smoke's new runs-next-to-KEEP_CASCADES_LOOK case differs by 96–182 pixels
    from runs off. Its verify run logs `unlit_enabled (+0)`, `another pipeline than the one bound`, `80 bytes ...
    against the 32 held` (the extension block) and `14 bound against the 3 held` (the samplers).
- **Shader artifacts:** no shader source changed; against v0.12.0's build 228 of 231 files are byte-identical, the
  other three the FSR 3 MSL files that differ between any two builds.
- **The header:** two macros (`BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET`, and the package-internal
  `BTBH_GPU_SCENE_HAS_RUN_VERIFY`); no struct, enum or function signature changed.

Be The Bullet Hell v2 tested the candidate (2859fb54; the release adds only a smoke case and this file's corrections)
on an RTX 3070 Ti, on its main at 1a31d2a9, on 0.12.0:
- **Nothing set:** 0 pixels differ from 0.12.0 in day, night, rain, the Deck preset, the map edge and dusk, and in its
  fights (the night glow at frames 900 and 2400, dusk, the heat ray at frame 1800). Its heat ray capture at frame 1200
  varies from run to run, in 0.12.0 too (Known).
- **First frames** (lockstep, the Deck preset, 0.12.0 → 0.13.0): a stage load's frame 125.7 → 121.5 ms, its prewarm
  23.2 → 46.0 ms, its present 34.7 → 7.1 ms; frame 2 2.1 → 1.1 ms; stage 2's start 105.0 → 104.0 ms. v2 prewarms only
  when its graphics, time of day or rain change, and nothing is made lazily after frame 1.
- **`BTBH_GPU_SCENE_RUNS=verify`:** 0 mismatches in every run: 18,558,744 run draws over two stages on the Deck preset,
  18,934,160 with the glow, 30,756,289 on High at night with the glow and the heat ray.
- **The 32 MiB default budget** changes nothing for v2, which sets 128 MiB.

### Added
- **`BTBH_GPU_SCENE_RUNS=verify`** (read once a present, like `=0`): runs stay on, and every draw that continues a run,
  in the opaque, transparent, refraction, shadow (each map and face) and cascade-source passes, builds the uniforms,
  samplers, storage buffers, pipeline and stencil reference it would push and bind without the run and compares them
  with what the pass holds: each uniform block byte for byte at the size it would be pushed with. A checking draw
  pushes and binds nothing, so the frame is the frame with runs on.
  - A difference is logged with `SDL_Log` (the first 64 a window finds), as a line starting
    `BTBH_GPU_SCENE_RUNS=verify: mismatch` that names the pass, the batch, the uniform slot and the first field the
    difference touches, for example `fragment uniform slot 0 (BTBHGPUSceneFragmentUniforms): material_factors (+8)`.
    A window destroyed after it checked logs its totals.
  - Package-internal: the scene telemetry's `run_verify_draw_count` and `run_verify_mismatch_count` (a present's),
    and `btbh_gpu_window_scene_read_run_verify` (a window's life, renders into a target included, whose telemetry
    the window doesn't keep), with `BTBH_GPU_SCENE_HAS_RUN_VERIFY`.
  - Off, a push or bind costs one test more (the wrappers are forced inline): nothing measurable (Measured).
  - It started as the 0.10.1 investigation's temporary patch (the main pass only); the shadow and cascade-source passes
    and 0.11.0's and 0.12.0's state (the lift's sampler and block, the lit particles' samplers and block, the light
    factor and UV rect bits, flags2) are new.
- **CTest's `*_runs_verify`:** the eight smokes whose scenes have runs (runs, flags, world detail, RC tops, SDF
  terrain, mesh queue, scene target, lazy creation) run again with `BTBH_GPU_SCENE_RUNS=verify`; the core's mismatch
  log fails them (`FAIL_REGULAR_EXPRESSION`), and the runs and flags smokes also read the window's counts at their end
  and fail on a mismatch or on nothing checked (`Tests/btbh_gpu_smoke_runs_verify.h`). `check.ps1` and `check.sh` run
  them with the other tests. (The height lift, lit particle and prewarm smokes draw no run.)
- **The runs smoke's waterfront** (the 0.10.1 probe made coverage): v2's rainy quay (wet ground and paving, bollards,
  `SURFACE_WATER` tiles, kit pieces before and after them, a model whole and slot by slot, a kaiju's orthographic spot
  shadow with its occluder darkening, SSR with `SURFACE_REFLECTIVITY`, contact HBAO) with runs of each batch kind added
  since 0.10.0: lifted pieces on a heightfield, `INSTANCE_LIGHT_FACTOR` boxes (each instance its own light),
  `INSTANCE_UV_RECT` pieces (each its own atlas cell), lit particles, and beams with `FLAGS2_KEEP_CASCADES_LOOK` and
  without under additive cascades with `KEEP_HBAO`. Two frames of two mixes, own and shared buffers, runs on and off:
  the same bytes; presented, 74 geometry, 93 shadow and (with the cascades) 4 cascade-source draws continue a run.
- **The SDF terrain smoke:** `BTBH_SDF_TERRAIN_DUMP=<dir>` writes the frames that don't depend on the update budget's
  timing; `BTBH_SMOKE_BENCH=craters` times v1's craters (Measured), splitting each update with the package-internal
  `btbh_gpu_sdf_terrain_update_times` (the bricks, the meshing, the switch, the GPU vertices, the meshes' uploads and
  the mask's).
- **The stage bench** times the exit step by step (`BTBH_STAGE_BENCH_EXIT_EXTRA`, `BTBH_STAGE_BENCH_EXIT`), and
  `BTBH_STAGE_BENCH_STAGING_MB` sizes its staging mode's budget.
- **`BTBH_GPU_DEFAULT_UPLOAD_STAGING_BUDGET`** (32 MiB) and the environment variable
  **`BTBH_GPU_UPLOAD_STAGING_BUDGET=<bytes>`**, read when a device is made: the budget it starts with (0: none).

### Changed
- **SDF terrain: a chunk's mesh goes through the window's upload queue** (no API change). A switched chunk's custom
  mesh was updated, or made, with two transfer buffers and a command buffer of its own (0.13–0.17 ms each on Vulkan),
  after the update's budget had run out. Now the update copies its data into the queue (an update with
  `BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED`; a new chunk's mesh made with its buffers now and its data queued), and the
  window's next scene, a present or a render into a target, copies it in its one copy pass before it draws. A host
  updates the terrain before the scene that draws it, so that scene shows the new meshes with the new mask, as before
  (the mask is still uploaded in the update). When the queue can't take a chunk (`BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES`),
  it is uploaded at once as before. The dig mask's upload takes its transfer buffer from the staging pool when the
  device has a budget.
- **SDF terrain: a budgeted update without `run_jobs` meshes one chunk at a time**, checking the budget after each. A
  batch of up to 8 chunks sized by the running average of a chunk's time overran the budget by several chunks where
  they cost more than those before. With `run_jobs`, up to 8 still go out together. The chunks, their order and their
  meshes are the same.
- **A device made with `BTBH_GPU_BACKEND_VULKAN` starts with an upload staging budget of 32 MiB**
  (`btbh_gpu_device_set_upload_staging_budget`, 0.11.0), when no other device has the pool; Metal starts with none.
  Uploads take ranges of a few pooled transfer buffers (up to 32 MiB of host-visible memory, kept until the budget is
  lowered or the device shuts down) instead of one buffer each. Why: SDL 3.4 on Vulkan gives every transfer buffer an
  allocation of its own and frees a released one only in a submit that presents, or in `SDL_DestroyGPUDevice` (about
  0.1 ms each here), so every upload since the last presented frame waited for the exit (v1's `VULKAN_DestroyDevice`
  stall). `BTBH_GPU_UPLOAD_STAGING_BUDGET=0` or a budget of 0 restores 0.12.0's behaviour. Uploads and frames are the
  same to the byte.
- **The prewarm waits for the GPU once after uploads (Vulkan).** When the core submitted command buffers since the
  device's last presented frame (a level's uploads, renders into targets), `btbh_gpu_window_scene_prewarm` (and its
  `_render_to_target` form) ends with `SDL_WaitForGPUIdle`. SDL 3.4 hands every command buffer a descriptor-set cache
  from a pool and takes them back only in a submit that presents, or in a wait: a load's uploads emptied the pool, and
  the first frame after the load drew with an empty cache, making 15 descriptor pools in its draws (about 0.5 ms; in
  one of the three loads of a run 24 ms, the driver stalling in one of them). The core counts its submissions for this (package-internal macros over
  `SDL_SubmitGPUCommandBuffer` and `SDL_SubmitGPUCommandBufferAndAcquireFence`). With nothing submitted since the last
  presented frame, nothing waits.
  - The wait costs as long as the GPU still runs the load's uploads, and that time comes off the first frame: it moves
    the cost, for a small net gain, rather than adding 0.3–0.5 ms. Be The Bullet Hell v2's stage load (Deck, lockstep,
    0.12.0 → 0.13.0): the prewarm 23.2 → 46.0 ms, the first frame's present 34.7 → 7.1 ms and its submit 27.8 → 1.2 ms,
    the load frame 125.7 → 121.5 ms in all. In the renderer's stage bench, whose loads are small, the prewarm grows
    from 0.08 ms to 0.3–0.5 ms (Measured).

### Measured
Windows, RTX 3070 Ti, Vulkan, no debug device. Every number here was taken under the machine's perf lock, in three
blocks (11:39:34–11:39:52, 11:55:15–11:55:49 and 12:11:00–12:11:17), with other sessions free to run around them.
v0.12.0 is the release checkout built out of tree; a bench built against its header and core where the bench is new.
- **`BTBH_GPU_SCENE_RUNS` unset costs nothing.** The frame bench's CPU mode, its ring with runs (`ring+sorted+arena`,
  2,001 batches without the ring), three alternating processes a build: the frame without the ring encodes its geometry
  in 0.219, 0.232 and 0.222 ms against v0.12.0's 0.218, 0.221 and 0.221 (process medians), and a ring batch costs the
  same 0.09 µs. (The first build, whose wrappers weren't inlined, took 0.239–0.252 ms there.)
- **SDF terrain updates** (the SDF terrain smoke's `BTBH_SMOKE_BENCH=craters`: v1's 0.5 m cells, 32-cell chunks and
  smooth normals over 96 x 96 m, 12 craters of 13 m, some across chunk corners and some over earlier ones; a scene
  rendered after every update; three alternating processes a build, then two):

  | | v0.12.0 | 0.13.0 |
  | --- | --- | --- |
  | Updates for 12 craters, no budget | 40.5–42.2 ms (3.4–3.5 a crater) | 33.0–33.1 ms (2.75) |
  | Of it, the chunk meshes' uploads (57: 32 made, 25 updated)¹ | 7.3–8.5 ms | 0.4 ms |
  | Of it, the dig mask's 12 uploads¹ | 1.0–1.1 ms | 0.5–0.6 ms (from the pool) |
  | Slowest call with a 2,000 µs budget | 3.5–4.2 ms | 2.33–2.36 ms |
  | 90th percentile of those calls | 2.4–2.7 ms | 2.24–2.25 ms |
  | The renders after the unbudgeted updates (24) | 2.7–3.4 ms | 2.9 ms |

  ¹ v0.12.0's split comes from the branch before the fix: v0.12.0's upload path with 0.13.0's timers.

  - Where an unbudgeted crater's update goes (0.13.0's timers, the branch before the fix): bricks 1.05 ms, meshing
    1.6 ms, the switch 0.07, the GPU vertices 0.01, the meshes' uploads 0.6–0.7 and the mask 0.09. The renderer's
    part was the uploads: a fifth of the update, all of it after the budget.
  - The queue alone (no budget) gave 34.2–35.0 ms; the slowest budgeted call stayed at 4.06–4.13 ms until the meshing
    went one chunk at a time. That call's split: 232 bricks in 1.71 ms, then 5 chunks meshed in one batch, 2.37 ms.
  - v0.12.0 with a 16 MiB staging budget also got to 34.9–35.2 ms: its own-buffer meshes take pooled buffers since
    0.11.0. The queue saves the per-chunk submission on top, and needs no budget.
- **The exit** (the stage bench: v2's Deck-preset stage, 140 uploads a load, then its exit timed step by step):

  | | v0.12.0 | 0.13.0 |
  | --- | --- | --- |
  | After a stage's frames, nothing pending | 51.1–53.7 ms | 50.2–53.7 ms |
  | 500 textures, meshes and instance buffers made just before it (1,500 uploads, no frame after) | 245.9–246.2 ms | 82.1–82.9 ms |
  | Of it, `btbh_gpu_device_shutdown` | 232.4 ms | 70.1–70.6 ms |
  | Making those 1,500 uploads | 207–210 ms | 125–126 ms |

  - With 2,000 extra (6,000 uploads), the branch before the default took 850 ms without a budget and 136 ms with
    32 MiB.
    The stall grows with the uploads made since the last presented frame: about 0.13 ms each.
  - SDL instrumented (a scratch build, reverted): with the 1,500 uploads, `SDL_DestroyGPUDevice` found 2,029
    allocations (1,418 MB) and spent 182 ms in `vkFreeMemory` (0.09 ms each), 2 ms in SDL's region bookkeeping and
    36 ms in `vkDestroyDevice`; with a 128 MiB budget, 33 allocations, 16.5 ms and 31 ms.
  - What doesn't help (without a budget): destroying nothing before the window (247 ms), `SDL_WaitForGPUIdle` first
    (252 ms). A
    canvas-only present after the destroys moves 172–183 ms into that present (the exit stays 241–252 ms).
  - Budgets of 8, 32 and 128 MiB: 80.5, 77–79 and 68–70 ms.
- **The first frame after a load** (the stage bench, 4 loads a process, two processes a build):

  | | v0.12.0 | 0.13.0, no budget | 0.13.0 |
  | --- | --- | --- | --- |
  | Its scene present | 1.51–2.38 ms | 1.00–1.13 ms | 1.00–1.07 ms |
  | Of it, the opaque pass's encode (where SDL made the descriptor pools) | 0.90–1.72 ms | 0.59–0.65 ms | 0.59–0.63 ms |
  | Its canvas's submit (SDL freeing the load's upload buffers) | 14.0–15.9 ms | 13.5–14.9 ms | 2.0–6.0 ms |
  | The frame | 15.8–17.8 ms | 14.5–16.1 ms | 3.1–7.1 ms |
  | The prewarm | 0.08 ms | 0.33–0.48 ms | 0.28–0.45 ms |
  | The load's 48 kit meshes | 5.6–7.9 ms | 5.6–7.5 ms | 1.2–1.8 ms |

  - SDL instrumented: before the fix, the first frame after each load made 15 descriptor pools, 0.50–0.51 ms, and
    once in three loads 24.4 ms (one `vkCreateDescriptorPool` took 23.9 ms): the 0.7.0 frame. With the fix, none in
    6 loads. The first frames a device ever draws make theirs still (15 pools and 55–87 uniform buffers in each of
    the first 3–4 frames, 0.5–0.6 ms).
  - The lazy creation log can't show this: the pools are made inside SDL's draws, not in a call it times.

### Upgrading
- Nothing to do. A host that wants 0.12.0's uploads back sets `BTBH_GPU_UPLOAD_STAGING_BUDGET=0` or calls
  `btbh_gpu_device_set_upload_staging_budget(device, 0)`; a host that set its own budget keeps it.
- A host that calls the prewarm in the middle of play, right after uploads or renders into targets, now waits there for
  the GPU to finish them. After a load the prewarm takes longer by about the time the GPU still needs for the load's
  uploads (v2: 23 → 46 ms), and the first frame shorter by more (its present 34.7 → 7.1 ms).
- No public struct changed (bindings stay as they are). The package-internal scene telemetry struct, which the Swift
  layer reads, grew two fields at its end.

### Known
- `BTBH_GPU_SCENE_RUNS=verify` checks what goes through its helpers: the uniform blocks, samplers, storage buffers,
  stencil reference and pipeline a batch pushes and binds for its run. The vertex and index buffers (bound per
  geometry) and the cascade-source pass's pipeline (bound per geometry, before the run's check) aren't part of a run
  and aren't checked.
- The dig mask is still uploaded in the terrain's update (one submission, about 0.1 ms; half that from the staging
  pool). A host that updates the terrain while a presented scene waits for its canvas still gets the new mask in that
  frame with the old meshes, as in 0.12.0.
- The first three or four frames a device ever draws still each make their descriptor pools (15, about 0.5 ms): SDL
  makes a cache for each command buffer in flight.
- **Be The Bullet Hell v2's heat ray capture varies from one run to the next, and 0.12.0's does too.** This is v2's
  item 4 on the 0.13.0 candidate: not a regression of runs, and not fixed here.
  - **The capture:** night, additive cascades, KEEP_HBAO with contact AO, SSR, the heat ray's shimmer; its frame 1200.
  - **What varies:** the frame is one of a few images. The largest is 3,418 pixels off the usual one, almost all within a
    level or two, around the beam's glow and shimmer and on lit windows.
  - **How often, under a 16-core CPU load:**
    - v0.12.0's build: 6 captures of 10, then 3 of 10.
    - 0.13.0's builds with test switches present but off: 6 of 10 and 4 of 10.
    - The shipped build: 1 of 10 with runs on (the 3-pixel image), 1 of 5 with runs off, none in 5 in verify mode.
  - **Where it starts:** hashes of the captured frame's targets place it in the opaque pass's emission and ambient
    targets in some runs. In others it first shows after the SSR resolve and the transparent pass. Everything the
    cascades make is identical in every run.
  - **What removes it:** waiting for the GPU after each submit (18 captures of 18), or a full barrier at every SDL
    transition or before every pass (patched builds, 40 of 40), makes every capture the same image, 0.12.0's
    reference. No single pass's barrier does, and neither does waiting before the submit.
  - **What it points at:** a hazard across frames, the next frame's data written while the previous frame's draws still
    read it.
  - **v2's switches** (on v0.12.0's build, under the same load):
    - `BTBH_QUEUED_UPLOADS=0` (whole-buffer, cycled uploads instead of 0.11.0's queued partial ones) never gives the
      3,418-pixel image: none in 10, and two 1- and 6-pixel images once each.
    - `BTBH_UPLOAD_BUDGET_MB=0` still gives it (3 of 10).
    - So it goes through the queued partial uploads into persistent instance buffers. Either the renderer's in-place
      copies are at fault, or v2 queues a region the previous frame still reads.
- Not run here: Metal (`check.sh` on the Mac), the Steam Deck, the Vulkan validation layers, and v1 itself.

## [0.12.0] — 2026-11-23

0.12.0: two additions to `BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO`, both asked for by Be The Bullet Hell v2
(0.11.0's two Known items about the flag):
- **A per-batch opt-out from its transparent routing**, in a new second byte of batch flags
  (`BTBHGPUSceneGeometryBatch.flags2`, `BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK`): v2's weapon beams and glows
  keep the cascades' point-light boost while its light overlays draw as without the cascades.
- **Its ambient part with contact AO and the SSAO:** with the flag, contact AO (`ssao_contact` 1) and the SSAO
  (`ssao_enabled` 1) under additive cascades darken what they darken without the cascades. With nothing glowing, a frame
  is the frame without the cascades. **This changes frames drawn with the flag** under additive cascades with contact
  AO (v2's setting since 0.11.0) or the SSAO.

Without the flag, and with it and the HBAO's `ssao_contact` 0 (0.9.0's path), every frame draws byte for byte as
0.11.0's. One shader changed: `production_model.frag.hlsl`, whose three radiance-cascades variants
(`production_model_rc*.frag`) compile anew; the plain variants and every other shader compile to 0.11.0's files.

Tested on Windows (Vulkan, RTX 3070 Ti), on `feature/0.12.0-keep-hbao`:
- `check.ps1` with the GPU smokes passes 32/32 (no new test executable); all 76 shaders build (SPIR-V and MSL), and
  the public headers compile clean under `/W4 /WX`.
- The Swift build is clean, and the full Swift suite runs 301 tests: 2 skipped, 0 failures.
- **Identity:** v0.11.0's references come from a build of the release checkout (`84cfff53`), out of tree. Every image
  both builds write (the flags, font, scene target, height lift, prewarm, runs, RC tops, world detail and lit particle
  smokes): 358 images and 17,714,048 pixels a mode; 0 differ, in each of three modes:
  - nothing set;
  - `BTBH_SMOKE_SHARED_MESHES=1`;
  - `BTBH_GPU_SCENE_RUNS=0`.

  The SDF terrain and mesh queue smokes pass in each mode. The flags smoke's 18 new images exist only in the new build.
  Its gallery's seven new unset frames were checked against the new smoke built against 0.11.0's header and core: 35
  gallery images, 0 differ, in each mode. Run on 0.11.0's core, the new smoke fails where it should: contact AO with
  `KEEP_HBAO` by day differs from the cascades off (233 pixels, up to 26 levels).
- **Shader artifacts:** against v0.11.0's build only `production_model_rc.frag`, `production_model_rc_2d_shadows.frag`
  and `production_model_rc_unshadowed.frag` differ (SPIR-V and MSL; their reflection is the same), with the three FSR 3
  MSL files that differ between any two builds.
- **The header:** the batch is 288 bytes, with `flags` at 253, `flags2` at 254 and `ssao_reserved[1]` at 255; batch bits
  0–3, 5 and 6 are taken (bit 4 RFC 0013 phase 2's, bit 7 free); flags2 bit 0 is taken; the 34 `HAS_` macros are each
  defined once.

Be The Bullet Hell v2 tested the candidate (957533cc) on its 0.11.0 adoption.
- **Nothing set:** 0 pixels differ from 0.11.0 by day, at night, in rain, on the Deck preset, at the map edge and at
  dusk. Two runs of each build match. `flags2` stays 0 from `Default`.
- **Its glow views**, which set `KEEP_HBAO` with contact AO, change only through the new ambient part.
  - At night, the lamp pools on cars and facades get darker: 5136 pixels by over 8 levels, up to 91.
  - At dusk, 5921 pixels change, 78 % of them brighter, because contact AO no longer darkens the cascades' bounce.
- **`KEEP_HBAO` with contact AO** under additive cascades with nothing glowing: 0 pixels differ from the cascades off,
  lamp pools included, with SSR and at dusk. 0.11.0 differed there by 5106 pixels, up to 94 levels.
- **`KEEP_CASCADES_LOOK`:**
  - Its flagged batches get the point-light boost back; the others stay as under `KEEP_HBAO`.
  - Without the cascades the flag changes nothing.
  - With its prewarm copying the flagged batches, the lazy creation log shows nothing after the first frame.
- **GPU** (cascades Low, stage 3 at night, medians):

  | Preset | 0.11.0 | 0.12.0 |
  | --- | --- | --- |
  | Deck, static | 1.637 ms | 1.638 ms |
  | Deck, fight | 1.692 ms | 1.691 ms |
  | High, static | 4.030 ms | 4.030 ms |
  | High, fight | 4.276 ms | 4.282 ms |

  On High the AO's part grows by 0.06 ms, as the HBAO now runs before the cascades, and the main pass shrinks by
  0.01 ms.

### Added
- **`BTBHGPUSceneGeometryBatch.flags2`**, the batch flags' second byte: byte 254 on 64-bit, right after `flags`, the
  old `ssao_reserved[0]`. The batch keeps its 288 bytes; `ssao_reserved` keeps one byte (255). The byte was in the run
  key already and stays there. Its bits are its own (they don't go in `flags`). An unknown bit fails the present and
  the prewarm with `BTBH_GPU_INVALID_ARGUMENT`. Batch bit 7 stays free, and bit 4 stays RFC 0013 phase 2's.
- **`BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK`** (flags2 bit 0) and
  **`BTBH_GPU_SCENE_HAS_BATCH_KEEP_CASCADES_LOOK`**. Under additive cascades with `KEEP_HBAO`, a transparent unlit batch
  with the bit draws as under the cascades without `KEEP_HBAO`: with the cascades' scene shader
  (`production_model_rc*.frag`), which adds the point lights, the dark scene's darkening, spot and glow, and unlit 2
  and 3's sun shadow, instead of the fast unlit shader. Its fragment block is the one it has there, too (the flag's
  scene-target bits cleared), so it draws byte for byte as without `KEEP_HBAO`.
  - Only a batch the fast unlit shader would draw is affected (unlit, in the transparent pass, no surface variant, no
    world detail texture, no table with `map_layers`), and only under additive cascades with `KEEP_HBAO`, outside the
    cascades' debug views. Elsewhere it changes nothing.
  - The batch takes the pipeline it takes under the cascades without `KEEP_HBAO`, and the prewarm makes it for a
    batch with the bit. No new shader.
- The flags smoke (`check_keep_cascades_look`): a beam (a long thin additive unlit box) by the neon, nothing glowing,
  additive cascades, no AO, no shadow and the sun's. With `KEEP_HBAO` the frame is the frame without the cascades; with
  the bit on the beam too it is the frame under the cascades without `KEEP_HBAO`, byte for byte, and the two differ
  (146 pixels, up to 12 levels). With contact AO and street lamps, and with the HBAO, the bit changes the beam's pixels
  alone (148 and 147). The bit changes nothing without the cascades, under cascades that aren't additive, under
  additive ones without `KEEP_HBAO`, in a debug view, on an opaque unlit box, on every batch of a street without a beam,
  or on the beam drawn lit. Prewarming the three flagged scenes in a fresh window made 34 pipelines; their renders then
  made 0.
- The refusals: flags2 bits 1 to 7, each with bit 0, at the present and at the prewarm; bit 0 alone is taken. The order
  test: flags2's offset and bit, the macro, and flags2 in the run key (61 fields over 288 bytes).
- Swift: nothing. The Swift layer sets no batch flags and doesn't expose `KEEP_HBAO`.

### Changed
- **`BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO`'s ambient part applies with contact AO and the SSAO** (asked for
  by Be The Bullet Hell v2). Under contact AO, v2's opaque lit surfaces in a street lamp's pool (a car's roof, a
  facade) came out up to 94 levels brighter than without the cascades, with the flag or without. The cause: the
  cascades' scene shader carries the street lamps' light in the emission target, and contact AO keeps the emission
  target's light undarkened. It does the same for an opaque unlit surface's colour (0.11.0's smoke: 237 pixels, up to
  26 levels). 0.9.0 to 0.11.0 applied the ambient part with the HBAO's `ssao_contact` 0 only.
  - **The SSAO** (`ssao_enabled` 1): the opaque pass writes the scene's own ambient targets (as with the HBAO), and the
    SSAO's resolve darkens the ambient light from them, as without the cascades (its mode 1; `ao_contact_strength` and
    `ao_direct_share` no longer apply there).
  - **Contact AO** (`ssao_enabled` 2, `ssao_contact` 1): the opaque pass writes the scene's own targets too, with the
    emission in the ambient target's rgb (the cascades' scene shader, `unlit_enabled` bit 10), which contact AO reads
    instead of the emission target. Contact AO reads no ambient light, and the emission target carries the albedo for
    the cascades' resolve. The HBAO's passes run after the opaque pass and before the cascades, over the scene the
    cascades then compose with their bounce light. So contact AO darkens the scene's own light as it does without the
    cascades, and the bounce light isn't darkened: without the flag, as with it in 0.11.0, contact AO comes after the
    cascades and darkens it with the rest. The HBAO's debug view (`ssao_debug_view`) stays after the cascades and shows
    the occlusion as before.
  - Screen-space reflections weigh each surface by its reflectivity's luminance there, as with the HBAO under the flag.
  - **No AO:** nothing darkens the scene, so a frame with nothing glowing already equals the frame without the cascades,
    with the flag or without. The flag changes the transparent pass alone there, as before.
  - Under the omni shadow a pixel may differ by a level now and then (the cascades' variant of the scene shader rounds
    that light apart from the plain one, as 0.10.0 noted): in the smoke, at most 1 pixel by 1 level a frame.
  - **This changes frames drawn with the flag under additive cascades with contact AO or the SSAO.** With nothing
    glowing they now match the cascades off. With something glowing, the bounce light near occluded corners is no
    longer darkened by contact AO.
  - The flags smoke (`check_keep_hbao_contact`): nothing glowing, additive cascades, the day street and a night street
    with two street lamps (over the metal box and before the building's front) and the neon, through no shadow, the
    sun's and the omni shadow. With the flag, contact AO and the SSAO render the frame without the cascades: 0 pixels
    differ (under the omni shadow at night 1 pixel by 1 level). Without it they differ (contact AO by day 233 pixels, up
    to 26 levels, the unlit box; at night 1,654 to 1,801, the lamps' pools up to 6 levels; the SSAO 1,544 to 2,331
    pixels, up to 6). No AO renders the frame without the cascades with the flag and without (under the omni shadow 1
    pixel by 1 level). On a street only the bounce light lights, contact AO and the SSAO with the flag render as no AO,
    byte for byte; without it they darken that light (950 and 663 pixels). Contact AO's debug view is the same with the
    flag, without it and without the cascades. With the reflections, contact AO and the SSAO under the flag render as no
    cascades with `SSR_SURFACE_REFLECTIVITY` (0 pixels). 0.11.0's checks: the SSAO case and the opaque unlit box by the
    neon now render the frame without the cascades too, and contact AO and the SSAO left the flag's "ignored" cases (no
    AO joined them).
  - The gallery's new unset frames (`lamps-contact`, `lamps-contact-additive`, `lamps-contact-additive-omni`,
    `lamps-ssao-additive`, `dark-bounce-contact-additive`, `beam-additive`, `beam-contact-additive`) match 0.11.0's
    core's to the byte.
- `btbh_gpu_scene.c`: the HBAO's three passes moved into `btbh_gpu_scene_encode_hbao`, which the old place calls as
  before.
- The Swift suite's source check of the SSAO's mode reads the new condition.

### Measured
Under the machine's perf lock (10:16:45 to 10:17:04), the flags smoke's bench at 1920x1080 on an RTX 3070 Ti
(Vulkan): the night street with its lamps and neon, additive cascades, contact AO (`BTBH_SMOKE_BENCH=contact`), and
the HBAO with SSR (`=hbao`). A frame takes about 1 ms there, so these are small numbers.
- **Off:** nothing to pay.
  - v0.11.0's core and shaders against this build's, three alternating processes of 20 turns, unset: median
    0.967 ms against 0.966 ms a frame (fastest 0.956 against 0.951).
  - The shaders alone (this core, 0.11.0's shaders in a second window, 30 turns): +0.003 ms median with contact AO
    unset, +0.004 ms with the HBAO and SSR unset. Within the turns' spread.
- **`KEEP_HBAO` with contact AO** against unset, this build: -0.011 ms median (0.955 against 0.966), the same in each
  of the three runs, and -0.010 ms against 0.11.0's `KEEP_HBAO` with contact AO (its transparent part alone). The
  extra work is a branch in the cascades' scene shader; the HBAO's passes only move.
- `KEEP_CASCADES_LOOK` costs a batch the scene shader instead of the fast unlit one; not measured.

### Upgrading
- Nothing to set: a host without `KEEP_HBAO`, or with it and the HBAO's `ssao_contact` 0, draws as before. Rebuild the
  scene shaders: with 0.11.0's `production_model_rc*.frag`, `KEEP_HBAO` with contact AO would keep the ambient light
  from contact AO instead of the emission. Rust hosts with bindgen regenerate the bindings: `ssao_reserved` (two bytes)
  becomes `flags2` and a one-byte `ssao_reserved`; `..Default::default()` leaves `flags2` 0. A host that left garbage
  in `ssao_reserved[0]` now gets `BTBH_GPU_INVALID_ARGUMENT`.
- v2: nothing to change for the lamp pools: `KEEP_HBAO` with contact AO now matches the cascades off with nothing
  glowing. Give the weapon beams' and glow sources' batches `flags2 = BTBH_GPU_SCENE_BATCH_FLAGS2_KEEP_CASCADES_LOOK`,
  and keep the light overlays without it. Prewarm with the flagged batches.

### Known
- **0.11.0's two Known items about `KEEP_HBAO` are settled**: the beams and glows keep the cascades' look with
  `KEEP_CASCADES_LOOK`, and lit surfaces in a street lamp's pool match the cascades off under contact AO with the flag.
- **`KEEP_CASCADES_LOOK` brings back everything the cascades add to a flagged batch**, a glow's white-out included.
  Be The Bullet Hell v2 flags only its weapon beams' own draws: on its whole effect emitter, the flag brought back the
  white-out of its city idle effects (the signs' neon halos and the power lines' surges) at a building's foot (up to
  180 levels). (Corrected in 0.13.0: this said an additive fire flipbook.)
- **macOS (Metal) and a real Steam Deck** aren't verified.

## [0.11.0] — 2026-11-23

0.11.0: everything in it was asked for by Be The Bullet Hell v2, and all of it is opt-in. With nothing set, every frame
draws byte for byte as 0.10.0's, and every shader that 0.10.0 had and 0.11.0 doesn't change compiles to the same files.
- **RFC 0012's phase 1:** a static batch lifted by a heightfield in the vertex stage
  (`BTBHGPUSceneGeometryBatch.height_lift`), so ground pieces and their overlays follow a slope smoothly instead of
  stepping cell by cell.
- **Queued uploads:** custom-mesh updates queued into the next scene (`BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED`). This grew
  into one upload queue a window, with queued or in-place instance buffer uploads (`btbh_gpu_instance_buffer_upload_ex`
  with `BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED` or `_NO_CYCLE`) and partial mesh updates
  (`btbh_gpu_custom_mesh_update_range`), so a city or kit chunk uploads only what changed, all of it in one copy pass
  a frame.
- **RFC 0013's phase 1:** a see-through surface lit per pixel (`BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE`) with a normal and
  thickness map, the soft and near fades and fog at its own depth, and a UV rect per instance
  (`BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT`). Phase 2 (a transmittance map in sun space) follows v2's captures.
- **A light factor per instance** (`BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR`): the instance's custom x scales its
  emission, its glass's lit panes and its lamp lens's glow, on screen and in the radiance cascades' source field, for
  v2's district blackouts.
- **From v2's night perf round:** the lazy creation log (`btbh_gpu_window_lazy_creation_report`,
  `BTBH_GPU_LOG_LAZY_CREATION=1`), which names what a prewarm missed; and the upload staging budget
  (`btbh_gpu_device_set_upload_staging_budget`). The budget keeps a level's uploads from leaving SDL hundreds of
  transfer buffers to free in the first frame after the load.
- **Fixes:**
  - `KEEP_HBAO`'s transparent part applies with any ambient occlusion.
  - A dropped frame that copied queued uploads is submitted, so they land.
  - Frame telemetry no longer hands SDL a fence while its frame may still run (a hidden or minimized window's
    frames), and its finish waits for every pending frame.

**Shaders:** 76, against 0.10.0's 71.
- New: `production_model_lift.vert` and `production_model_detail_table_lift.vert` (the lift);
  `production_particle_lit.frag`, `production_particle_lit_2d_shadows.frag` and
  `production_particle_lit_unshadowed.frag` (the lit particle); and the include `production_light_factor.hlsli`.
- Changed:
  - `production_model.vert` and the four built from it (the two lift shaders among them): the UV rect's test;
  - the six `production_model*.frag`, `production_model_unlit.frag` and `production_rc_material_source.frag`: the
    light factor.
- Rebuild them all with the core.

Tested on Windows (Vulkan), on the merged `release/0.11.0` (the code at `5f40c33a`; only this CHANGELOG follows it),
from a cold build:
- `check.ps1` with the GPU smokes passes 32/32. That is 0.10.0's 26 and:
  - the height lift's native test and smoke;
  - the mesh queue smoke (73 byte-for-byte checks, each rule it checks broken once on purpose and caught);
  - the particle's native test and the lit particle smoke;
  - the lazy creation smoke.

  All 76 shaders build (SPIR-V and MSL), and the public headers compile clean under `/W4 /WX`.
- The Swift build is clean, and the full Swift suite runs 301 tests: 2 skipped, 0 failures.
- **Identity with nothing set:** the images 0.11.0's first merge wrote (`fc2784ea`, `btbh-rel-0110-outs*`; those match
  0.10.0's candidate's to the pixel) against this build's. Every image that exists there: the eight image smokes' and
  the height lift smoke's 246 PNGs, and the prewarm smoke's 32 frames. 278 images and 16,219,008 pixels a mode;
  0 differ, in each of three modes:
  - nothing set;
  - `BTBH_SMOKE_SHARED_MESHES=1`;
  - `BTBH_GPU_SCENE_RUNS=0`.
- **Each branch's new images:**
  - against the light factor branch's tip (`17d0fc35`, which holds RFC 0013's phase 1 too): all of its images,
    including its flags smoke's 79 and its lit particle smoke's 60. 359 images and 17,739,648 pixels a mode; 0 differ,
    in each of the three modes;
  - against RFC 0013's own tip: the lit particle smoke's 60 images; 0 differ;
  - the queued uploads' and the prewarm log's branches add no images, and their outputs equal the references above.
- **Shader artifacts:** every SPIR-V, MSL and reflection file equals the light factor branch's build's. The exceptions
  are three FSR 3 MSL files, which differ between any two builds of the same source. Against `fc2784ea`'s build, only
  the 13 changed shaders listed above differ, and the lit particle's three are new.
- **The merged header:**
  - the batch is 288 bytes, with `world_detail_table` at 272 and `height_lift` at 280;
  - batch bits 0–3, 5 and 6 are taken (3 is the UV rect, 5 no spot shadow, 6 the light factor), and bit 4 is free;
  - post bits 0–2 are taken;
  - the lighting struct is 3,340 bytes, with byte 3,337 free (`directional_shadow_reserved`) and
    `spot_occluder_flags` at 3,338;
  - the 33 `HAS_` macros are each defined once.
- **The lazy creation smoke:**
  - frames with the log on, and frames prewarmed under a staging budget, equal the frames with nothing set;
  - under a budget, every upload path arrives whole: 25 rounds of 64 textures, and 25 rounds of 24 instance buffers
    and 16 meshes of their own, each uploaded before anything is read back (300 rounds in a stress run);
  - frame telemetry's fences: a hidden window's frame still running when the telemetry is turned off has finished by
    the time its fence is released (the code before the fix fails this), and 296 frames left unpolled keep the newest
    256 samples.

  The mesh queue smoke also passes with an 8 MiB staging budget forced on (a scratch run).

macOS (Metal), the Vulkan validation layers and a Steam Deck aren't verified.

Be The Bullet Hell v2 tested the candidate (4dec4eea) on an RTX 3070 Ti, every number under the machine's perf lock.
It ran on its main at e397c643, on 0.10.0 with its draw-order fix.
- **Nothing set:** 0 pixels differ from 0.10.0 in its six views (day, night, rain, the Deck preset, the map edge, the
  cascades at night), checked twice.
- **The height lift** on its street-level kit, the night's street wash and its ground marks (`KEEP_NORMALS` on the
  last two):
  - The CPU path's per-cell terraces are gone, with no seams and no z-fighting.
  - GPU main pass: +0.055 ms on the Deck preset, +0.14 ms on High.
  - CPU frame: mean 2.22 → 1.78 ms, p99 4.83 → 2.44 ms. Laying and uploading its marks: 0.70 → 0.06 ms.
- **Queued uploads:**
  - The city part's p99: 0.24 → 0.03 ms. The frame's p99: 2.30 → 1.89 ms. Instances sent: 2.00M → 1.40M.
  - A blackout wave's worst frame: 1.3 ms, against single 7–53 ms stalls with plain uploads.
  - 0 pixels differ.
- **Lit smoke**, one `LIT_PARTICLE` batch with a UV rect, six full-view cards. GPU cost against its fake (whose tent
  filter takes 16 gathers):

  | Preset | Fake | Lit |
  | --- | --- | --- |
  | Deck | +0.17 ms | +0.09 ms |
  | High | +0.37 ms | +0.31 ms |

  Its look is still being tuned.
- **The light factor:**
  - At 1 it draws as unflagged.
  - Half its city dark takes 2239 draws, against 2322 with its dark batches and 2237 with no blackout. Its dark keys
    can go.
- **`KEEP_HBAO` with contact AO:** the neon's overlays now match the cascades off. The pixels that differ fell from
  19 % (up to 203 levels) to 5.6 % (up to 94).
- **The lazy creation log and the staging budget:**
  - The log named its 566 ms miss: a skinned pipeline its own prewarm left out.
  - With a 128 MiB budget, stage 1's first present went from 925–1054 ms to 1.7 ms.
  - Stage 2's start frame went from 170–179 ms to 104–108 ms, and its present from 42 ms to 3 ms.

0.10.0's Known item on v2's frames is settled:
- Its 1-level differences are the recompiled shaders: 0.10.0's core with 0.9.0's shaders matches 0.9.0.
- Its rain glint came from v2's draw order, which changed from process to process. Runs on and off match.

### Added
- **`btbh_gpu_window_heightfield_create(window, heights, width, height, report)`**: a heightfield for the lift, width x
  height samples (2..`BTBH_GPU_HEIGHTFIELD_MAX_SIZE`, 4096), sample (i, j) at the texel centre. Kept as RGBA16F, the
  height and its slope along u and v, filtered bilinearly and clamped at the edges; the heights also stay on the CPU.
  Heights are halves (within 8..16 units they step by 1/128): a height that isn't finite or lies past ±32768 is refused,
  naming the sample. Only a lift takes one: every other texture slot refuses it with `BTBH_GPU_INVALID_ARGUMENT` (a
  batch's four, a world detail's three, a table's `map_layers`, the post LUT, the canvas's texture and target, the
  render target, the capture destination), and so does `btbh_gpu_texture_update_rgba8`. `btbh_gpu_texture_destroy`
  frees it.
- **`BTBHGPUSceneHeightLift`** (40 bytes: `heightfield`, `world_to_uv[4]`, `height_scale` (0 means 1), `height_offset`,
  `flags`, `reserved`) and **`BTBHGPUSceneGeometryBatch.height_lift`**, appended at 280 (the batch is 288 bytes). After
  the instance's matrix and the wind every vertex rises by `height_scale * h + height_offset`, h read at its flat world
  xz through `world_to_uv`; its normal and tangent tilt with the slope, unless
  **`BTBH_GPU_SCENE_HEIGHT_LIFT_KEEP_NORMALS`** (overlays that keep their shading). In every pass that draws a static
  batch: opaque, transparent, unlit (the fast unlit pipeline too, under additive cascades with `KEEP_HBAO` as well),
  additive, soft particles, refraction, with or without a world-detail table. FSR 3's previous position is lifted at its own xz (a static instance on a fixed field
  moves 0); the opaque front-to-back sort lifts a lifted batch's centres from the CPU heights; the radiance cascades'
  material sources take it unlifted (they project straight down). Several batches may share a lift; a lift with
  `heightfield` NULL draws as none.
  - Refused, naming the batch (`BTBH_GPU_INVALID_ARGUMENT`): a mapping that isn't finite or has a zero scale, a scale
    or offset that isn't finite, an unknown flag, `reserved` not 0, a heightfield that isn't one or is another
    window's; with a heightfield set, a batch that is animated, a billboard, dug (`dug_by`), or that would cast a
    shadow. **A lifted batch casts no shadow in 0.11.0**: it must be transparent, or set
    `BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW` (or have its `directional_shadow_visibility` byte 0) and leave
    `spot_shadow_visible` 0. It still takes shadows. Lifted casters are RFC 0012's phase 2, if a game asks.
  - Two new shader files, after their bases in the CMake list: **`production_model_lift.vert`** and
    **`production_model_detail_table_lift.vert`** (a lift with a world-detail table), with the include
    `production_height_lift.hlsli`. The core loads them beside the host's `production_model.vert`, for lifted batches
    only; without them (or with a file of that name that doesn't read a heightfield) a lifted batch fails the present,
    naming the file. Hosts that name their shaders add them only if they lift.
  - `BTBH_GPU_SCENE_HAS_HEIGHT_LIFT`.
- **`btbh_gpu_custom_mesh_update_ex(mesh, vertices, vertex_byte_count, indices, index_count, flags, report)`** and
  **`BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED`**: 0 is the plain update (unchanged; it now forwards to `_ex`). With the flag
  the data is copied at the call into the window's staging area, the mesh's counts and bounds change at once, and the
  next `btbh_gpu_window_scene_present_instances(_with_visibility)` or `btbh_gpu_window_scene_render_to_target` of the
  window copies every queued update in its own upload (the transfer and copy pass it already makes for the instances),
  before it draws: the data shows in the next scene that draws and every one after it.
  - Rules: a later update of a mesh replaces its queued one; a plain update made after a queued one always lands after
    it (for a mesh in the shared buffers whose queued update a frame waiting for the canvas copied, the plain update
    is recorded into that frame after its draws); `btbh_gpu_custom_mesh_destroy` drops the mesh's queued update; a
    mesh in the shared buffers must fit its ranges, a mesh of its own grows at the call; a scene that fails before it
    is kept leaves the queue for the next; a closed window drops its queue.
  - At most `BTBH_GPU_CUSTOM_MESH_QUEUE_MAX_BYTES` (256 MiB) queued at a time (replaced updates count until the next
    scene); past that the call fails and queues nothing. An unknown flag fails. `BTBH_GPU_HAS_QUEUED_MESH_UPDATES`.
- **`BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE`** (11; `BTBH_GPU_SCENE_SURFACE_COUNT` becomes 12): a see-through surface lit
  per pixel, for smoke, dust and steam (RFC 0013). Drawn in the transparent pass with **`production_particle_lit.frag`**
  (its **`_2d_shadows`** or **`_unshadowed`** sibling by the frame's shadows), beside the host's fragment shader.
  - Its light, each at the scale a lit surface takes it: the sky's ambient; the sun, its shadow through four plain
    comparison taps whatever the sun's filter, and the clouds; the fill and the spot (or omni) light with their
    shadows; the street lamps and the point lights, each skipped beyond its reach; the radiance cascades' light at its
    x and z, additive or not; its emission. A light's share is the albedo times the wrap
    `saturate((n.l + w) / (1 + w))` plus, for the sun and the point lights only, a transmission
    `x * exp(-thickness * z) * 4 pi * HG(y)` (Henyey-Greenstein's phase, tinted by the albedo).
  - Its normal and thickness: `normal_texture`, linear, on the albedo's texture coordinate (rg the tilt, OpenGL +Y,
    scaled by `normal_scale`; b the thickness). Without one it is flat and 1 thick.
  - `surface_parameters0`: the soft fade (as `SOFT_PARTICLE`'s, with the scene's distance in a slot of its own), the
    near fade's start and width, the wrap. `surface_parameters1`: the transmission, its asymmetry (clamped to
    -0.99..0.99), the optical depth at thickness 1, and 0.
  - Fog at its own depth: it writes the colour that the HDR composite's fog at the depth behind it turns into the puff
    fogged at its own depth over the background fogged at its own, for every layer (exact while the fog's opacity there
    stays below 1, as Be The Bullet Hell v2's always does). The distance pass runs on frames that draw one.
  - Straight alpha (`BTBH_GPU_SCENE_BLEND_ALPHA`) only. It casts no shadow, writes no motion, and is never a source of
    the radiance cascades' light, with an emission or without.
  - Refused, naming the batch (`BTBH_GPU_INVALID_ARGUMENT`, "surface_variant LIT_PARTICLE: ..."): opaque, another blend,
    unlit, animated, dug, a world detail with a texture, a table with `map_layers`, a lift with a heightfield,
    procedural detail, `surface_parameters1[3]` not 0. A present whose shader directory lacks the file (or has one of
    that name that isn't the lit particle's) fails, naming it.
  - `BTBH_GPU_SCENE_HAS_LIT_PARTICLE`.
- **`BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT`** (batch flag bit 3): the instance's four custom floats are a rectangle of
  its textures (the texture coordinate, after `uv_scale` and `uv_offset`, times custom x and y plus z and w), so one
  batch draws every cell of an atlas, a cell per instance. Every static vertex shader takes it, so it works in every
  pass: opaque or transparent, lit, unlit (the fast unlit shader too), soft and lit particles, lifted, with a
  world-detail table, and the radiance cascades' source pass. Refused, naming the batch: animated, `DISSOLVE`, `SHATTER`
  or `GLITTER` (they read the custom floats), a world detail or table seeded by a custom float. A present with the flag
  and a SPIR-V static vertex shader that doesn't read it fails, naming the file. `BTBH_GPU_SCENE_HAS_INSTANCE_UV_RECT`.
  Batch bit 4 stays free for RFC 0013's phase 2.
- **`BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR`** (batch flag bit 6): the instance's custom x (instance float 20),
  clamped to 0..1 (a NaN is 0) and taken to the nearest 1/4096, multiplies on that instance
  - the material's emission (the emission texture times the emission colour times `emission_energy`),
  - the glass detail's share of panes lit at night (pattern 5's `detail_parameters[1]`): as it falls the lit panes go
    out one by one, each at its full light until it does,
  - the lamp lens detail's glow (pattern 6),

  in every pass: the scene shaders, the fast unlit shader and the radiance cascades' source field. Nothing else
  changes: the albedo (an unlit batch's colour, on screen and as a source), the glass's panes, tint and reflection, the
  shading, the surface variants' own glows. At 1 an instance draws byte for byte as unflagged; at 0 as v2's Dark
  batches (`emission_energy` 0, the glass's share 0, the lens's pattern 0). Skinned batches take it. It reaches the
  shaders as bit 9 (512) of the fragment block's `unlit_enabled`: no pipeline is added.
  - Refused, naming the batch (`BTBH_GPU_INVALID_ARGUMENT`, "flags INSTANCE_LIGHT_FACTOR: ..."): with
    `INSTANCE_UV_RECT`, `DISSOLVE` or `GLITTER` (they read custom x), a world detail or table seeded by custom x
    (`seed_component` 1; v2's seed in custom w is free), a lit particle (its shader doesn't take it), a refracting
    batch (it draws no material).
  - Older scene shaders ignore it: the instance draws powered. `BTBH_GPU_SCENE_HAS_INSTANCE_LIGHT_FACTOR`.
- **`btbh_gpu_instance_buffer_upload_ex(buffer, byte_offset, bytes, byte_count, flags, report)`**: 0 is
  `btbh_gpu_instance_buffer_upload` (unchanged: a submission of its own that cycles the buffer, so the rest of it is
  undefined after a partial upload; it now forwards to `_ex`).
  - **`BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED`**: the bytes are copied at the call into the window's upload queue (the
    queued mesh updates' one) and the uploaded prefix grows at once; the next scene, present or render-to-target,
    writes them in place in the transfer and copy pass it makes for its instances, before it draws. The rest of the
    buffer keeps its data. Frames submitted before that scene, and a scene waiting for the canvas, draw the old data.
  - **`BTBH_GPU_INSTANCE_BUFFER_UPLOAD_NO_CYCLE`**: submitted at once but in place, so the rest of the buffer keeps its
    data; while a scene waits for the canvas it goes into that frame after its draws instead (that frame draws the old
    data). With `QUEUED` it changes nothing.
  - Rules: uploads of one buffer land in the order they were made, queued or not: a later upload's bytes win where it
    overlaps a queued one not yet copied (several queued in one frame included), and a queued one it covers is dropped;
    a `NO_CYCLE` upload after a queued one that the waiting frame copied lands after it; a plain upload cycles as always.
    `btbh_gpu_instance_buffer_destroy` drops the buffer's queued uploads (one a waiting frame copied still runs). The
    queue's cap counts mesh updates and instance uploads together. `BTBH_GPU_HAS_QUEUED_INSTANCE_UPLOADS`.
- **`btbh_gpu_custom_mesh_update_range(mesh, first_vertex, vertices, vertex_byte_count, first_index, indices,
  index_count, flags, report)`**: writes a range of a mesh's vertices and of its indices (either may be empty) in place,
  for a mesh with buffers of its own or in the shared buffers; the rest of the mesh keeps its data. The counts don't
  change and the range must lie within them; every index must be below the vertex count. The mesh's bounds grow to
  cover the new vertices and never shrink until a whole update. `flags`: 0 (submitted at once without cycling; into the
  waiting frame after its draws while one waits) or `BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED` (copied at the call, written
  by the next scene). Where a range overlaps queued updates of the mesh not yet copied, its data wins; a whole update
  replaces the queued ranges before it. `BTBH_GPU_HAS_PARTIAL_MESH_UPDATES`.
- **The lazy creation log** (v2's night perf round, request 4): `btbh_gpu_window_set_lazy_creation_log_enabled(window,
  enabled)` and `btbh_gpu_window_lazy_creation_report(window, entries, capacity, &count)`, which copies out the oldest
  entries since the last report (the window keeps `BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY`, 128; a gap in `sequence`
  shows a drop). `BTBH_GPU_LOG_LAZY_CREATION=1` records every window and prints each entry with `SDL_Log`, one line
  starting `BTBH_GPU_LAZY` (frame, call, kind, ms, prewarm, name). `BTBHGPULazyCreationEntry` (256 bytes):
  `frame_index` (the window's frames submitted before), `sequence`, `microseconds`, `kind`, `call` (scene present,
  render to a target, canvas present), `prewarm_covers`, `name[232]`. `BTBH_GPU_HAS_LAZY_CREATION_LOG`.
  - What it records: shaders (with their file read), graphics pipelines by their key (the vertex and fragment shader
    files, each colour target's format and blending, the depth-stencil format, depth test, stencil and cull mode),
    compute pipelines, samplers, textures (size, format, use), buffers and transfer buffers made or grown, each with
    its CPU time and where in the core; and the SDL calls that take 1 ms over their usual time: the scene's and the
    canvas's command buffer and upload map, the swapchain image, the frame's submit and a render to a target's.
  - `prewarm_covers` 1: made in the steps the present shares with `btbh_gpu_window_scene_prewarm` (or its
    render-to-target form), so a prewarm with the frame's shaders, settings, batches, render size and drawable size
    makes it; after a resize, only a prewarm after it. 0: nothing makes it ahead: the buffers that grow with a frame's
    instances, bones, motions, canvas vertices and the cascades' emitters, everything the canvas makes, the slow calls.
    SDL's own lazy work (descriptor pools, uniform buffers, its deferred frees) shows only as a slow call around it.
  - Only the presenting thread is recorded; uploads made outside a present (loading) aren't.
- **`btbh_gpu_device_set_upload_staging_budget(device, bytes)`** (request 5's fix): keeps up to `bytes` of upload
  buffers for reuse. Without it (0, the default) every upload makes its own transfer buffer and releases it, and SDL
  frees them all in the next submit that presents.
  - With it, uploads take ranges of at most 16 pooled buffers (4 MiB, or a power of two that holds the upload), reused
    once the GPU has finished every upload that read them (fences, never waited for).
  - Pooled: textures (made, loaded, updated, arrays, heightfields), the shared geometry buffers (models' primitives and
    `BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS` meshes), custom meshes with buffers of their own (made, updated, updated in
    part) and instance buffer uploads (plain and `NO_CYCLE`).
  - Not pooled: an upload recorded into a frame waiting for its canvas (a `NO_CYCLE` upload or a plain mesh update
    meanwhile) still makes its own; queued uploads are copied from the scene's own transfer buffer, as without a
    budget; an upload bigger than the budget, or one made while the pool is busy, makes its own as before.
  - Lowering the budget lets idle buffers go; the device's shutdown releases the rest.
    `BTBH_GPU_HAS_UPLOAD_STAGING_BUDGET`.

### Changed
- The custom-mesh queue is the window's upload queue: an entry per range (a mesh's vertices or indices, an instance
  buffer), and ranges that overlap carry the same bytes, so the order of their copies doesn't matter. A frame that
  copied queued updates or uploads is submitted even when it is dropped (the canvas refuses its submission, or the next
  scene is presented without one), so they land; before, such a frame was cancelled and its queued mesh updates lost.
  A host that never queues drops frames as before.
- `production_model.vert` carries the lift under `#if BTBH_HEIGHT_LIFT`; without it, it and every shader built from it
  compile to 0.10.0's SPIR-V, MSL and reflection byte for byte.
- RFC 0013: `production_model.vert` and the four files built from it read the UV rect's switch (a named word,
  `instance_uv_rect`, the first of the vertex block's reserved ones, through `production_temporal.hlsli`'s new
  `BTBH_TEMPORAL_UNIFORMS_STATIC`; the skinned shaders keep their block and their SPIR-V). An unflagged batch's texture
  coordinate is bit for bit what it was. `SOFT_PARTICLE` gains its header comment. The scene's shader check reads up to
  16 files (8 before).
- Tests (RFC 0013): `btbh_gpu_particle_test` (new: the phase, the wrap, the transmission, the fog's amount and its
  make-up over random stacks, every refusal); `btbh_gpu_lit_particle_smoke` (new: the light, the shadow, the fog, the
  cascades, the fades against CPU references, the UV rect on eight paths, the refusals, prewarm, old shaders;
  `BTBH_LIT_PARTICLE_DUMP`, and `BTBH_LIT_PARTICLE_OLD_SHADER_DIR` for an older release's static vertex shaders); the
  order test's variant, bit and macros; the phase 2 shader test's three particle shaders; the flags smoke's unknown
  batch flag is now bit 4; the Swift suite's check of the vertex uniforms' end; the frame bench's `smoke-off`,
  `smoke-soft` and `smoke-lit` modes. `tools/check.ps1` and `tools/check.sh` skip the new smoke with the
  other GPU smokes.
- Swift: `GPUSceneSurfaceVariant.litParticle` (11), classified from a `lit_particle` surface shader (`u_softFade`,
  `u_nearStart`, `u_nearFade`, `u_wrap`, `u_transmission`, `u_asymmetry`, `u_opticalDepth`), as `soft_particle` is. The
  Swift layer sets no batch flags, so the UV rect has no Swift API.
- `height_lift` is part of the same-material run key (RFC 0011): a run never spans two lifts.
- Tests: `btbh_gpu_height_lift_test` (new, the C copy: halves, slopes, the bilinear read, a plane's lift and normal,
  orthogonality through the tilt, a v2-style lattice, the refusals' reasons); `btbh_gpu_height_lift_smoke` (new: lifted
  batches against meshes lifted on the CPU through every pass, the table, a lifted unlit overlay under additive cascades
  with `KEEP_HBAO`, every refusal, prewarm, old shaders);
  `btbh_gpu_mesh_queue_smoke` (new: every queue rule against meshes made with the data, in render-to-target and
  present, and `BTBH_SMOKE_BENCH=mesh-queue`; then the queued and in-place instance uploads and the partial mesh
  updates, every rule above, and `BTBH_SMOKE_BENCH=upload-queue`); the order test's layouts, run key, lifted sort key,
  and the new flags and HAS_ macros; the phase 2
  shader test's lifted shaders; the frame bench's `lift`, `lift-keep` and `lift-flat` modes. `tools/check.ps1` and
  `tools/check.sh` skip the new smokes with the other GPU smokes (`check.sh` now skips the runs and RC tops smokes
  too).
- The light factor: `production_model.frag` (and the five files built from it), `production_model_unlit.frag` and
  `production_rc_material_source.frag` read it through a new include, `production_light_factor.hlsli` (in the CMake
  list's dependencies); the last two take custom x at location 5, and the source shader's inputs get explicit
  locations. An unflagged batch's emission, panes and lens glow are bit for bit what they were: each product with the
  factor stands where the value it scales stood.
- Tests (the light factor): the flags smoke's blackout street (glass, a lamp lens, a glow, a see-through unlit card on
  the fast unlit shader, the skinned quad, glows outside the view, unlit sources) through no cascades with the sun's
  shadow and without, cascades, additive cascades with the omni shadow and the HBAO, and with `KEEP_HBAO`; each piece
  alone; the refusals (present and prewarm); prewarm. Its unknown batch flag is now bit 7, and it loads
  `skinned-quad.gltf`. The particle test's refusals; the order test's bit and macro; the frame bench's `light-off`,
  `light` and `light-mixed` modes.
- Swift: nothing. The Swift layer sets no batch flags, so the light factor has no Swift API (as the UV rect).
- **`BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO`'s transparent part applies with any ambient occlusion** (asked
  for by Be The Bullet Hell v2, which draws with contact AO): under additive cascades with the flag, transparent unlit
  batches take the fast unlit shader, as without the cascades, with `ssao_contact` 1, `ssao_enabled` 1 or no ambient
  occlusion too. In 0.10.0 that needed the HBAO (`ssao_enabled` 2, `ssao_contact` 0), so with contact AO v2's overlays
  by its neon still took the point lights (+0.94 levels on 19 % of its pixels, up to 203, round a sign-lit building's
  base). The flag's other part (the scene's ambient targets, the bounce light's albedo, the reflections'
  reflectivity) still needs the HBAO; the header's doc says which part applies where. This changes frames only where
  the flag is set under additive cascades with contact AO, the SSAO or none, wherever a point light (or the dark scene,
  or unlit 2 or 3) meets a transparent unlit batch.
  - The flags smoke: additive cascades, nothing glowing, the overlays by the neon, with no shadow and the sun's. With
    the flag, contact AO and none render the frame without the cascades (0 pixels differ) and the SSAO changes the
    overlays; without it they are brighter. The gallery's new unset `neon-contact-additive`, `neon-ssao-additive` and
    `neon-no-ao-additive` match the frames of the core before the change, to the byte.
  - Not changed: an opaque unlit surface by point lights under additive cascades with contact AO draws as the cascades
    draw it, with the flag or without (in the smoke the unlit box's own pixels: 237, up to 26 levels).
- Every SDL texture, sampler, buffer and transfer buffer the core makes goes through a wrapper (macros in
  `btbh_gpu_internal.h`, the caller's `__func__` naming where), as shaders and pipelines already did; a present, a
  render to a target and a canvas present run inside the log's scope. With the log off that is a flag test a call and
  one atomic load a creation.
- `btbh_gpu_window_scene_prewarm`'s header names the first frame's other costs: the frees after a load, and the log.
- **Frame telemetry's fences** (found with the staging pool). SDL hands a released fence to the next submission at
  once, so a fence released while its frame still runs can read signalled before that submission has run. A presented
  frame's fence is also held by its swapchain, but a hidden or minimized window's frame was held only by the
  telemetry.
  - `btbh_gpu_window_release_frame_telemetry` (the telemetry turned off, the cascades leaving `AUTO`, the window
    destroyed) now waits for a frame still running before it releases its fence.
  - A full pending list (256 frames unpolled) drops its oldest sample, its fence long signalled, and keeps the newest.
    Before, the newest was dropped and its fence released at once.
  - `btbh_gpu_window_finish_frame_telemetry` waits 32 fences at a time: asked to wait for 256 at once, SDL 3.4 on
    Vulkan (an RTX 3070 Ti, driver 621.14) returned at once with the newest frames still running.
- Tests: `btbh_gpu_lazy_creation_smoke` (new: what cold frames log and prewarmed ones don't, frames with the log and
  the budget against frames without, the canvas, a render to a target, the report's refusals and pieces; under a
  budget, textures, instance buffers and meshes of their own uploaded through the pool, with queued uploads and uploads
  into a waiting frame among them; frame telemetry's fences on a hidden window and past 256 unpolled frames);
  `btbh_gpu_stage_bench` (new, a measurement: a stage switch at v2's Deck preset, each frame's
  CPU split with the SDL calls from the log). `tools/check.ps1` and `tools/check.sh` skip the new smoke with the other
  GPU smokes.

### Measured
Windows, RTX 3070 Ti, Vulkan, without a debug device. The machine's shared perf lock was held for the runs marked
*locked*; other sessions' `v2-game` processes (one to five) ran through all of them anyway, so the CPU times are up to
twice a quiet machine's.

- **Queued custom-mesh updates** (the mesh queue smoke's bench: 200 updates of a 64-vertex mesh a frame, against the
  same frames without updates; three runs, *locked*): a plain update costs 234–271 µs at the call (v2 measured about
  170; 156–182 µs here on a quieter run) and 238–275 µs with what it adds to the present. A queued one costs
  0.43–0.51 µs at the call and 4.3–5.3 µs in all (3.7–4.6 µs of it in the present's upload, where SDL makes two copies a
  mesh); in the shared buffers 3.4–3.6 µs. About 50 times cheaper: 200 moving marks cost about 1 ms a frame instead of
  48–55 ms.
- **Queued instance buffer uploads** (the mesh queue smoke's `upload-queue` bench: 60 chunks, instance buffers of 4 to
  64 KiB, 2,037 KiB in all, each drawn by a batch and all uploaded every frame; medians of 120 frames a mode, three
  runs, *locked*, two other sessions' `v2-game` processes running): whole chunks with the plain upload cost
  84–90 µs each at the call, and the frame 12.3–13.4 ms of CPU against 0.1 ms without uploads (the canvas after them
  waits about 120 µs an upload behind the 60 submissions). Queued, the same whole chunks cost 0.7–1.0 µs each at the
  call and 3.2–3.5 µs in the present's upload: the frame 0.35–0.39 ms. A quarter of each chunk queued (507 KiB a
  frame): 0.2 µs at the call, 1.8–2.1 µs in the present, the frame 0.23–0.25 ms. A quarter with `NO_CYCLE` costs what
  the plain upload does (82–92 µs at the call, 12.3–14.1 ms a frame): the submission is the cost, not the size. The
  GPU side of the copies wasn't measured.
- **Queued custom-mesh updates after the queue became the window's** (the `mesh-queue` bench, release/0.11.0's build
  and this one alternating, two runs each, *locked*): the same within the noise, 0.27–0.28 µs at the call and
  2.35–2.48 µs (before) against 2.36–2.41 µs (after) an update in all; in the shared buffers 1.72–1.81 against
  1.73–1.74 µs.
- **A frame without lifted batches** (the frame bench's CPU mode, 2,001 batches; `c5390f0b`'s core and shaders against
  this branch's, in alternating processes): the GPU does the same work (the same shaders, byte for byte, and the same
  pixels). On the CPU the quietest runs (14 pairs, not locked) put the geometry encode at +3–4 µs and the shadow encode
  at +2 µs a frame, about 2 ns a batch (the run key's one more field, the batch's 8 more bytes). The prepare cost +7 µs
  in a first version, which looked at the lift before the pipeline slot, and +0.7 to +4 µs after the fix (*locked*, 8
  and 16 pairs). Beside other sessions' processes the pairs scatter by up to ±0.2 ms a frame (*locked* medians: +13 µs
  geometry, +26 µs shadow encode over 16 pairs), so nothing under about 0.03 ms is resolved there.
- **Lifted batches** (the frame bench's `lift`, `lift-keep` and `lift-flat` modes: the 2,001 draws, 4.4 million vertices,
  lifted by a 193 × 145 heightfield, against the same draws unlifted; the pieces cast no shadow in all three; *locked*,
  three runs, 60 paired rounds): the opaque pass +0.043 ms on the GPU (90 % interval +0.033 to +0.051; the whole frame
  +0.035), about 0.001 ms per 100,000 lifted vertices, as the RFC estimated; with `KEEP_NORMALS` +0.041 ms (the fetch
  costs, not the tilt). On the CPU a lifted batch costs 3–7 ns more geometry encode in a run and 2 ns more prepare;
  with runs off (each batch binding its heightfield) 6–16 ns more encode.
- **The first frame of a new stage** (v2's request 5, 40–88 ms outside the CPU split; the stage bench at v2's Deck
  preset: a 1280x800 window, 2,000 kit draws, a stage load of about 140 uploads with textures up to 4096^2; six stage
  switches a run, *locked*). The first frame after the load, median (range):
  - nothing set: 28.4 ms (23.8–31.9). The scene present takes 2.1, all of it in its report's split; the canvas present
    takes 26.0, of which its submit 25.3. With the whole kit in the shared buffers, as v2 makes it: 26.5 (20.5–29.1),
    submit 24.2. The frames after it: 1–6 ms.
  - Where the submit goes (SDL timed inside, in a scratch build): SDL 3.4's Vulkan backend gives every transfer buffer
    a dedicated host-visible allocation, and frees the released ones only in a submit that presents. The first one
    after the load freed 136–146 of them (215–407 MB): 18–27 ms. Its defragmentation of one allocation took
    0.25–1.4 ms (moving up to 115 MB of the old stage's neighbours on the GPU), the queue submit 0.05–0.1 ms, the
    present about 0.5 ms. Not pipelines, residency or descriptor pools: the scene present after a prewarm made nothing.
  - with a staging budget of 128 MiB: 4.1 ms (2.9–8.6), submit 2.3; the next frames 1.4 and 1.2. The load made 2–12
    buffers to free instead of about 140, and its meshes took 3.6 ms instead of 12.9.
  - the host's way without a budget, waiting for the GPU (`SDL_WaitForGPUIdle`) and presenting one canvas frame after
    the load: 2.9 ms (1.2–15.7); that extra frame takes the 20 ms instead.
  - left with a budget: in a later frame, SDL frees the old stage's emptied 64–128 MB device memory blocks
    (0.4–17 ms, one a frame) and defragments (0.25–1.4 ms); a window resized at the switch remakes its swapchain in the
    first acquire (7.7 ms).
- **The staging budget on every path** (the stage bench as above, its default kit: half the pieces in the shared
  buffers, half with buffers of their own, plus 8 instance buffers; six switches a run, *locked*, on the merged
  release). The machine ran faster than for the entry above, so compare within each entry. The first frame after the
  load:
  - nothing set: 18.6 ms (16.8–47.6, two runs), of which 15.5 ms is the submit;
  - with a budget of 128 MiB: 4.1 ms (2.7–5.7), the submit 1.6–1.9 ms. Loading the meshes takes 1.3 ms instead of 6.3,
    and the instance buffers 0.2 instead of 0.7;
  - with the budget pooling only textures and the shared buffers (the prewarm log branch's build): 8.8 ms (7.5–9.7),
    the submit 6.0–6.5 ms. The meshes with buffers of their own and the instance buffers still left about 60 transfer
    buffers to free.
- **The log off** (the frame bench's CPU mode, 2,001 batches, four alternating processes each, *locked*): the scene
  present takes 0.640 ms against the base's 0.659 (the processes' medians 0.62–0.72 and 0.61–0.72): no difference.

RFC 0013's runs, on the same machine: the frame bench's Deck preset (960 x 600 upscaled to 1280 x 800, HBAO, FXAA, the
soft sun shadow, 2,001 kit draws). Every one held the perf lock (*locked*, 06:35:51-06:37:30 on 2026-11-23); one other
session's `v2-game` process ran through it anyway.

- **Lit smoke against Be The Bullet Hell v2's smoke today** (the bench's `smoke-soft` and `smoke-lit` modes, *locked*: 170
  puffs with discs 5.8 % of the screen's height; at least one layer over 11.2 % of the screen, three over 3.4 %, six over
  1.2 %, the deepest stack 14; 3.4 lights in reach of a puff, under 16 lamps, 10 point lights and the sun's shadow; three
  runs, 40 rounds a window, the windows rotated): the transparent pass, distance pass included, costs 0.067 ms without
  puffs, 0.110 ms with v2's unlit soft particles in 10 draws and 0.112 ms with one lit particle batch. Lit against soft:
  +0.002 ms (90 % interval -0.003 to +0.005; the 10th percentiles -0.001), the whole frame +0.005 ms (-0.012 to
  +0.021): not resolved. The lit shader's light costs about what the soft particles' full scene shader does, and it
  shades only the discs (a fragment whose alpha is 0 is discarded before its light). The Deck isn't measured.
- **Off** (mode none: no lit particle, no rect; *locked*): this branch's shaders against `fc2784ea`'s under this core,
  three runs: the opaque pass -0.002 ms (-0.004 to +0.001), the whole frame 0.000 ms (-0.003 to +0.004) for 2,001 draws
  and 4.4 million vertices, so the rect's test isn't measurable. On the CPU (`fc2784ea`'s bench, core and shaders
  against this branch's, 10 alternating processes each): prepare +5 us, geometry encode -8 us, shadow encode +1 us,
  the present +4 us a frame, each inside its pairs' spread (tens of microseconds beside the other process): nothing
  resolved.

The light factor's runs, on the same machine and bench (the Deck preset, 2,001 kit draws). All *locked*
(07:18:15-07:20:02 on 2026-11-23); one other session's `v2-game` process ran through it.

- **Per flagged batch** (the bench's `light` against `light-off`: every draw glowing, every fourth glass with half its
  panes lit, all 2,001 flagged at 1 in `light`; three runs, 40 rounds a window, the windows rotated): the opaque pass
  +0.0007 ms (90 % interval -0.0013 to +0.0040), the whole frame -0.0035 ms (-0.0078 to +0.0002). Not resolved: under
  2 ns a batch. `light-mixed` (1, 0.5 and 0 by instance) -0.003 ms (-0.007 to -0.001): dark glass skips its panes'
  light. On the CPU (8 alternating processes each) prepare +0.9 us and geometry encode +0.9 us a frame for the 2,001
  flags, inside the pairs' spread.
- **Off** (mode none): this branch's shaders against `acb817e5`'s under this core, three runs: the opaque pass +0.003 ms
  (-0.001 to +0.005; the 10th percentiles +0.001, -0.004 to +0.005), the whole frame -0.001 ms (-0.003 to +0.003). On
  the CPU (`acb817e5`'s bench, core and shaders against this branch's, 8 alternating processes): prepare +0.9 us,
  shadow encode +5 us, geometry encode +2 us, the present +15 us a frame, each inside its pairs' spread (about
  +-20 us): nothing resolved.

### Upgrading
- Nothing to set: hosts that don't lift or queue draw as before. Rust hosts with bindgen regenerate the bindings for
  the bigger batch (288 bytes) and the new functions; `..Default::default()` leaves `height_lift` null.
- To lift (v2): build the two lifted vertex shaders with the others; make one heightfield a stage (its samples on the
  lattice's points, `world_to_uv` mapping them to texel centres, as the header shows); point the ground pieces' and the
  overlays' batches at a lift (the overlays at their height over the ground with `KEEP_NORMALS`), give the ground
  pieces `BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW`, and stand their instances at height 0. Keep each lift alive and unmoved
  while a present that uses it runs. Bounds used for culling must span the lift.
- To queue (v2's conformed marks): `btbh_gpu_custom_mesh_update_ex(..., BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED, ...)`.
- To upload part of a chunk (v2's city and kit chunks): `btbh_gpu_instance_buffer_upload_ex(chunk, first * 96,
  &records[first], count * 96, BTBH_GPU_INSTANCE_BUFFER_UPLOAD_QUEUED, &report)` for each changed range, every frame,
  instead of the whole chunk; a chunk that is a mesh: `btbh_gpu_custom_mesh_update_range(...,
  BTBH_GPU_CUSTOM_MESH_UPDATE_QUEUED, ...)`. Don't mix in plain (cycling) uploads of part of a buffer: they leave the
  rest undefined, as always.
- Swift: nothing changes; a `heightLift` option can follow when Be The Bullet Hell (v1) asks.
- RFC 0013: nothing to set; a host that draws no lit particle and sets no UV rect draws as before. Rebuild the five
  static vertex shaders with the others. Rust hosts with bindgen get the new variant and flag; `..Default::default()`
  leaves them off.
- To draw lit smoke (v2): build the three `production_particle_lit*.frag` files (`CMakeLists.txt`'s list); bake a
  normal and thickness atlas on the albedo's cells; make the smoke one batch of `BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE`,
  straight alpha, with `BTBH_GPU_SCENE_BATCH_INSTANCE_UV_RECT` and each puff's cell in its custom floats; keep sorting the
  puffs far to near. The five tilts, the sprite turning, the emission's sky fill and the CPU light gathering can go.
- The light factor: nothing to set; a host without the flag draws as before. Rebuild the scene shaders (with the new
  include beside them). Rust hosts with bindgen get the new constant.
- To black out a district (v2): give the light-carrying kit batches `BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR` and
  every instance's light in custom x (1 powered, 0 dark; between them for the wave and the flicker); a blackout rewrites
  that float (0.11.0's queued uploads can carry it). `KitKey::Dark` and the dark `SurfaceLook` copy can go. Keep the
  world detail's seed out of custom x (`seed_component` 2 to 4).
- `KEEP_HBAO` with contact AO (v2): it now draws the transparent pass as without the cascades. Set it with additive
  cascades if the overlays should not take the point lights there.
- Swift: nothing changes; a `heightLift` option can follow when Be The Bullet Hell (v1) asks. Neither the lazy creation
  log nor the staging budget has a Swift API.
- The lazy creation log and the staging budget are off by default: nothing changes. Rust hosts regenerate the bindings
  for the new functions and types (no struct changed).
- v2, after a stage's first frames hitch: run with `BTBH_GPU_LOG_LAZY_CREATION=1` (or turn the log on per window and
  read the report). An entry with `prewarm=1` names a batch kind or setting the prewarm missed: prewarm with it. With
  `prewarm=0`: a buffer that grew (more instances than before), the canvas's (its pipelines are made by its first
  present and the first batch with a font atlas), or a slow SDL call. A slow `SDL_SubmitGPUCommandBuffer (frame)`
  after a load is SDL freeing what the load released: call `btbh_gpu_device_set_upload_staging_budget(device,
  128 << 20)` once after making the device (128 MiB lets a 4096^2 texture's 64 MiB share the pool), and destroy the old
  stage's resources a few frames before the new stage's first frame (a loading screen's), so that SDL frees their
  memory there.

### Known
- **The lift's pipelines are made on first use** unless the prewarm sees them. Give `btbh_gpu_window_scene_prewarm` a
  lifted batch (a template with a heightfield) of each kind drawn lifted.
- **Be The Bullet Hell v2's geometry encoding grew by 0.08 ms with the lift.** A lifted batch is drawn with its own
  pipeline, and its `height_lift` is part of the run key. Batches lifted with the same lift and material therefore
  keep their runs, but lifted and unlifted batches interleaved switch pipelines. Sort the lifted batches together.
- **`KEEP_HBAO` draws every transparent unlit batch as without the cascades**, the kaiju's beam and glows included:
  they lose the cascades' point-light boost. Under contact AO, opaque lit surfaces in a street lamp's pool still differ
  from the cascades off by up to 94 levels, with the flag or without: its HBAO part, the ambient light, applies to HBAO
  only.
- **The light factor at 0 leaves a glass pane drawn in its albedo**, the wall's, so drop dark cells' panes as before.
- **Random ~40 ms submits and 5–12 ms swapchain acquires** in a run's first frames: v2 sees them on 0.10.0 too. They
  are SDL's or the driver's.
- **macOS (Metal) and a real Steam Deck** aren't verified.

## [0.10.0] — 2026-11-23

This release has three parts for Be The Bullet Hell v2:
- cheaper draws (RFC 0011's phase 1);
- radiance-cascade sources with a top (RFC 0010);
- fixes and options from its findings against 0.9.0 and its kaiju's spot shadow.

The new features are opt-in, and the cheaper draws change nothing that is drawn. Unset, every image of this core's
smokes renders byte for byte as in 0.9.0. Be The Bullet Hell v2's frames differ in a few dozen pixels (see Known).
No struct grows, and no shader file is added. Radiance-cascade and scene shaders changed, so rebuild
the shaders with the C core.

RFC 0011's phase 1, asked for by Be The Bullet Hell v2: cheaper draws. A batch that differs from the one drawn before
it only in its mesh and instance range now binds and pushes nothing new (same-material runs), the frame's lighting is
filled once a pass instead of once a batch, and a creation flag puts custom meshes in the models' shared geometry
buffers, so that neighbouring draws share their vertex and index buffers. Every game gains where its batches run by
material, without changing anything; nothing it draws changes. No struct grows.

RFC 0010, asked for by Be The Bullet Hell v2: radiance-cascade sources with a top, so that street glows stay out of
the roofs they stand next to. With `BTBHGPUSceneRadianceCascades.source_tops` set, a ray piece of the cascades that
starts on a roof higher than a source's top passes over it. A glowing batch's top comes from its geometry; an
emitter's is `position_y + top_above`. Off, nothing changes, byte for byte. Neither struct grows (a byte and a float
from reserved fields); six radiance-cascade shaders changed: rebuild the shaders with the C core.

Be The Bullet Hell v2's three findings against 0.9.0, and its kaiju's spot shadow. `KEEP_HBAO` frames now match the
frame without the cascades under point lights too: the difference v2 saw wasn't the HBAO but the transparent pass,
whose unlit batches drew with another shader under the cascades. The cascades' debug views no longer draw the
transparent pass over them. Two opt-in additions: `BTBH_GPU_SCENE_POST_SSR_FACING_HITS`, which keeps the reflections
from smearing a column of each thin thing down the wet ground under a steep camera, and the spot occluder's flags with
`BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW`, for a kaiju shadow from the spot map that takes only the sun's light.
No struct grows (the new fields take reserved bits and a reserved byte); five scene shaders changed, so rebuild the
shaders with the C core.

Tested on Windows (Vulkan), the merged branch from a cold build:
- `check.ps1` with the GPU smokes passes 26/26. All 71 shaders build, and the public headers compile clean under
  `/W4 /WX`.
- The Swift build is clean, and the full Swift suite runs 301 tests: 2 skipped, 0 failures.
- Identity against `c5390f0b` (0.9.0's candidate with RFC 0011's phase 1): builds of it and of this branch wrote every
  image of the eight image smokes. 173 distinct images, 11,409,280 pixels; 0 differ, in each of three modes:
  - nothing set;
  - `BTBH_SMOKE_SHARED_MESHES=1`;
  - `BTBH_GPU_SCENE_RUNS=0`.
- `c5390f0b` was itself 0 pixels from 0.9.0's candidate over 153 images, in the same three modes.
- The merged build draws each branch's new images byte for byte as that branch did: RFC 0010's with tops on, and the
  findings' new flags.
- `c5390f0b`'s shaders under this core draw RFC 0010's gallery byte for byte.
- The SDF terrain smoke passes against its fixture.

macOS (Metal), the Vulkan validation layers and a Steam Deck aren't verified.

Be The Bullet Hell v2 tested the candidate (a89a4494) on its 0.9.0 adoption with a test patch, two rounds under the
machine's perf lock. The only code change it needed was the emitter's `reserved`, now `top_above`.
- **Unset:** its frames come out the same in every repeat. Against 0.9.0 they differ by a few dozen pixels (see
  Known). `SHARED_BUFFERS` on its kit libraries changes 0 pixels.
- **RFC 0011's CPU geometry encoding** (median per frame):

  | View | 0.9.0 | With runs | Runs and shared library meshes |
  | --- | --- | --- | --- |
  | Map edge, Deck preset | 0.845 ms | 0.471 ms | 0.155 ms |
  | Map edge, High at 1080p | 2.179 ms | 1.207 ms | 0.267 ms |
  | City, stage 3, Deck | 0.775 ms | 0.432 ms | 0.136 ms |

  The kit's share went from 0.69 ms to 0.08 ms, before its chunks share one instance buffer.
- **RFC 0010:** one cell of shielding is enough for its streets. A red source on a roof now lights its own roof. With
  its lamps out of the field, little street glow is left to shield (see Known).
- **`KEEP_HBAO`** with HBAO matches the cascades off, 0 pixels with its neon point lights on.
- **`SSR_FACING_HITS`** in rain removes the streaks under every actor at `ssr_thickness` 0.6, cleaner than its 0.1.
  GPU time at 1440p in rain:

  | Setting | GPU time |
  | --- | --- |
  | `ssr_thickness` 0.6 | 4.65–4.66 ms |
  | 0.6 with `SSR_FACING_HITS` | 4.71–4.72 ms |
  | 0.1 | 4.69–4.70 ms |

- **The kaiju's spot shadow** (`SUN_ONLY | ORTHOGRAPHIC`, its reach 2.5 times the map's depth):
  - It is as dark at dusk as before (0.22 of the light left), but tinted by the sky instead of brown: blue over red
    3.67, against 1.86.
  - Edges are crisp, with no acne. `RECEIVES_NO_SPOT_SHADOW` wasn't needed.

### Added
- **`BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS`** and **`btbh_gpu_window_custom_mesh_create_ex`** (the plain create's
  arguments and a `flags` word; 0 is the plain create, an unknown bit is refused): the mesh's vertices and indices go
  into the window's shared geometry buffers with the loaded models' primitives, instead of two buffers of its own.
  For meshes made once and kept: v2's kit, landmark and set-piece meshes.
  - `btbh_gpu_custom_mesh_update` writes in place and must fit the mesh's ranges: at most the vertex and index counts
    it was created with (none for a mesh made without indices). A bigger update fails with
    `BTBH_GPU_INVALID_ARGUMENT` and leaves the mesh as it was. An update shows in every frame submitted after it,
    a scene already presented but not yet submitted by the canvas included (a mesh with buffers of its own keeps the
    old data for that frame).
  - `btbh_gpu_custom_mesh_destroy` leaves a hole that is never reused. A shared buffer goes when every mesh and model
    in it is destroyed, or with the window. Meshes that change size or are remade (terrain chunks, per-stage meshes)
    should keep buffers of their own.
  - `BTBH_GPU_HAS_SHARED_MESH_BUFFERS`.
- `BTBH_GPU_SCENE_RUNS=0`, a measurement tool: every batch binds and pushes its whole state again.
- **`BTBHGPUSceneRadianceCascades.source_tops`** (RFC 0010, the byte that was `reserved[0]`): 1 gives the cascades'
  sources a top.
  - A batch the cascades take light from (unlit and no `rc_receiver`, or with an emission) has, in each field texel,
    the highest world height of its glowing fragments as its top. An emitter's top is `position_y + top_above`.
  - A ray piece passes over a source whose top lies lower than the height the piece starts from (the top of the
    occluder it starts in, or 0), less a twentieth of a field texel: none of its light, no dimming. Occluders are
    as before.
  - Steep faces read the field half a texel out from their wall, so facades keep the street's glow.
  - The cascades then read the field where its texels lie: without tops they read it half a texel toward +x and +z,
    as before, which set the two directions along each axis a texel apart and made the shield depend on the way a
    street runs. So turning tops on also moves the field's light half a texel toward -x and -z.
  - Other values, and with 1 an emitter's `top_above` that isn't finite or is below 0, turn the cascades off for that
    present (`BTBH_GPU_SCENE_RC_FALLBACK_INVALID_CONFIGURATION`), as the struct's other bad values do. With older
    radiance-cascade shaders, a present or prewarm with tops on fails with `BTBH_GPU_INVALID_ARGUMENT`, naming
    `production_hrc_trace.comp`.
- **`BTBHGPUSceneRadianceEmitter.top_above`** (RFC 0010, the four bytes that were `reserved`): with `source_tops` 1,
  how far the emitter's top stands above `position_y` (finite, at least 0); a large value lights every height, as
  without tops. Not read, nor checked, with `source_tops` 0.
- `BTBH_GPU_SCENE_HAS_RC_SOURCE_TOPS`.
- **`BTBH_GPU_SCENE_POST_SSR_FACING_HITS`** (post flags bit 2): the screen-space reflections take only hits a ray can
  make. v2 found that in the rain under a steep camera every actor (the kaiju, jets, enemies) left a noisy column of
  itself smeared down the wet street below it, which `ssr_thickness` 0.1 instead of 0.6 mostly hid. The depth buffer
  holds only the surfaces in front, so a ray that passed behind or beneath a thin thing within the thickness was taken
  for a hit on its visible face.
  - A hit on a surface that faces along the ray (its normal less than 90 degrees from the ray: the top of anything
    seen from above, for a ray climbing from the street) can't be one, so the ray marches on past it. The hits left
    fade as their surface turns edge on (within about 9 degrees) and as the ray passes farther behind it (from a
    quarter of `ssr_thickness` to all of it).
  - What stands on the ground keeps its reflection, and so do walls and the faces turned to the camera: a ray
    reflected from level ground keeps the camera's heading, so it meets them from the front.
  - It works with or without the cascades and with `SSR_SURFACE_REFLECTIVITY` or without; it changes nothing without
    SSR. A new bit rather than a change to `SSR_SURFACE_REFLECTIVITY`: the artefact is the trace's, with the cascades
    too, and 0.9.0's flag keeps its look. The SSAO resolve reads it from a uniform word added at the end of the post
    uniforms (`ssr_hit_options`).
  - In the smoke's steep street (a 67-degree camera, v2's SSR settings in the rain), the ground below a slab floating
    1.6 units up reflected it over 376 pixels; with the flag 68 remain, its true mirror image. The tall box standing
    on the ground keeps all 180 of its reflection's pixels. By day on the flat street, 316 of 2,801 reflecting
    pixels change, by at most 10 levels, along silhouettes.
  - `BTBH_GPU_SCENE_HAS_SSR_FACING_HITS`; Swift: `ScreenSpaceReflectionDescriptor.facingHits` (default false).
- **`BTBHGPUSceneLighting.spot_occluder_flags`** (byte 3,338, which was `directional_shadow_reserved[1]`; an unknown
  bit fails the present), for v2's kaiju shadow: it draws only the kaiju into the 1,024 spot map, fitted along the
  sun round its body with an orthographic matrix, and darkens with `spot_occluder_shadow_strength`.
  - **`BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY`**: the occluder's darkening takes only the sun's light (the primary
    directional light), not the sun, the fill and the sky together. The spot map then acts as a sharper sun shadow of
    the kaiju, which can leave the sun's map: taking all three, the shadow came out brown at dusk. Under cascades that
    aren't additive their light (their own field, sun and sky in one) is still darkened as before.
  - **`BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC`**: the spot matrix is orthographic. The reach is then the occluder's
    distance from the map's near plane in world units along the light, read linearly from the depth, instead of a
    perspective distance from the light; the darkening still eases out from 0.4 to 1 times it, and a reach of 2.5
    times the map's depth range never eases. v2 had set the reach to 10,000 to get the same. The spot shadow's slope
    bias also takes spot_direction for the light's direction.
  - `BTBH_GPU_SCENE_HAS_SPOT_OCCLUDER_FLAGS`.
- **`BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW`** (batch flags bit 5; bits 3 and 4 are left to RFC 0013's draft):
  the batch receives no spot or omni shadow: the spot light lights it unshadowed and the occluder's darkening takes
  none of its light. v2 offered it as an alternative to the sun-only darkening; both stay, because they do different
  things. With the sun-only darkening the kaiju shades itself like a sun shadow, at the spot map's resolution and with
  its acne; this flag takes the kaiju out of its own map as a receiver (it keeps its sun-map self-shadow if it stays
  in that map). What a batch casts is still `spot_shadow_visible`'s. `BTBH_GPU_SCENE_HAS_BATCH_RECEIVES_NO_SPOT_SHADOW`.
- Tests: `btbh_gpu_scene_flags_smoke` (since 0.9.0) gains, unset, 12 gallery scenes (neon point lights at night by an
  additive overlay and a refracting box with no, normal and additive cascades; the overlay under the cascades; the
  steep street's reflections with and without them; the kaiju's spot shadow with no, normal and additive cascades),
  and, set:
  - the debug views 1, 5, 6, 7, 9 and 10 under normal and additive cascades render the same with the overlay and
    without (the frame itself differs);
  - `KEEP_HBAO` at night with two point lights of reach 2.6 and energy 2.1 in the building's corners, the overlay and
    the refracting box: as no cascades, to the byte, through no shadow and the sun's (under the omni shadow, at most 1
    pixel by 1 level); without the flag the overlay is brighter (2,710–4,222 pixels differ, up to 22 levels);
  - `SSR_FACING_HITS` with no, normal and additive cascades: the slab's column goes, the tall box's reflection stays;
    without SSR it changes nothing;
  - the spot occluder: sun-only with no darkening, or without a sun, changes nothing; in the shadow it lies between
    the frame without the sun and the one without the darkening (1,461 pixels, none outside by more than a level),
    and is brighter than the classic one; under the cascades it differs from both. `RECEIVES_NO_SPOT_SHADOW` changes
    only the box's own pixels (1,097), lighter. Orthographic: reach 80 against 10,000 and reach 5 against no
    darkening are byte-identical, reach 12 eases; unset, an orthographic matrix's reach 5 eases nothing;
  - refusals: batch bits 3 and 6, post bit 3, spot occluder bit 2.
  - `BTBH_SMOKE_BENCH=facing` times `SSR_FACING_HITS` on the steep street at 1920x1080.
  - `btbh_gpu_scene_order` checks the new bits, the lighting's size and `spot_occluder_flags`'s offset.

### Fixed
- **`BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO` frames under point lights** (v2's finding (b)). With nothing
  glowing, the flag promises the frame without the cascades, but v2's night (its neon signs' point lights, reach 2.6,
  energy 2.1, at the walls' feet) came out up to 45–50 sRGB levels brighter there (in its full 1600x900 frames, 14,387
  pixels by more than 20 levels, at most 202).
  - The cause wasn't the HBAO: the HBAO resolve darkens the same ambient target in both frames, and the point lights'
    light goes to the colour target only, in both. It was the transparent pass. Without the cascades, a transparent
    unlit batch draws with the fast unlit shader (`production_model_unlit.frag`), which adds no point light. Under the
    cascades, it drew with the cascades' scene shader (`production_model_rc*.frag`), whose unlit path brightens the
    colour by the point lights. v2's additive night overlays (the spills, pools and street wash) by its neon lights
    therefore brightened. v2's frames without the neon and the overlays matched (9 pixels by 1 level).
  - With the flag, transparent unlit batches now take the fast unlit shader under the cascades too, so the frame
    matches the one without the cascades. **This changes `KEEP_HBAO` frames** wherever a point light, the dark scene
    (`unlit_darkness`) or unlit 2 or 3 meets a transparent unlit batch.
  - Unchanged, and reported to the coordinator instead: cascades on without the flag keep the scene shader for those
    batches, as before, so their overlays still take the point lights there. Cascades off keep the fast shader, which
    ignores the point lights, the dark scene and unlit 2 and 3's sun shadow for transparent unlit batches, although
    the header says the point lights brighten unlit surfaces. Which of the two is right is a look decision; neither
    default frame changed.
  - Not changed either: under the omni shadow, a pixel of the smoke's night now and then differs by a level between
    the cascades' variant of the scene shader and the plain one, with or without point lights. This is the two
    compiled variants rounding the same light apart, and it was already so in 0.9.0.

### Changed
- **The radiance cascades' debug views draw only the cascades** (v2's finding (a)): the transparent and refracting
  batches are no longer drawn over them. v2's mean "no emitter" light in its views (27.7/19.9/2.6) was mostly its
  additive night overlays. Debug-view output changes, frames without a debug view don't (`BTBHGPUSceneRadianceCascades
  DebugView`'s doc). The views still go through the tone mapping and the grading, as before.
- Shaders: `production_model.frag`, `production_model_2d_shadows.frag`, `production_model_rc.frag`,
  `production_model_rc_2d_shadows.frag` (the spot occluder's flags in `secondary_directional_shadow_controls.z`, unused
  before, and bit 8 of the fragment `unlit_enabled`) and `production_ssao_resolve.frag` (`ssr_hit_options`, a new
  last uniform word). The other 66 shaders are byte for byte c5390f0b's SPIR-V.
- **Same-material runs** (no API). In every pass that draws batches (opaque, transparent, refraction, the shadow maps,
  the radiance cascades' sources), a batch equal to the one the pass drew before it in every field but `kind`,
  `model`, `custom_mesh`, `material_slot`, `first_instance` and `instance_count` (byte for byte, padding aside)
  binds and pushes nothing but its vertex and index buffers before it draws: no uniforms, stencil reference,
  pipeline, storage buffers or samplers. A model's second and later primitives do the same. A skinned geometry never
  starts or continues a run.
- **The frame's lighting once a pass** (no API): the frame's part of the uniform blocks (lights, lamps, point lights,
  the sky's harmonics, clouds, shadow matrices) is filled once a pass and each batch writes its own fields over it.
  Every push carries the bytes it carried before.
- The geometry passes bind a vertex buffer only when it changes.
- The header says, beside `btbh_gpu_window_scene_present_instances`, how a host gains most: within each instance
  buffer, batches grouped by static vertex shader first (those with a world-detail table together, the others
  together: each switch changes the pipeline, and SDL then writes every descriptor set again), then by material, mesh
  after mesh; coplanar overlays after what they lie on, grouped the same way; the meshes drawn so made with the flag.
- The header's comments on `BTBHGPUSceneRadianceEmitter.position_y` and `height` say what the shaders do: the direct
  light's height, and a segment's width and the direct light's reach. Swift's `RadianceEmitter.height` comment too.
- RFC 0010's tests: the native test checks the two fields' offsets, the refusals and C copies of the shaders' math;
  `btbh_gpu_rc_tops_smoke` (new) renders a street of a two-storey and a one-storey house round a lamp head and
  emitters at v2's Low and High, turned four ways (`BTBH_RC_TOPS_OLD_SHADER_DIR` adds an earlier release's shaders).
  The frame bench gains the cascades (`+rc`, `+low`, `+tops`) and `tools/frame_bench_summary.py` a `--group`.
- Tests: `btbh_gpu_scene_order_test` checks the run key byte by byte; `btbh_gpu_scene_runs_smoke` (new) draws a
  street of kit pieces through every pass with and without shared meshes and runs, and the shared meshes' rules; the
  smokes take `BTBH_SMOKE_SHARED_MESHES=1`; the frame bench gains v2's ring (`ring` modes) and a CPU mode
  (`BTBH_FRAME_BENCH_CPU=1`, summarised by `tools/frame_bench_cpu.py`). Three Swift source-text checks follow the
  moved uniform code. `tools/check.ps1` skips the new smoke with the other GPU smokes.

### Measured
Windows, RTX 3070 Ti, Vulkan, without a debug device: the frame bench's new CPU mode, a frame like v2's map edge (943
draws of one material, then v2's ring as it measured it: 257 batches over distinct meshes from 8 chunks' persistent
instance buffers, walls with the world-detail table and glass without). The marginal geometry encode
(`cpu_geometry_encode_milliseconds`) a ring batch, µs, median of six alternating pairs of processes (one to five
`v2-game` processes ran beside them; contended frames dropped):

| Ring batches | 0.9.0 | 0.10.0 |
| --- | --- | --- |
| World detail on, wall and glass interleaved, distinct meshes (v2's "as it is", 1.31 µs on its machine) | 2.19 | 2.01 |
| the same, one mesh for every batch (v2's "one shared mesh", 0.64) | 1.49 | 1.25 |
| the same, the meshes in the shared buffers | – | 1.38 |
| World detail on, each chunk's walls then its glass, distinct meshes | 1.19 | 0.52 |
| the same, in the shared buffers | – | **0.14** |
| World detail off, interleaved, distinct meshes (v2: 0.76) | 1.45 | 1.26 |
| World detail off, sorted, in the shared buffers | – | **0.11** |

- The 943 batches before the ring: 0.58 → 0.14 µs a batch (runs; 0.40 with runs off).
- Runs take the sorted, shared ring from 0.45 to 0.14 µs a batch; the shared buffers from 0.52 to 0.14 (sorted) and
  2.01 to 1.38 (interleaved). The table/non-table interleave costs 1.24 µs a batch on top (a pipeline switch, about
  0.8 µs, on a material change): sorting by vertex shader removes it.
- 0.9.0 here costs 1.5–2 times v2's figures; scaled, the sorted shared ring would be about 0.1 µs a batch on v2's
  machine, some 0.02–0.03 ms for its 257 batches against the 0.5 ms it measured.
- Prepare (0.03 µs) and shadow encode (0.01 µs) a ring batch are unchanged. The GPU's time wasn't measurable beside
  the `v2-game` processes; the GPU gets the same draws and bytes.

RFC 0010, the smoke's street (a lamp head, its top at 0.6, beside a two-storey house with its roof at 0.735; v2's Low
field, 32^2 texels of a unit, and High, 64^2 of half a unit). The share of the lamp's light kept with tops, against the
same scene with nothing shielded, the same whichever way the street runs (to 0.1 %):

| The lamp, from the roof's edge | High: band keeping half | High: roof's interior (2.5–4 units in) | Low: band | Low: interior |
| --- | --- | --- | --- | --- |
| Half a cell | 1.5 units | 16 % | 0.4 units | 0 % |
| A cell (the middle of a two-cell street) | the whole roof | 78 % | 0.5 units | 75 % |
| A cell and a half | the whole roof | 97 % | – | – |

- The one-storey roof (0.385) and the street keep it all (99.4–100 %), and so do the facades facing the lamp
  (100.0 %, the four ways, both fields).
- Emitters half a cell out, `top_above` 0: 13–16 % in the two-storey roof's interior; a fire at a one-storey roof's
  height lights it fully with `top_above` 0.6.
- So tops keep a glow off the roofs beside it, not off the roofs across the street: the cascades share their ray
  pieces between heights (RFC 0010's implementation notes). The two-band field would; v2 found it not worth twice the
  cost.

RFC 0010's cost: the frame bench's new `+rc` modes (v2 at night: additive cascades over its High field, 256^2 texels
of half a unit, or its Low field, 128^2 of a unit; 200 glowing draws and 32 emitters; 960 x 600, the Deck preset; RTX
3070 Ti, Vulkan). The cascades' passes (the cost log's `rc_src_ms + rc_field_ms + rc_screen_ms`), windows interleaved in
one process; the 10th percentile of every split frame (another process on the GPU only adds time), with a 90 %
bootstrap interval of the difference:

| | High | Low |
| --- | --- | --- |
| Tops off | 2.88 ms | 0.65 ms |
| Tops on | +0.05 ms [−0.10, +0.25] | −0.00 ms [−0.14, +0.16] |
| 0.9.0's cascade shaders under this core | −0.21 ms [−0.43, +0.15] | – |

- No difference stands out of the noise, off or on, at either tier. The trace and finish gather the tops only where a
  source is. The spread between turns is large on this machine (the passes take one or two times their best), so a
  difference under about 0.2 ms (High) or 0.15 ms (Low) can't be told; v2's own frames would.
- Memory: the tops texture, 128 KiB on High and 32 KiB on Low; 4 bytes an emitter.
- Against c5390f0b's core in a process of its own: only an unbalanced run (two windows against five) was quiet, and
  measured the cascades at 1.62 ms (High) and 0.54 ms (Low). The comparison in one process above, which carries every
  core change but the shaders', doesn't show that gap, so it is put down to the processes' different load; a balanced
  base run in a quiet spell couldn't be had while Be The Bullet Hell v2's test used the GPU.

**`SSR_FACING_HITS`'s GPU cost.**
- Setup: `BTBH_SMOKE_BENCH=facing`, the steep street at 1920x1080, reflections without the cascades with
  `SSR_SURFACE_REFLECTIVITY`. Seven series of 30–40 interleaved turns of 20 frames, under the machine's perf lock.
  Four idle `v2-game` processes were open.
- The flag cost nothing measurable. Against unset, the series' fastest turns moved by −0.26 to +0.08 ms (median
  +0.01 ms) and their medians by −0.47 to +0.04 ms. In this scene the reflections themselves cost 0.23–0.48 ms
  against none.
- Unset, the new SSAO resolve and c5390f0b's are within noise of each other: the fastest turns differ by a median
  of −0.05 ms.
- A rejected hit marches on, so a frame whose thin things cover many reflecting pixels (v2's rain, where every wet
  pixel traces) may pay a little more than this scene shows.
- The other changes add a uniform branch each, or (`KEEP_HBAO`'s transparent pass) take the cheaper fast unlit
  shader.

### Upgrading
- Nothing to set: every game gets the runs and the once-a-pass lighting, and draws as before.
- Rust hosts with bindgen regenerate the bindings for `btbh_gpu_window_custom_mesh_create_ex` and the flag; no struct
  changed.
- To gain (v2):
  - Make the kit's, the landmarks' and the set pieces' meshes with `btbh_gpu_window_custom_mesh_create_ex(...,
    BTBH_GPU_CUSTOM_MESH_SHARED_BUFFERS, ...)`; leave per-stage meshes as they are.
  - Within each chunk, submit the batches with a table first and those without after them (overlays after their
    ground), each group by material, mesh after mesh. The ring's chunks can share one instance buffer, with offsets.
- Swift: nothing changes; a `sharedBuffers:` option can follow when Be The Bullet Hell (v1) asks.
- RFC 0010 (v2): rebuild the shaders with the C core and regenerate the bindings:
  `BTBHGPUSceneRadianceEmitter.reserved` becomes `top_above` and `BTBHGPUSceneRadianceCascades.reserved` (one byte)
  `source_tops`, so `Emitter::raw`, which names `reserved: 0`, stops compiling until it names `top_above`. Then:
  - `radiance_cascades.source_tops = 1` in `Radiance::apply`; set `invalidate` for the frame it changes if the cut
    should be clean;
  - each emitter's `top_above`, as v2 answered: shots, beams, arcs, drones and XP 0 (`position_y` their own height);
    blasts about their radius; fires `position_y` the roof's top and `top_above` 0.6; roof gear 0.3 above its height;
  - the street glows that stay material sources (the kit's glow meshes, the resource buildings, roof gear, and the
    lamp heads if they stay) need nothing: their tops come from their geometry;
  - keep the occluder field as it is: 0 inside a column, the distance to the nearest inside texel outside (an exact
    signed distance that is 0 on the walls classifies the texels on them by direction).
  Zeroed structs keep `source_tops` 0 and draw as before.
- v2's findings and the kaiju shadow (rebuild all 71 shaders and regenerate the bindings: the lighting's
  `directional_shadow_reserved` shrinks to one byte, beside `spot_occluder_flags` and `spot_occluder_reserved`):
  - `KEEP_HBAO` needs nothing new. Its night frames with the neon lights now match the cascades off.
  - Rain with `SSR_SURFACE_REFLECTIVITY`: `post.flags |= BTBH_GPU_SCENE_POST_SSR_FACING_HITS as u8`, and `ssr_thickness`
    can go back toward 0.6.
  - The kaiju shadow: `lighting.spot_occluder_flags = (BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY |
    BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC) as u8`, a reach in world units from the map's near plane (or 2.5
    times its depth range for none), and the kaiju out of the sun's map if wanted. If its body shows the spot map's
    acne, `flags |= BTBH_GPU_SCENE_BATCH_RECEIVES_NO_SPOT_SHADOW as u8` on its batches.
  - Don't set the new bits with 0.9.0's shaders: nothing detects them, and they do nothing there.

### Known
- **Be The Bullet Hell v2's frames aren't byte-identical to 0.9.0's with nothing new set**, though every repeat of
  one build matches.
  - Most scenes differ by 11–27 pixels, by 1 level (4 at most): by day, at night, at the map edge, and at dusk on the
    Deck preset.
  - Rain differs by 92 pixels, and the night with its cascades on by 71. Of those, 5–6 pixels in one water glint
    differ by 57–61 levels.
  - This core's smokes show 0 pixels changed (above).
  - The cause isn't established. Five scene fragment shaders were recompiled for the findings (`KEEP_HBAO`'s routing,
    the spot occluder's flags), and a glint is very sensitive to rounding. A comparison of v2's frames with runs off,
    and with 0.9.0's shaders under this core, will tell.
- **With `source_tops`, rays that pass over a source take none of its light and aren't dimmed by it**, as designed.
  Where little street glow is left to shield, the indirect light gets brighter rather than darker. That is v2's night
  with its lamps out of the field: the indirect mean went from 1.36/0.73/0.24 to 1.54/0.90/0.23.
- **`KEEP_HBAO` is ignored with contact AO (`ssao_contact` 1)**, so the fix for transparent unlit batches doesn't
  apply there. Under additive cascades they still take the point lights: in v2's night with its neon, +0.94 L over 19 %
  of the pixels, up to 203 levels. Planned for 0.11.0.

## [0.9.0] — 2026-11-23

Four opt-in additions requested by Be The Bullet Hell v2: a batch that is no source of the radiance cascades' light
(`BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE`); two post flags (`BTBHGPUScenePost.flags`), one that keeps the horizon-based
ambient occlusion of no cascades under additive ones and one that gives the screen-space reflections each surface's
own reflectivity without the cascades; and `btbh_gpu_window_scene_prewarm_render_to_target`. Nothing changes until a
game sets them: unset, every frame renders byte for byte as in 0.8.0. No struct grows (the post's flags take its
last reserved byte), no shader file is added, and eight scene shaders changed: rebuild the shaders with the C core.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes (24/24, 71 shaders), the Swift build and the full Swift
suite (301 tests, 2 skipped, 0 failures). Unset, 0 pixels differ from 0.8.0's core and shaders (0dff164d): the new
flags smoke's gallery of 13 scenes (the HBAO without the cascades, with them and with additive ones through the sun's,
the omni and no shadow, its contact mode, the SSAO under additive cascades, the reflections without the cascades, with
them and with additive ones, the cascades' material sources; 332,800 pixels), the world detail smoke's gallery of 24
scenes through every scene shader variant and its other images (56 images, 1,245,184 pixels),
`btbh_gpu_scene_target_smoke`'s nine images (90,368 pixels), `btbh_gpu_font_smoke`'s 25 (6,549,120 pixels) and
`btbh_gpu_scene_prewarm_smoke`'s 16 frames and 16 renders into a target (1,843,200 pixels), each written by a build of
0.8.0 and by this one; and the world detail gallery and `btbh_gpu_sdf_terrain_smoke` with 0.8.0's shaders under this
core. macOS (Metal), the Vulkan validation layers and a Steam Deck aren't verified.

Be The Bullet Hell v2 tested it: its main at 728e3cf0 on 0.8.0 plus a test patch, 756 tests, and its text check and
44-screen UI tour clean.
- Unset, frames match 0.8.0's within its run-to-run noise. It saw 1-level differences once: 123 pixels with the
  cascades at night and 1 in rain. Two runs of 0.8.0 differ as much (122 and 30 pixels).
- The prewarm into a target takes the first present of its V1 cards' first offer from 12–14 ms to 1.1–1.2 ms, and that
  frame from 32.5/31.8 ms to 19.5/19.8 ms. With its lane scenes also made at load, the frame is 4.3/2.9 ms. Steady
  lanes cost 0.3–0.4 ms a present.
- `NO_RC_SOURCE` on its city glows (night, stage 3) takes the cascades' light from 3.57/2.24/1.35 to 1.88/1.54/1.30.
  The warm wash over roofs and streets goes, and the final frame's luma drops by 0.55.
- `KEEP_HBAO` with nothing feeding the cascades equals the frame without them within 9–13 pixels by 1 level, by day
  and at night, with its neon point lights off (see Known).
- `SSR_SURFACE_REFLECTIVITY` costs GPU time where the wet streets trace (preset High, GPU-bound, medians of three):
  - 1440p: +0.17 ms by day, +0.31 ms in rain;
  - 4K in rain: +0.81 ms, because every wet street pixel now traces.

  By day, glass facades reflect correctly.

### Added
- **`BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE`** (bit 2 of `BTBHGPUSceneGeometryBatch.flags`, beside `NO_SUN_SHADOW` and
  `KEEP_ORDER`): with the radiance cascades on, the batch isn't drawn into their source field, so its emission (and,
  unlit, its colour) lights nothing round it through them. v2 asked for it because hundreds of small city glows
  added up to an even warm wash over every street at night (its stage 3: a final-indirect mean of 27.7/19.9/2.6 of
  255 with no gameplay emitter at all).
  - Everything else stays: the batch is drawn, glows on screen with its own emission, is lit, takes the cascades'
    bounce light (lit, or unlit with `rc_receiver`) and casts its shadows as before.
  - The occlusion is unchanged: the cascades' occlusion is the host's (`occlusion_cascades`), which no batch draws
    into, so a batch blocks their light where that says so, with or without the flag.
  - An unlit batch with it is no source either (`rc_receiver` also makes it take the bounce light). Without the
    cascades, or on a batch that doesn't glow, it changes nothing.
  - With cascades that aren't additive, a flagged glow's emission on screen still reaches a few pixels round it
    (up to 6 measured) through the cascades' screen pass, which adds a surface's emission at its own resolution,
    as before. With additive ones its pixels are exactly the box's.
- **`BTBHGPUScenePost.flags`** (byte 427, the old `ssao_reserved[0]`: the struct keeps its 432 bytes). An unknown
  bit fails the present (and the prewarms) with `BTBH_GPU_INVALID_ARGUMENT`.
  - **`BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO`**: the horizon-based ambient occlusion (`ssao_enabled` 2,
    `ssao_contact` 0) under additive cascades darkens the ambient light of lit surfaces, as without the cascades,
    instead of three quarters of all their light but the emission. Without it, enabling the cascades with nothing
    glowing darkened v2's tuned night (stage 3: -1.4 sRGB levels on average, OKLab dL -0.56, 11.8 % of the pixels
    darker by more than 4 levels).
    - With nothing glowing, a frame is then the frame without the cascades, to the byte (reflections off).
    - Flipping the resolve's mode wasn't enough: under the cascades the opaque pass writes the materials (albedo,
      F0) where the HBAO's mode 1 reads the ambient light. With the flag, the cascades' scene shaders write the
      scene's own ambient targets (as without the cascades) and the albedo the bounce light lands on, times 1 -
      metalness, to the emission target, which the additive resolve reads it from instead
      (`production_hrc_resolve.comp`).
    - The bounce light is the same, but at the edges of metal surfaces (up to 2 levels within 2 pixels measured:
      the resolve samples at its own resolution and blended the albedo and the metalness apart). The bounce light
      isn't darkened by the occlusion (it isn't ambient light).
    - The reflections under it weigh each surface by its reflectivity's luminance, as with
      `SSR_SURFACE_REFLECTIVITY` (the cascades' targets kept its colour).
    - Ignored, rendering as without it: no cascades, cascades that aren't additive, `ssao_contact` 1 (the same with
      the cascades or without), `ssao_enabled` 0 or 1, and the cascades' debug views.
  - **`BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY`**: the screen-space reflections without the cascades weigh each
    surface by its own reflectivity, as they do with the cascades: its F0 (0.04 for a dielectric, 0.12 for glass, a
    metal's albedo). The opaque pass then writes the F0's luminance to the ambient target's alpha (a constant 1
    before, which nothing read) and marks unlit surfaces in the emission target's alpha.
    - A dielectric, glass and a grey metal reflect byte for byte as under additive cascades with nothing glowing
      (which read the F0 from their targets); a coloured metal reflects as bright, untinted (one channel).
    - Unset, the reflections without the cascades reflect nothing, as before (see Known); v2 read that as glass and
      metal reflecting too weakly. With the cascades on, or without the reflections, the flag changes nothing.
- **`btbh_gpu_window_scene_prewarm_render_to_target`**: `btbh_gpu_window_scene_prewarm` for
  `btbh_gpu_window_scene_render_to_target` into a target. v2's live weapon previews ("V1 cards") hitched 54–56 ms on
  the first render of a session while that call's own scene runtime started.
  - It makes what those renders would make the first time: their runtime, each batch's model pipelines for the
    settings, their shadow maps, the cascades' and SMAA's or FXAA's resources, their scene targets at the render
    size and their post chain at the target's size. The renders then make no shader, pipeline or target.
  - It runs the window prewarm's steps with what `render_to_target` does to the settings first (FSR 3 runs as FSR
    1; a render at the target's size or bigger is scaled bilinearly), in that call's runtime, swapped in as
    `render_to_target` swaps it: the three share those steps and can't drift apart. It draws nothing; the window's
    frames and their runtime are left alone; a render is the same to the byte with or without it.
  - The renders into every target of a window share one runtime: prewarm with the render size and target size they
    will use. A second call makes nothing.
  - Refusals: the window prewarm's, and a target `render_to_target` refuses (NULL, another window's, not a render
    target, an array), with `BTBH_GPU_INVALID_ARGUMENT`. The report gives the target's size and the upscaling the
    renders will run.
- `BTBH_GPU_SCENE_HAS_BATCH_NO_RC_SOURCE`, `BTBH_GPU_SCENE_HAS_ADDITIVE_CASCADES_KEEP_HBAO`,
  `BTBH_GPU_SCENE_HAS_SSR_SURFACE_REFLECTIVITY` and `BTBH_GPU_HAS_SCENE_RENDER_TO_TARGET_PREWARM`, defined with them.
- Swift: `ScreenSpaceReflectionDescriptor.surfaceReflectivity` (default false), which sets
  `SSR_SURFACE_REFLECTIVITY`. The batch flag, the HBAO flag and the prewarm have no Swift API (the Swift layer
  exposes neither batch flags, the HBAO nor additive cascades).
- Tests:
  - `btbh_gpu_scene_order` (no GPU): the flags' bits and the post's layout.
  - `btbh_gpu_scene_flags_smoke` (new; hidden windows, a debug device): the unset gallery above
    (`BTBH_SCENE_FLAGS_DUMP` and `_REFERENCE` compare two builds; it builds against 0.8.0's header). Set:
    - `NO_RC_SOURCE`, on and additive: a glow and an unlit source outside the view light the ground in view
      (15,000 pixels differ); flagged, they render byte for byte as the scene with the glow's emission at 0 and the
      source a receiver, and so does the scene with every batch flagged. In view, a flagged glow differs from no
      emission on its own pixels only, and from the unflagged one. Without the cascades it changes nothing.
    - `KEEP_HBAO`: with nothing glowing, additive cascades and the HBAO render byte for byte as no cascades through
      the sun's, the omni and no shadow (without it 3,571–4,115 pixels differ). With glowing boxes and an HBAO that
      darkens nothing, the bounce light is the same to the byte without metal, and within 2 levels and 2 pixels of
      the metal boxes. With the reflections it renders as no cascades with `SSR_SURFACE_REFLECTIVITY`. Ignored where
      it doesn't apply (4 cases).
    - `SSR_SURFACE_REFLECTIVITY`: unset reflections without the cascades render as none; set, they appear and match
      additive cascades with nothing glowing to the byte through the three shadow variants; a gold metal differs.
      With the cascades on, or without the reflections, it changes nothing.
    - Refusals: an unknown batch flag, unknown post flags (present and prewarm).
    - `BTBH_SMOKE_BENCH=1` (or `=ssr`, `=hbao`) times them (`BTBH_SMOKE_BENCH_ROUNDS`, and
      `BTBH_SCENE_FLAGS_BASELINE_SHADER_DIR` for 0.8.0's shaders in a second window).
  - `btbh_gpu_scene_prewarm_smoke`: the prewarm's sequence rendered into a target (FSR 1 into twice the render
    size). Cold, the first render makes 35 shaders and 30 pipelines and the effects' first 22 and 11; prewarmed for
    the target, the call makes exactly those, a second call nothing, no render anything, and every render matches
    the cold window's to the byte; the window's own first frame still makes its pipelines. The same with the
    cascades and an omni spot shadow (69 shaders, 55 pipelines). Its refusals. `BTBH_SMOKE_BENCH=target-cold` or
    `=target-prewarm` times it after four frames of the window; `BTBH_PREWARM_SMOKE_DUMP` and `_REFERENCE` cover
    the renders too.

### Changed
- Shaders: `production_model.frag` and its five variants write their outputs through two new bits of the fragment
  `unlit_enabled` (64: the reflectivity without the cascades; 128: the scene's own targets under additive cascades),
  `production_ssao_resolve.frag` reads the reflectivity from the ambient target's alpha when told to
  (`ssr_options.y`, reserved before), and `production_hrc_resolve.comp` the albedo from the emission target (a
  padding word renamed). No binding, uniform layout or file changed; the other 63 shaders are 0.8.0's SPIR-V.
- `btbh_gpu_window_scene_render_to_target` takes its settings, target check and runtime swap from the steps it now
  shares with its prewarm (no pixel changes).
- `tools/check.ps1` and `tools/check.sh` skip the new smoke with the other GPU smokes.

### Measured
Windows, RTX 3070 Ti (driver 621.14), Vulkan, without a debug device. Another session ran Be The Bullet Hell v2 on
the same GPU throughout (up to 100 % load): medians ran up to several times the fastest turns, and only the quietest
series is quoted for the flags' GPU cost.

**The render-to-target prewarm.** `BTBH_SMOKE_BENCH=target-cold` and `=target-prewarm`, seven runs of each,
alternating, in separate processes: the window presents four 1920x1080 frames first (its own runtime warm, as a
game's), then renders the sequence into a 960x540 target rendered at 480x270. CPU milliseconds of the call, median
(range):

| | Without the prewarm | With it |
| --- | --- | --- |
| The target prewarm call | – | 38.9 (27.3–51.8) |
| First render | 26.2 (21.9–47.2) | 2.0 (1.3–2.7) |
| Second render | 0.31 (0.23–0.37) | 0.27 (0.20–0.30) |
| First render with the effects (frame 6) | 18.1 (12.8–32.2) | 0.40 (0.37–0.55) |

- Cold, the first render makes 35 shaders and 30 pipelines (4.6–7.1 ms in the creation calls) and the effects' 22
  and 11 (6.2–10.0 ms); the prewarm makes the 57 and 41 together. The smoke's own sequence (a debug device, 160x90
  into 320x180) measured 51.7 against 2.3 ms for the first render.
- A first prewarmed render still costs 1–2 ms more than later ones, as the window prewarm's first frame does.

**The flags.** `BTBH_SMOKE_BENCH=1`, 1920x1080, 30 interleaved turns of 20 renders, fastest turn (median), ms a
frame, the quietest of seven series:

| | Unset | Flag set | 0.8.0's shaders, unset |
| --- | --- | --- | --- |
| Reflections without the cascades (`SSR_SURFACE_REFLECTIVITY`) | 0.441 (0.553) | 0.615 (0.747) | 0.448 (0.490) |
| Additive cascades, HBAO and reflections (`KEEP_HBAO`) | 1.163 (1.431) | 1.160 (1.446) | 1.134 (1.375) |

- `SSR_SURFACE_REFLECTIVITY` costs what the reflections cost once they run: +0.17 ms here (+0.17 to +0.57 ms in the
  other series). Unset they return before marching (their pass costs +0.07 ms against no reflections).
- `KEEP_HBAO` costs nothing measurable (-0.003 ms here, -0.50 to +0.17 in the contended series).
- Unset against 0.8.0's shaders: within the noise (-0.007 and +0.029 ms here, both signs in the other series).

**The HBAO under additive cascades**, in the smoke's street with nothing glowing (160x160): without the flag
-0.23 to -0.38 sRGB levels on average and 1.6–2.8 % of the pixels darker by more than 4 levels against no
cascades; with it, 0 pixels differ.

### Upgrading
- Nothing to set: a zeroed batch and post (`= {0}`, `..Default::default()`) render as in 0.8.0.
- Rebuild the shaders with the C core. 0.8.0's shaders under this core render unset frames byte for byte as these.
  With them, `SSR_SURFACE_REFLECTIVITY` changes nothing (the reflections still see every surface as unlit), but
  **don't set `KEEP_HBAO` with older shaders**: their cascades' variants write the materials where the occlusion
  then reads the ambient light, and it darkens by the albedo. Neither flag is detected (they add no named resource
  for the stale-shader check to find).
- Rust hosts with bindgen regenerate the bindings: `BTBHGPUScenePost.ssao_reserved` (one byte) becomes `flags`. A
  host that names every field sees it go; `..Default::default()` doesn't. A build script can gate on the four
  `HAS_` macros.
- To adopt them (v2):
  - `flags |= BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE` on the city's small glows (lit windows, signs, street lamps'
    lenses), leaving the gameplay emitters' and effects' batches as they are.
  - `post.flags |= BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO` with `radiance_cascades.additive` 1 and the
    HBAO, where the cascades should leave the tuned look alone.
  - `post.flags |= BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY` to A/B the reflections without the cascades.
  - `btbh_gpu_window_scene_prewarm_render_to_target` at load with a card's target, its render size and settings, and
    the batches the previews draw.
- Swift: `ScreenSpaceReflectionDescriptor(..., surfaceReflectivity: true)`; existing calls compile unchanged.

### Known
- **The reflections without the cascades have reflected nothing since they came** (e7def301): every lit surface
  writes 1 to the emission target's alpha, which the reflections take for unlit and skip. Kept unset, so frames
  stay as they were (Be The Bullet Hell v1 runs them so); `SSR_SURFACE_REFLECTIVITY` makes them reflect.
- `KEEP_HBAO`'s bounce light differs by up to 2 levels at the edges of metal surfaces (above).
- The SSAO (`ssao_enabled` 1) under additive cascades keeps the cascades' mode: `KEEP_HBAO` covers the HBAO only.
- **`KEEP_HBAO` doesn't match the frame without the cascades under strong point lights in occluded corners.**
  - Case: Be The Bullet Hell v2's sign lights at a wall's foot (reach 2.6, energy 2.1).
  - With the flag, those corners are up to 45–50 levels brighter than without the cascades: +0.8 luma over its night
    frame, +0.3 at dusk on the Deck preset.
  - It isn't established which of the two darkens the point lights' share. Under investigation for 0.10.0.
- **The radiance cascades' debug views draw the transparent pass over them**, so additive effects such as street
  washes and lamp pools read as cascade light there.
- **`SSR_SURFACE_REFLECTIVITY` in rain under a steep camera:** each actor leaves a noisy vertical streak of itself
  down the wet street below it. An `ssr_thickness` of about 0.1, down from 0.6, removes most of it.

## [0.8.0] — 2026-11-22

One opt-in addition requested by Be The Bullet Hell v2: the world-detail table chosen per vertex (phase 2 of
[RFC 0009](docs/rfc/0009-world-detail-table.md)), with the 2D array textures RFC 0001 drafted. Nothing changes until a
game sets it: a batch without a table, and every existing feature, renders byte for byte as in 0.7.0, and costs what
it cost there (Be The Bullet Hell v2 found the candidate's static draws dearer; see Measured). The batch grows from
272 to 280 bytes, the scene fragment shaders take one more sampler and uniform buffer, and a static batch with a
table draws with a new vertex shader, `production_model_detail_table.vert`: rebuild the shaders and regenerate the
bindings together with the C core.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes (23/23, 71 shaders), the Swift build and the full Swift
suite (301 tests, 2 skipped, 0 failures). `production_model.vert` and `production_animated_model.vert` compile to
0.7.0's SPIR-V. With no table, 0 pixels differ from 0.7.0's core and shaders (a40d908a): the
world detail smoke's gallery of 24 scenes through every scene shader variant (393,216 pixels; world details, values
in the joint slots and a skinned model among them), `btbh_gpu_scene_target_smoke`'s nine images (90,368 pixels),
`btbh_gpu_font_smoke`'s 25 (6,549,120 pixels) and `btbh_gpu_scene_prewarm_smoke`'s 16 frames (921,600 pixels), each
written by a build of 0.7.0 and by this one; and the gallery and `btbh_gpu_sdf_terrain_smoke` with 0.7.0's shaders
under this core. A table draws byte for byte as the same faces split into one draw per class with single packed
details, through the six scene shaders, and as the candidate (f96cd45d) drew it. macOS (Metal), the Vulkan
validation layers and a Steam Deck aren't verified.

Be The Bullet Hell v2 tested it (its main at dec1a3b7, 71 shaders built from this list, 751 tests, its UI tour of 43
screens clean), with the table on its merged distance models, its full per-class models (a constant index per mesh)
and its outskirts ring. Deck preset at 1280x800 on a desktop RTX, two interleaved passes:
- Frames at frame 900 against 0.7.0 are byte-identical without a table (Deck by day, High in the storm), with the
  full models on the table, with its resource marks and night pane tints, over its outskirts ring and in its
  render-to-target card previews. They differ only on the merged distance models, where the detail lands.
- GPU: the table costs what 0.7.0's split per-class draws cost by day (1.182–1.185 ms against 1.184–1.199 ms), and
  0.02 ms more in the storm's main pass; against merged models without distance detail, 0.05–0.07 ms more.
- CPU (a CPU-bound frame by day): 1,296 draws and 0.87–0.89 ms of geometry encoding against 1,739 and 1.38–1.40 ms
  split, so the frame is 0.14–0.24 ms shorter than split.
- Without a table, the total GPU time is within noise of 0.7.0's. The main pass alone measured about 0.02 ms more
  in all four of its pairs (see Known).

### Added
- **`BTBHGPUSceneGeometryBatch.world_detail_table`** (appended at byte 272): up to eight world details in one batch,
  chosen per vertex (`BTBHGPUSceneWorldDetailTable`, `BTBHGPUSceneWorldDetailTableEntry`, 24 and 36 bytes).
  - The table holds one 2D array texture (`map_layers`), the entries and their count (1..8), and one seed component
    for all of them. Each entry is `BTBHGPUSceneWorldDetail`'s eight floats (its bytes 24..55, so a host can copy
    them across) and the array layers of its normal and its packed ORM (the grey albedo in blue). 255
    (`BTBH_GPU_SCENE_WORLD_DETAIL_NO_LAYER`) leaves that map out.
  - Each vertex's index is the first float of its joint slot (`BTBH_GPU_CUSTOM_MESH_DETAIL_INDEX_FLOAT`, byte 64),
    rounded and clamped to 0..255 (NaN is 255). A triangle takes `entries[index]`, projected and blended as a
    packed world detail. At or past the count (255 by convention), it has no detail. All three vertices of a
    triangle must carry the same index.
  - A skinned batch takes entry 0 everywhere (its joints are bones), and so does a model loaded without joints.
  - One draw per merged distance model instead of one per class: v2 measured +0.6–0.85 ms a frame on its Deck preset
    for the split. Its full models can use the same table with a constant index, so the macro maps load once.
  - The present refuses, with `BTBH_GPU_INVALID_ARGUMENT` naming the batch (and the entry): an entry count of 0 or
    above 8, NULL entries, a tile not finite and above 0, a scale not finite, an angle outside [0, 90), a layer
    neither 255 nor below the array's count, a seed component above 4, flags or reserved bytes set, `map_layers`
    that is 2D, of another window or destroyed, and a batch with both a table with `map_layers` and a
    `world_detail` with a texture (refused, not one winning; a `world_detail` without textures may stay).
  - A table without `map_layers`, or on a refracting batch, draws as none.
- **2D array textures** (RFC 0001's functions, unchanged): `btbh_gpu_window_texture_array_create_rgba8_ex` and
  `btbh_gpu_window_texture_array_load_ex`. 1..256 layers (`BTBH_GPU_TEXTURE_ARRAY_MAX_LAYERS`) of one size and
  colour space, each with its own mips. The report gives one layer's size and mips.
  - Refused, with the reason: 0 or more than 256 layers, NULL layers, a zero size, an unknown filter, wrap or
    colour space, more than 4 GiB, and (loading) a layer of another size than the first, naming its path. A device
    that can't sample a 2D array of the format: `BTBH_GPU_MISSING_CAPABILITY`.
  - Every 2D slot refuses an array: a batch's four textures and a world detail's three (naming the batch), the
    canvas's texture and target, the post LUT, the render-to-target target, the capture destination and
    `btbh_gpu_texture_update_rgba8`.
- The custom-mesh vertex is documented: `BTBH_GPU_CUSTOM_MESH_VERTEX_FLOATS` (24) and
  `BTBH_GPU_CUSTOM_MESH_DETAIL_INDEX_FLOAT` (16).
- `BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE` and `BTBH_GPU_HAS_TEXTURE_ARRAYS`, defined with them.
- Tests:
  - `btbh_gpu_scene_order` (no GPU): the batch's, the table's and the entry's layouts, the entry's floats at the
    detail's offsets minus 24.
  - `btbh_gpu_world_detail` (no GPU): the C copy of the vertex index, the entry choice and the 400-byte block, and
    every refusal of a table and an entry.
  - `btbh_gpu_world_detail_smoke`: merged against split, constant-index full models against single details, none
    and past the count against no detail, a skinned and a still model, through the six scene shaders (0 pixels
    differ); a merged mesh read back pixel by pixel against the C copy (the entry each pixel took, and the texel);
    arrays and their refusals; 21 refusals through the present; stale shaders. The unset gallery grows from 15 to
    24 scenes. The bench: `BTBH_SMOKE_BENCH=1`, or `=table` for this one only (`=vertices` for the unset vertex
    bench alone; `BTBH_SMOKE_BENCH_ROUNDS` up to 40 turns). The old-shader check adds a shader directory without
    `production_model_detail_table.vert`.
  - `btbh_gpu_frame_bench` (built, not run by ctest) with `tools/frame_bench_summary.py`: a frame like v2's city at
    its Deck preset (about 2,000 instanced draws of small kit pieces, 2.2 million triangles), one hidden window per
    shader directory and mode (no table, or a table with 85 %, none or all of the triangles on an entry), timed
    with the cost log's split frames. It builds against 0.7.0's header and library too.

### Changed
- Shaders: a static batch with a table draws with a new vertex shader, `production_model_detail_table.vert` (the
  source of `production_model.vert` with `BTBH_WORLD_DETAIL_TABLE`), which reads the joint slot's first float
  (location 5, after the tangent, so 0..4 stay) and passes the index in the flat `animated_model` value, as
  −1 − index. `production_model.vert`, which every other static batch draws with, and
  `production_animated_model.vert` are 0.7.0's (the same SPIR-V). `production_model.frag` and its five variants take
  the table's array after the world detail's three (15, 14 and 10 samplers) and its entries in a third uniform
  buffer; a batch without a table binds a 1x1 array. The single detail's code is unchanged. The unlit,
  radiance-cascade source and shadow shaders don't change.
- The static model pipelines describe six vertex attributes (five before); only the table's vertex shader reads the
  sixth. A static batch with a table has pipelines of its own, made with the new file from the directory of the
  host's static vertex shader; without that file such a present fails, naming it.
- A pass pushes a table's 400-byte block once for a run of batches that share it (SDL keeps it for the later draws),
  not once a batch.
- The stale-shader check: a table batch needs `world_detail_maps` in the scene fragment shader. And it now reads
  the variant the present draws with (`production_model_2d_shadows`, the unshadowed one, `production_model_rc*`)
  as well as the host's `production_model.frag`, each path once. 0.6.0 and 0.7.0 read only the latter, so a stale
  variant beside a current fragment shader went unnoticed for a dug or detailed batch.

### Measured
Windows, RTX 3070 Ti (driver 621.14), Vulkan. `BTBH_SMOKE_BENCH=table` with 0.7.0's shaders as the baseline: eight
coplanar screen-filling walls drawn with `LESS_EQUAL`, the heavy pixel (soft sun shadow, 40 lamps, 32 point lights)
and a light one; five runs of 10 or 30 interleaved turns of 20 frames, the fastest turn of each configuration.
Another session benchmarked Be The Bullet Hell v2 on the same GPU throughout (up to 99 % load, 88 °C): medians ran up
to three times the fastest turns, and the heavy pass at 1920x1080 is lost in that noise (−0.14 to +0.20 ms either
way). Per screen of detailed surface:

| | Light, 1920x1080 | Light, 960x600 | Heavy, 960x600 |
| --- | --- | --- | --- |
| Single packed detail (0.6.0's) | +0.053 to +0.056 ms | +0.015 ms | −0.004 to +0.014 ms |
| Table, one entry | +0.053 to +0.060 ms | +0.014 to +0.015 ms | +0.005 to +0.014 ms |
| Table, two entries in alternate 17-pixel strips | +0.054 to +0.063 ms | +0.015 ms | +0.006 to +0.014 ms |
| Table against the single detail | −0.001 to +0.007 ms | −0.001 to 0.000 ms | 0.000 to +0.010 ms |
| No table, against 0.7.0's shaders | −0.008 to −0.001 ms | 0.000 ms | +0.003 to +0.008 ms |

- A table costs what the single packed detail costs, within the bench's noise; two entries in one wave cost the
  same. RFC 0009 estimated 0.04–0.05 ms a 1080p screen and the packed detail plus a few percent.
- **CPU:** 200 merged batches with one table take 0.08–0.11 ms to prepare and encode; 1,000 split ones with single
  details 0.48–0.66 ms (the present call: 0.13–0.18 against 0.53–0.73 ms). The split's 800 extra batches cost
  0.40–0.55 ms, 0.5–0.7 µs each: v2 measured +0.6–0.85 ms a frame for its split.
- **Unset, many vertices** (the candidate, f96cd45d): 20,000 small boxes in one instanced draw (480,000 vertices)
  at 1920x1080 took 0.016–0.023 ms more than with 0.7.0's shaders on a 0.52 ms frame. That was the sixth vertex
  attribute, which only a table batch's vertex shader reads now (below).
- **Memory:** v2's sixteen 512² maps with mips are 21.3 MiB as one array, as they are as sixteen 2D textures.

**After Be The Bullet Hell v2 tested the candidate (f96cd45d).** v2's stage 3 at its Deck preset (1280x800, RTX 3070
Ti, GPU median, ms; "merged": the merged distance models without a detail):

| Scene | No detail, 0.7.0 | No detail, candidate | Table | Split, 0.7.0 | Merged |
| --- | --- | --- | --- | --- | --- |
| Day | 1.33 | 1.40 | 1.49 | 1.44 | 1.36 |
| Storm | 1.30 | 1.37 | 1.44 | 1.40 | 1.31 |

Without a table the candidate cost 0.06–0.07 ms more (about 5 %), in the opaque pass (0.91–0.92 → 0.98–0.99 ms), and
the table more than the split. `btbh_gpu_frame_bench` builds a frame like it: 2,000 instanced draws of small kit
pieces, 2.2 million triangles at 960x600, FSR 1 to 1280x800, HBAO, FXAA, the soft sun shadow, pattern 7. Hidden
windows of one process take turns, shuffled every round and rotated over the windows between runs; each turn is
paired with the reference's turn of its round, and rounds another process slowed are dropped (another session ran
v2 and a game on this GPU on and off). The opaque pass against 0.7.0's shaders, median of the pairs (36 runs):

| Static vertex shader reads location 5 | Index in an output of its own | Fragment table code | Opaque pass | Frame |
| --- | --- | --- | --- | --- |
| yes | yes | yes (the candidate) | +0.014 ms | +0.020 ms |
| no | yes | yes | +0.000 ms | +0.010 ms |
| yes, packed into `animated_model` | no | yes | +0.027 ms | +0.035 ms |
| no | no | yes (this release) | −0.001 ms | −0.001 ms |
| no | yes | no | −0.003 ms | +0.003 ms |

- **The cause is the sixth vertex attribute**: every configuration that reads it pays and none that doesn't. The
  index's own flat output and the fragment shader's table code cost nothing measurable, and 0.7.0's shaders under
  this core cost what they cost under 0.7.0's core (+0.001 ms), so the core's per-draw changes don't either. The
  driver gives the scene shaders 0.7.0's registers (64 vertex, 80 fragment).
- **This release without a table, against 0.7.0** (the same frame): in one process (32 runs, configurations rotated
  over the windows, 80 of 128 rounds kept), −0.008 ms on the opaque pass (10th percentile −0.014) and −0.017 ms
  (−0.013) on the frame; the candidate measured +0.021 (+0.023) and +0.023 (+0.023) in the same runs, and a second
  copy of 0.7.0's shaders +0.003 (+0.002). Against 0.7.0's core and shaders in alternating processes: +0.009 and
  +0.013 ms on the opaque pass (10th percentile +0.013 and +0.012; two sets of 20 and 16 pairs), where the candidate
  measured +0.033 (+0.029); 0.7.0's shaders under both cores, +0.002. Separate processes scatter by up to 0.03 ms; the
  two methods differ by about 0.02 ms on what remains, and both put the candidate's extra cost back.
- **No samples for none, measured and not kept.** Branching on the flat index so that a triangle at or past the count
  (or a layer of 255) samples nothing saved nothing with 85 % of the triangles on 255 (+0.007 ms) and cost
  +0.029–0.035 ms where every triangle samples; returning early on the index alone saved 0.003–0.011 ms and cost
  0.013–0.019 ms. The candidate's table cost the same on both meshes: those samples aren't where a table's cost is.
  The table samples and selects, as before.
- **The table, before and after:** pushing its block once a run instead of once a batch took its cost from +0.126 to
  +0.090 ms (85 % of the triangles on 255 or all of them alike). Against no table, the candidate's core and shaders
  against this release's: with 85 % of the triangles on 255, +0.148 → +0.109 ms on the opaque pass and +0.151 → +0.109
  ms on the frame; with every triangle on an entry, +0.147 → +0.107 and +0.144 → +0.104 (16 alternating pairs, each
  against 0.7.0's shaders without a table in its own process). Where the rest goes isn't established; the table's
  vertex shader reads the sixth attribute (0.014–0.027 ms above), and with every triangle on 255 the table still costs
  +0.089 ms.
- Not measured: a Steam Deck (on AMD every vertex output costs too, and this release's static vertex shader passes
  on what 0.7.0's did), v2's own frames with this release.

### Upgrading
- Nothing to set: a zeroed batch has no table.
- Rebuild the shaders with the C core. 0.7.0's shaders still work under this core and draw everything as before
  (the extra attribute, sampler and uniform buffer go unread); with them a table batch fails the present with the
  shader's path. This release's shaders don't work under an older core.
- **A new shader file: `production_model_detail_table.vert`** (in `CMakeLists.txt`'s list after
  `production_model.vert`; SPIR-V and MSL, a metallib on Apple). The present loads it from the directory of the
  static vertex shader it is given, for a static batch with a table only: a host that draws a table needs it beside
  `production_model.vert`; one that doesn't can leave it out. Hosts that name their shaders add it to the list
  (CHIMERA's and Tyrian3D's come from `CMakeLists.txt`, and v2 builds that list). The candidate's shaders (f96cd45d)
  have no such file: under this core their table batches fail the present with its path; rebuild them.
- The batch is 280 bytes: Rust hosts with bindgen regenerate the bindings (`..Default::default()` leaves the table
  NULL); a build script can gate on `BTBH_GPU_SCENE_HAS_WORLD_DETAIL_TABLE`.
- To adopt it (v2): load the sixteen macro maps as one array (`btbh_gpu_window_texture_array_load_ex`, linear,
  repeat, mips), fill eight entries, write each kit vertex's entry into `joints[0]` (255 for the untextured
  materials), and set `world_detail_table` on the merged distance models (and on the full models, with a constant
  index), leaving `world_detail` NULL. Then the eight 2D detail sets and `BTBH_LOD1_SPLIT` can go. See RFC 0009,
  "Implementation notes (phase 2)".
- Swift: no API.

### Known
- Without a table, Be The Bullet Hell v2's main pass measured about 0.02 ms more than with 0.7.0 in each of its four
  pairs (0.72–0.73 ms against 0.74–0.77 ms by day), though its total GPU time stays within noise. This release's own
  bench put the residual within ±0.013 ms, with both signs. Its cause isn't established: the vertex shaders are
  0.7.0's SPIR-V, so what differs is the fragment shaders' unused table path and their bindings (a third uniform
  buffer, a one-layer fallback array).

## [0.7.0] — 2026-11-20

Two opt-in additions requested by Be The Bullet Hell v2: `btbh_gpu_window_scene_prewarm`, which makes the
scene's pipelines, shaders and targets at load, and pattern 7 of the procedural surface detail, the facade's
weather without its grain (phase 1 of [RFC 0009](docs/rfc/0009-world-detail-table.md)). Nothing changes until a
game uses them: every other pattern, and a zeroed batch, renders byte for byte as in 0.6.0. The scene fragment
shaders changed: rebuild the shaders together with the C core.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes (23/23), the Swift build and the full Swift suite
(301 tests, 2 skipped, 0 failures), on the two features together. With pattern 7 unused, 0 pixels differ from 0.6.0's core and shaders: a
gallery of 15 scenes, patterns 0–6 among them, through every scene shader variant (245,760 pixels), and
`btbh_gpu_scene_target_smoke`'s nine images (90,368 pixels), each written by a build of 0.6.0 and by this one.
Pattern 7 renders byte for byte as pattern 3 with x and y at 0 through the six scene shaders, dry and soaked
(393,216 pixels). The prewarm's smoke shows that its frames make nothing and match a cold window's to the byte.
macOS (Metal) isn't verified.

Be The Bullet Hell v2 tested it (bindgen regenerated, all 70 shaders rebuilt):
- The same v2 source against 0.6.0 and this release gives byte-identical frames at frame 900 in six scenes (day,
  dusk, storm and night, the Deck preset by day, Low in the storm), with the prewarm on or off and pattern 7 off.
- Its storm stage on High (about 2,120 batches): the prewarm takes 1.88 s the first run after a shader build, then
  23–36 ms. Frame 0's present goes from 93–121 ms to 67–89 ms, of which the scene's preparation from 22.8 to
  0.3 ms.
- Pattern 7 on Low and the Deck preset: nothing measurable dry, about 0.01 ms in the rain. The street darkening and
  the wet walls are subtle from its classic camera but visible.

### Added
- **Pattern 7, `BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER`**: a host sets `detail_parameters` to `{ 0, 0, 0, 7 }`
  (Be The Bullet Hell v2's `[0, 0, 0, 7]`). It is pattern 3's weather without the triplanar noise, the stains and
  the bump:
  - every face darkens toward the street: × 0.8 at the flat world height 0, rising to × 1 at a quarter of a render
    unit;
  - with `BTBHGPUSceneLighting.surface_wetness`, steep faces turn a shade darker and semi-gloss (at 1: × 0.85 and a
    roughness of 0.3 on vertical walls). Level faces only darken.
  - It renders byte for byte as pattern 3 with x and y at 0, whatever pattern 3's z, without the noise's 40 hashes
    a pixel.
  - x, y and z mean nothing yet and must be 0. The present fails with `BTBH_GPU_INVALID_ARGUMENT` for pattern 7
    with any of them set, and for any pattern above 7.
  - For v2: on facades where the world detail replaces the grain, and as `SurfaceLook::flat()`'s facade on Low and
    the Deck preset, which lost the darkening and the wet walls with the grain.
- **Names for the patterns**: `BTBH_GPU_SCENE_DETAIL_NONE`, `_GROUND`, `_GRASS`, `_FACADE`, `_PAVING`, `_GLASS`,
  `_LAMP_LENS` (0–6, as before) and `_FACADE_WEATHER` (7). `BTBH_GPU_SCENE_HAS_FACADE_WEATHER`, defined with them.
- Swift: `SurfaceDetail.Pattern.facadeWeather` and `SurfaceDetail.facadeWeather`. It needs nothing but its
  pattern and goes native as `{ 0, 0, 0, 7 }`, whatever its other fields say.
- Tests:
  - `btbh_gpu_scene_order` (no GPU): which detail parameters the present accepts, pattern 7 and the rounding
    included.
  - `btbh_gpu_world_detail_smoke`: pattern 7 against pattern 3 with x = y = 0 (z 6 and 0.37) through the six scene
    fragment shaders, dry and soaked (0 pixels differ); its refusals; under 0.6.0's shaders it draws as no pattern;
    and its bench (`BTBH_SMOKE_BENCH=1`, or `=weather` for this one only). The unset gallery grows from 8 to 15
    scenes: patterns 0–6 together through the six shaders, soaked in the rain at night, and once dry by day.
- **`btbh_gpu_window_scene_prewarm`** (asked for by Be The Bullet Hell v2, whose runs stalled for 22–32 ms about
  0.3 s in): makes at load what a window's scene presents would make the first time they draw. A host calls it
  before its first frame with the shader paths, render size, lighting, post settings and batches the frames will
  present. Those frames then make no shader, pipeline or target.
  - It makes each batch's model pipelines for those settings (the sun's, the omni or no shadow; the radiance
    cascades or not; FSR 3's and the SSAO/SSR outputs or not; skinned or not; per blend, depth compare, cull mode
    and stencil use; the fast unlit shader). Also the shadow maps and their pipelines, the radiance cascades' and
    FSR 3's pipelines and resources, SMAA's or FXAA's, the scene's targets, the post chain's pipelines, the
    distance pass and the refraction copy.
  - It runs the present's own steps, so the two can't drift apart. It draws nothing and leaves every frame's
    state alone (FSR 3's history and jitter, the retained shadow maps, the cascades' history): the frames are the
    same to the byte with or without it.
  - The batches are taken as the present takes them, without their instances. A second call with the same
    arguments makes nothing. Settings change the pipelines: call it once per quality preset the game uses, and
    again with the batches a level adds.
  - It refuses what the present refuses, and a call while a scene waits for its canvas, with
    `BTBH_GPU_INVALID_ARGUMENT`. A missing shader fails it as it would fail the present, with the path.
  - It covers the window's frames, at its size now. A resize or another render size makes the targets anew at the
    next present (the pipelines stay). `btbh_gpu_window_scene_render_to_target` keeps its own.
- `BTBH_GPU_HAS_SCENE_PREWARM`, defined with it.
- GPU smoke `btbh_gpu_scene_prewarm_smoke` (hidden windows, a debug device). A scene like v2's (FSR 3, the sun's
  shadow, SSAO, SSR, bloom, fog, vignette, a skinned unit, an x-ray stencil wall) draws its effects from frame 6:
  a decal, an additive unlit flash, a premultiplied soft particle, the x-ray ghost and a refraction strip.
  - Cold, its first frame makes 35 shaders and 40 pipelines, and frame 6 makes 22 shaders and 11 pipelines.
    Prewarmed, the window makes exactly those in the call, and none of its 16 frames makes any. Each frame matches
    the cold window's to the byte.
  - The same with the radiance cascades and an omni spot shadow (69 shaders, 65 pipelines).
  - A second prewarm makes nothing. A prewarm for FSR 1 makes what FSR 1 needs, and the FSR 1 frame makes nothing.
  - The refusals: each argument, a scene waiting for its canvas, a missing shader.
  - `BTBH_SMOKE_BENCH=cold` or `=prewarm` times one sequence at 1080p. `BTBH_PREWARM_SMOKE_DUMP` and `_REFERENCE`
    compare the cold frames of two builds.
- Internal: the renderer makes every shader and pipeline through `btbh_gpu_create_shader`,
  `btbh_gpu_create_graphics_pipeline` and `btbh_gpu_create_compute_pipeline`, which count them and the time they
  take (`btbh_gpu_creation_stats`).

### Changed
- Shaders: `production_model.frag` and its five variants take pattern 7. Pattern 3's street darkening moved into a
  function both patterns call. No binding, uniform or shader file changed. The unlit, radiance-cascade source and
  shadow shaders don't change.
- Header comments: `detail_parameters` documents every pattern (it named 0–3), and `surface_wetness` names the
  facade patterns too (it named 1 and 4, though the shader wets pattern 3's walls as well).
- The present's setup, model pipeline and target steps are three functions now, which the prewarm shares. A frame
  with a refracting batch makes the refraction copy with its other targets, before its passes. No pixel changes:
  the smoke's 16 FSR 3 frames and the world detail smoke's eight gallery scenes match 0.6.0's core to the byte.

### Measured
**Pattern 7.** Windows, RTX 3070 Ti, `BTBH_SMOKE_BENCH=weather`: the world detail's eight coplanar screen-filling
walls drawn with `LESS_EQUAL`, 10 interleaved turns of 20 frames, the fastest turn of each of two runs. Per screen of
facade:
- Pattern 7: under 0.01 ms dry, within the bench's noise at 1920x1080 and 0.001–0.002 ms at 960x600. Soaked (the
  wet walls take the face normal from derivatives): 0.012–0.025 ms at 1920x1080 and up to 0.007 ms at 960x600.
  RFC 0009 estimated under 0.01 ms.
- Pattern 3 (x 0.07, y 0, z 6): 0.17–0.20 ms at 1920x1080 and 0.046–0.060 ms at 960x600. Pattern 7 saves
  0.165–0.18 ms and 0.045–0.056 ms of it.
- Unset, against 0.6.0's shaders: nothing measurable (within ±0.011 ms at 1920x1080, either sign).
- A Steam Deck isn't measured.

**The prewarm.** Windows, RTX 3070 Ti (driver 621.14), Vulkan, the driver's shader cache warm. `BTBH_SMOKE_BENCH` at
1920x1080 rendered at 960x540 with FSR 3, six runs of each, alternating, in separate processes. CPU milliseconds of
the present call, median (range):

| | Without the prewarm | With it |
| --- | --- | --- |
| The prewarm call | – | 45.4 (43.4–46.7) |
| First present | 41.8 (37.3–55.5) | 5.4 (4.9–5.6) |
| Second present | 2.1 (1.8–2.3) | 2.2 (1.9–2.5) |
| First present with the effects (frame 6) | 10.9 (10.5–15.6) | 0.34 (0.24–0.40) |
| Later presents | 0.3 | 0.3 |

- The cold first present is what it makes. The creation calls for its 35 shaders and 40 pipelines take 14–20 ms.
  Reading the shader files and creating the targets, FSR 3's resources and the shadow maps take most of the rest.
  A quieter series measured 25–31 ms, 10–11 of them in the creation calls.
- The effects' first frame makes 22 shaders and 11 pipelines (5–8 ms in the calls) and reads their files.
- The first two prewarmed frames still cost 5 and 2 ms more than later ones (cold frames pay the same): the GPU
  API's first use of render passes, descriptor pools and uniform buffers, which only drawing makes.
- The first run after the shaders were built (a debug device) took 1.9 s for the first frame's creations and 3.0
  s with the cascades: the driver compiled them. Later runs take 10–20 ms: its shader cache.
- Nothing persists between runs but the driver's cache. SDL 3.4 makes its Vulkan pipelines without a pipeline
  cache and has no API for one.
- A Steam Deck isn't measured.

### Upgrading
- Nothing to set: zeroed batches keep pattern 0, and a host that never calls the prewarm presents as before.
- Rebuild the shaders with the C core. 0.6.0's shaders still work under this core, but draw a pattern-7 batch as
  no pattern, without its weather, and nothing detects that (pattern 7 adds no named resource to check for). This
  release's shaders under 0.6.0's core draw as before, and that core refuses pattern 7.
- No struct changed. Rust hosts with bindgen get the new function and constants when they regenerate the bindings.
  A build script can gate on `BTBH_GPU_HAS_SCENE_PREWARM` and `BTBH_GPU_SCENE_HAS_FACADE_WEATHER`.
- To adopt pattern 7 (v2): `detail: [0.0, 0.0, 0.0, 7.0]` where `kit_surface` replaces the grain, and for
  `SurfaceLook::flat()`'s facade. See RFC 0009, "Compatibility".
- To adopt the prewarm (v2): after loading the models and textures, call it once per quality preset with the
  arguments of the first present, and with batches for everything a stage will draw: each blend, depth compare,
  cull mode and stencil use, skinned or not, the effects and the refraction strips. No instance data is needed.
- Swift: `SurfaceDetail.facadeWeather` on a material. A `switch` over `SurfaceDetail.Pattern` without a `default`
  needs the new case. The prewarm has no Swift API yet.

### Known
- The prewarm can't remove what SDL makes while drawing. In v2's storm stage (about 2,100 draws) one frame between
  the 6th and the 10th still takes 25–28 ms, 24–25 of them in encoding the geometry at an unchanged draw count:
  most likely SDL creating a command buffer's descriptor pools on first use. Not fixed in this release.
- v2's first presented frame after frame 0 takes 1.3–1.5 s off-screen with or without the prewarm (the scene's
  encoding is 19 ms of it): the window's first canvas and swapchain present. Not investigated yet.

## [0.6.0] — 2026-11-20

An opt-in addition for Be The Bullet Hell v2: the world detail, phase 1 of
[RFC 0008](docs/rfc/0008-world-projected-detail.md). Nothing changes until a game sets it: a zeroed batch renders
byte for byte as in 0.5.1. The scene fragment shaders changed (three more textures and a bigger second uniform
buffer): rebuild the shaders together with the C core.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes (22/22), the Swift build and the full Swift suite (301
tests, 2 skipped, 0 failures). With nothing set, 0 pixels differ from 0.5.1's core and shaders: a gallery of eight
scenes through every scene shader variant (131,072 pixels) and `btbh_gpu_scene_target_smoke`'s nine images (an FSR
3 frame among them, 90,368 pixels), each written by a build of 0.5.1 and by this one. macOS (Metal) isn't
verified.

Be The Bullet Hell v2 (Rust, bindgen) tested it on its stage 3 by day, on a desktop RTX, with all 70 shaders
rebuilt and its macro sets bound per class (packed, the lot's index as the seed): no errors, nothing broken. GPU
medians of two passes, in ms:

| Preset | 0.5.1 | 0.6.0, unset | Detail | Detail and the facade grain |
| --- | --- | --- | --- | --- |
| Deck | 1.301 / 1.300 | 1.290 / 1.296 | 1.322 / 1.340 | 1.327 / 1.331 |
| Low | 1.606 / 1.601 | 1.612 / 1.619 | 1.691 / 1.706 | 1.702 / 1.694 |
| Medium | 2.690 / 2.665 | 2.663 / 2.658 | 2.651 / 2.651 | 2.779 / 2.765 |
| High | 3.036 / 3.030 | 3.036 / 3.034 | 2.932 / 2.953 | 3.210 / 3.208 |

Unset costs nothing measurable in its frame. The detail costs 0.03–0.05 ms on the Deck preset and 0.08–0.09 ms
on Low, and is cheaper than the triplanar facade grain it replaces on Medium and High. A Steam Deck isn't
measured yet.

### Added
- **`BTBHGPUSceneGeometryBatch.world_detail`** (appended at offset 264: the batch grows from 264 to 272 bytes on
  64-bit) pointing at a **`BTBHGPUSceneWorldDetail`** (64 bytes): a second texture set for a batch, projected from
  its flat world position instead of read through TEXCOORD_0. NULL draws as before. One detail can serve any
  number of batches; the renderer reads it during the present call only.
  - Up to three textures: albedo, normal, ORM. The albedo's rgb times `albedo_scale` multiplies the albedo. The
    normal's tilt (OpenGL +Y, xy read, z rebuilt) times `normal_scale` is added to the first set's. The ORM's r
    multiplies the occlusion, its g times `roughness_scale` the roughness. Metalness and emission don't change.
  - `BTBH_GPU_SCENE_WORLD_DETAIL_ALBEDO_IN_ORM_BLUE`: a grey albedo in the ORM's blue (linear). Two textures and
    two samples instead of three. v2's layout.
  - The projection uses the face's own normal, so a face never switches halfway across. Level faces (within
    `level_degrees` of flat, 18 by default) are projected straight down: u along +x, v to the north (-z), every
    `level_tile`. Other faces run along the face: u to the right seen from the front, v up the face (the height
    on walls, the distance up the slope on pitched faces), every `wall_tile`. The image is upright on walls and
    has its top to the north on roofs.
  - It uses the position before `world_curvature` bends it, so the pattern stays put as the camera moves. It is
    for static geometry: on anything that moves (skinned units, wind, billboards) it slides.
  - `seed_component` (1..4) names an instance custom float holding a whole number, such as a lot's index. It
    offsets the pattern, so neighbouring buildings don't share their streaks. Give all of a building's
    instances the same one. 0 shares one pattern for all.
  - Zeroed scales mean 1 and a zeroed angle 18 degrees. The tiles have no default.
  - Load the textures with `BTBH_GPU_TEXTURE_WRAP_REPEAT`.
  - A detail whose three textures are NULL, or one on a refracting batch, draws as without one.
- **Refusals**: the present fails with `BTBH_GPU_INVALID_ARGUMENT`, naming the batch, for a tile that isn't
  finite and above 0, a scale that isn't finite, `level_degrees` outside [0, 90), `seed_component` above 4, an
  unknown flag, `reserved` not 0, `ALBEDO_IN_ORM_BLUE` with an albedo texture or without an ORM texture, or a
  texture of another window.
- `BTBH_GPU_SCENE_HAS_WORLD_DETAIL`, defined with it.
- Native test `btbh_gpu_world_detail` (no GPU): the projection's C copy (`src/gpu/btbh_gpu_world_detail.h`) against
  the RFC's examples, the seed's hash, the uniforms and the refusals. `btbh_gpu_scene_order` checks the layout.
- GPU smoke `btbh_gpu_world_detail_smoke`:
  - unset: the gallery byte for byte the same with `world_detail` NULL, with a detail without textures, and with
    an earlier release's shaders (`BTBH_WORLD_DETAIL_BASELINE_SHADER_DIR`); `BTBH_WORLD_DETAIL_DUMP` and
    `BTBH_WORLD_DETAIL_REFERENCE` compare builds of two releases;
  - every pixel of roofs, the ground, an underside, walls, a 45 degree wall and a 30 degree pitch, read back
    against the C copy (all match);
  - two seeds giving two offsets, packed against separate (byte for byte), a neutral detail, the refusals and
    old shaders.

### Changed
- Shaders: `production_model.frag` and its five variants take three more textures after the dig mask (t11–t13,
  t10–t12 or t6–t8). Their second fragment uniform buffer grows from 32 to 80 bytes (`BatchExtension`, was
  `DigMask`). They include a new file, `production_world_detail.hlsli`. No shader file is new or renamed. The
  unlit, radiance-cascade source and shadow shaders don't change.
- A batch drawing a world detail never takes the fast unlit pipeline (its shader samples none).
- Shaders from before 0.6.0 would draw a detailed batch without its detail, without a word. So a present with
  one checks that the scene's fragment shader names `world_detail_normal_texture` (SPIR-V; Metal libraries
  aren't checked). Otherwise it fails with `BTBH_GPU_INVALID_ARGUMENT` and the shader's path. Without a detail,
  0.5.x shaders still draw as before under this core.

### Measured
Windows, RTX 3070 Ti, `BTBH_SMOKE_BENCH=1`: eight coplanar screen-filling layers drawn with `LESS_EQUAL`, 512²
maps with mips, 10 interleaved turns of 20 frames, the fastest turn of each of two runs. Per screen of detailed
surface:
- Packed (two samples): 0.042 ms at 1920x1080 and 0.005 ms at 960x600 under a heavy pixel (soft sun shadow, 40
  lamps, 32 point lights); 0.045 ms and 0.012 ms under a light one. Three maps: 0.027–0.054 ms and 0.008–0.012
  ms. RFC 0008 estimated 0.02–0.04 ms at 1080p.
- Unset, against 0.5.1's shaders: nothing measurable under the light pixel. Under the heavy one, 0.03–0.04 ms a
  1080p screen (about 2 %) and 0.005 ms at 960x600 (about 1 %): the price of the longer path's registers. The
  Deck's figure (and the register count on its GPU) is still to measure.
- The CPU pushes 48 more bytes per batch and binds three more textures (the same fallbacks for every batch
  without a detail).

### Upgrading
- Nothing to set: zeroed batches (`= {0}`, `..Default::default()`, Swift's `init()`) have `world_detail` NULL.
- Rebuild the shaders with the C core. 0.5.x shaders still draw under this core as long as no batch has a
  detail. 0.6.0's shaders don't work under an older core: its pipelines declare three samplers too few.
- Rust hosts with bindgen (Be The Bullet Hell v2, CHIMERA): regenerate the bindings for the bigger batch. A build
  script can gate on `BTBH_GPU_SCENE_HAS_WORLD_DETAIL`.
- To adopt it (v2): load each macro set with `WRAP_REPEAT` (packed: the normal, and the ORM with the albedo in its
  blue, linear), keep one `BTBHGPUSceneWorldDetail` per class with `ALBEDO_IN_ORM_BLUE`, the class's tiles and
  scales of 1.25, set `world_detail` on the class's batches, and write each building's lot index into the custom
  float `seed_component` names (v2: 4, float 23 of the instance record). See RFC 0008, "Compatibility".
- Swift: no API yet. The layer builds batches zeroed, so nothing changes.

## [0.5.1] — 2026-11-12

0.5.0 plus a fix for its destructible terrain, found by Be The Bullet Hell. No API changed and no shader changed:
rebuilding the C core is enough. A host without a terrain draws as in 0.5.0.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes (20/20), the Swift build and the full Swift suite (301
tests, 2 skipped, 0 failures). Be The Bullet Hell: 5709 tests, 0 failures. In its captures, a bare crater and 19
overlapping boss craters show clean lips, with no floor over the bowls and no holes. `update` costs what it did:
about 8.7 ms of work per 13 m crater, against 8 before. macOS (Metal) isn't verified.

### Fixed
- Destructible terrain: a host's floor no longer shows as a sawtooth along the top of a crater's bowl wall (found
  by Be The Bullet Hell). Where the patch's surface drops across a cell column, as it does where a bowl cuts its
  rim, the dig mask held the surface's height on the column's high side only. Floor between that height and the
  wall was kept and stuck out over the bowl, cut off at the column's edge. Each texel now holds the lowest point of
  the patch's top surface over its column, counting a wall that goes on into the chunk below.
  - The same columns are masked as before; only their heights are lower. A zeroed batch, and a dug batch away
    from any patch, draw as in 0.5.0. The shaders are unchanged: rebuilding the C core is enough.
  - `Tests/Fixtures/sdf_terrain/crater.png` changes in 544 pixels, all along the bowl's inner lip: the reference
    had the sawtooth (light ground teeth) in it, and the bowl's wall now shows there.
  - New tests: the GPU smoke renders Be The Bullet Hell's crater from its gameplay camera (no floor pixel over
    the bowl, no background), and the native test checks the mask over four walls, including one that crosses a
    chunk's floor.

## [0.5.0] — 2026-11-12

Opt-in additions for 0.4.0's games:
- destructible terrain from SDF edits, phases 1 to 3 of [RFC 0007](docs/rfc/0007-destructible-terrain.md) (asked
  for by Be The Bullet Hell and CHIMERA on #3), and a Swift layer for it (asked for by Be The Bullet Hell);
- three font features, asked for by CHIMERA after it tested 0.4.0's small-text loader;
- two scene features for CHIMERA: batches that cast no sun shadow, and a front-to-back opaque pass.

Nothing changes until a game uses them: a zeroed `BTBHGPUFontDesc.flags` bakes what 0.4.0 bakes, byte for byte,
and the canvas draws what it drew; a zeroed batch, a zeroed `BTBHGPUScenePost` and a host with no terrain render
as in 0.4.0 (in Swift: a platform with no terrain set, whatever its materials say). One shader is new
(`production_canvas_coverage.frag`). The scene, unlit, shadow and radiance-cascade material-source shaders changed
for the terrain (a dig-mask branch that a zeroed batch never takes): rebuild the shaders together with the C core.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes (20/20), the Swift build and the full Swift suite (301
tests, 2 skipped, 0 failures).
- Be The Bullet Hell, with nothing set (`83e05749`, before CHIMERA's notes and the Swift terrain): 5701 tests, 0
  failures, and no frame time change it could measure. With craters, through the Swift layer (`a9b39f28`): 5709
  tests, 0 failures. It used one terrain per city: 0.5 m cells, 10,400 chunks of 32 cells, and a heightfield base
  at its floor tiles' tops. Crater and collapse edits dug through its floor tiles. With craters on against off,
  interleaved, it ran at 77.7 / 77.2 fps (boss), 104.6 / 104.3 (stress) and 103.3 / 101.8 (mid), which is within
  noise. After nine 13 m craters it held 5.7 MB of meshes and 20.7 MB of mask.
- CHIMERA, on `751ddb01` (this release's C core): 996 workspace tests, both against it and against 0.3.0. With
  nothing set, 0 pixels differ from 0.4.0. It turned on the kerning pairs, R8 atlases, `SNAP_X_HEIGHT`,
  `NO_SUN_SHADOW`, and its ground on `KEEP_ORDER` drawn after the scenery. It has no terrain, so the dig mask and
  the refusal of old shaders aren't exercised there.
- macOS (Metal) isn't verified.

### Added
- **`BTBHGPUSdfTerrain`** (`include/btbh_gpu/btbh_gpu_sdf_terrain.h`, included at the end of `btbh_gpu.h`;
  `BTBH_GPU_HAS_SDF_TERRAIN`): the ground before any damage (a heightfield, or the host's batch function) and an
  ordered list of edits: sphere, ellipsoid, rounded box, capsule, rounded cylinder and torus shapes that ADD,
  SUBTRACT, INTERSECT (within the edit's bounds) or PAINT, with a smooth-min radius and a material.
  - `btbh_gpu_sdf_terrain_create` needs no window; `add_edit`, `set_edit` (non-destructive) and `remove_edit`;
    `update` with a budget in microseconds and an optional `run_jobs` callback (the same results either way).
  - Queries from the edit list, exact whatever the budget left pending: `distance`, `height`, `raycast`,
    `sample_height_deltas`, and `take_changes` for the rectangles whose look changed.
  - Sparse 8³ bricks of int8 distances only where edits reach; chunk meshes from surface nets with smooth or
    faceted normals, vertex colours from `material_colors` and watertight seams. `chunk_count`, `chunk` (a custom
    mesh to draw as an ordinary batch) and `chunk_geometry` (its triangles on the CPU, also without a window).
    Triangles are clockwise seen from outside: front faces for `BTBH_GPU_SCENE_CULL_BACK` under a camera built as
    the Swift layer builds it.
  - The edit cap (`max_edits`, 4096 by default): `edit_cap` freeze folds the oldest edits into the base, reject
    makes `add_edit` return 0.
  - `btbh_gpu_window_sdf_terrain_attach` / `btbh_gpu_sdf_terrain_detach`: the GPU side (the chunk meshes and the
    dig mask) on a window. Destroying the window detaches its terrains.
- **`BTBHGPUSceneGeometryBatch.dug_by`** (appended): ground that a terrain may dig through. Where the terrain's
  patch has taken over (a crater, a mound's foot, paint), the batch's fragments that don't lie more than a tenth
  of a cell under the patch's top surface are discarded at their flat world position (so `world_curvature`
  keeps the hole under its patch), in the colour, shadow and radiance-cascade passes. The mask is one R16F
  texel per cell column over the terrain's bounds, made on the first patch; until then the batch draws exactly
  as with NULL. A dug batch takes the shadow pipeline with a fragment stage while the mask exists. Shaders from
  before 0.5.0 would draw a dug batch undug without a word, so a present with a dug batch checks that the scene's
  fragment shader samples the mask (SPIR-V names it; Metal libraries aren't checked) and otherwise fails with
  `BTBH_GPU_INVALID_ARGUMENT` and the shader's path. Without `dug_by`, older shaders still draw as before.
- **Swift: `GPUSdfTerrain`** (BTBHRendererGPU, asked for by Be The Bullet Hell): the terrain without the C API.
  - `GPUSdfTerrain(GPUSdfTerrainDescriptor)`: bounds, cell size, chunk cells, `maxEdits` and `editCap`, smooth or
    faceted `normals`, a `.flat(height:)` or `.heightfield(heights:width:depth:cellSize:)` base with its surface
    and subsurface materials and depth, up to eight `materialColors` (sRGB like every Swift colour; linearised
    for the C core), and `concurrentJobs` (`run_jobs` over `DispatchQueue.concurrentPerform`). A flat base is a
    one-cell heightfield. Destroyed on deinit. It needs no window, so its edits and queries work headless.
  - `addEdit(_:) -> GPUSdfEditID?` (nil for an invalid edit, or at the cap with `.reject`), `setEdit(_:to:)` and
    `removeEdit(_:)` (false for an id that was removed or frozen), `update(budgetMicroseconds:)` returning a
    `GPUSdfTerrainReport` (with `isSettled`), `height(x:z:fromY:) -> Float?` (nil where the C call gives
    -INFINITY), `raycast(origin:direction:maxDistance:) -> RenderVec3?`, `distance(at:)`, and `takeChanges()` as
    `RenderRect`s (x and width along world x, y and height along world z). `GPUSdfEdit` takes the six shapes and
    four operations with a `RenderQuaternion` rotation.
  - `GPUPlatform.setSdfTerrain(_:)` attaches one to the window and detaches the one before; nil detaches it, and
    closing the window does too (attach it again after reopening). `GPUPlatform.sdfTerrain` and
    `GPUSdfTerrain.isAttached` say which. While one is attached, every scene frame draws each chunk that has a mesh
    as an ordinary custom-mesh batch on one identity instance, with `GPUSdfTerrain.material`
    (`MaterialDescriptor.default` unless set: white albedo times the vertex colour, back faces culled, casting and
    taking shadows, bent by the world curvature like everything else). Chunks are culled like persistent ranges:
    drawn in view, and into the sun's shadow map only when their shadow can reach the view. A frame with no other
    draw still draws nothing.
  - FSR 3: the reactive mask is written only by the transparent pass, and `reactive_mode` only chooses how a
    transparent batch writes it, so an opaque chunk can't mark it. For `reactiveFrameCount` scene frames (4) after
    a chunk's mesh changes, the chunk is drawn once more in the transparent pass, unlit, black, additive and with
    `lessEqual` depth: it adds exactly nothing to the colour, and its alpha (1) times `BTBH_FSR3_REACTIVE_SCALE`
    goes into the mask. Only while FSR 3 runs; 0 turns it off.
- **Swift: `MaterialDescriptor.dugByTerrain`** and **`ModelMaterialPatch.dugByTerrain`** (BTBHRenderer, next to
  `castsShadow`): the material's batches get `dug_by` set to the platform's attached terrain, however they are
  submitted (models, instances, persistent range lists, transform streams, meshes). nil in a patch keeps the
  imported material's (false). With no terrain attached, or one without a patch yet, they draw as before. Be The
  Bullet Hell's floor tiles take `castsShadow: false, dugByTerrain: true` in their material patch.
- Swift GPU tests `GPUSdfTerrainTests`: the handle without a window (heights, rays and distances before any
  update and after the edits are removed, changes reported once the meshes are ready, `setEdit` keeping the id,
  refused descriptors and edits, a heightfield base, both caps, and the same bricks, mesh and mask bytes with
  `concurrentJobs` and a budget); chunks drawn through the platform (a mound changes the picture; a dug floor
  with no terrain, a terrain not attached, one attached without edits, one detached and one whose edits were
  removed all give the plain picture byte for byte; attached again, the mound frame byte for byte; closing the
  window detaches); a `dugByTerrain` floor over a crater, drawn as instances, a persistent range list and transform
  streams: the scorched floor shows and no background shows through, while without the flag the floor covers it
  and far from it nothing changes; and the second draw of fresh chunks under FSR 3 (counted in batches) for
  exactly `reactiveFrameCount` frames, never without FSR 3, never with 0, and (forced into a frame without FSR 3,
  where pixels compare) leaving the picture byte for byte as it was. `BTBH_SDF_TERRAIN_PNG_DIR=<dir>` writes the
  frames.
- **All kerning pairs in one call** (CHIMERA made about 16k `btbh_gpu_font_kerning` calls per font):
  `btbh_gpu_font_kerning_pairs(font, pairs, capacity)` copies the font's nonzero pairs, sorted by left then
  right, as `BTBHGPUFontKerningPair { left, right, advance }`, with the advances `btbh_gpu_font_kerning` returns,
  and returns how many the font has whatever the capacity (`NULL, 0` sizes the array). 0 for a font from
  `btbh_gpu_window_font_load`. `BTBH_GPU_HAS_FONT_KERNING_PAIRS` is defined with it.
- **`BTBHGPUFontDesc.flags`**, which had to be 0 in 0.4.0, now holds `BTBH_GPU_FONT_FLAG_*`. Unknown bits are
  still refused. `BTBH_GPU_HAS_FONT_FLAGS` is defined with it.
- **One-channel font atlas**: `BTBH_GPU_FONT_FLAG_R8_ATLAS` bakes the atlas as R8 coverage instead of RGBA8
  (white, coverage in alpha): a quarter of the memory at the same size (at 12 px with `oversample_x` 3, 128 KiB
  becomes 32 KiB). Glyphs, metrics and kerning are the same. The canvas draws a batch whose texture has one
  channel as white x coverage x the vertex colour, with a new shader, `production_canvas_coverage.frag`, which
  it loads from the directory of the textured fragment shader the first time a batch needs it. In the font
  smoke test the R8 rows match the RGBA8 rows pixel for pixel. Elsewhere (a scene material, a readback) the
  atlas is an R8 texture, and `btbh_gpu_texture_update_rgba8` refuses it.
- **Snapped x-height**: `BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT` rasterises with a vertical scale of
  scale x round(x) / x, x being the x-height in pixels, so on a whole-pixel baseline the top of flat lowercase
  ends on a pixel edge instead of leaving a grey row (a cheap stand-in for vertical hinting at 720p). The
  horizontal scale, advances and kerning don't change. `btbh_gpu_font_metrics` reports the scale used:
  `x_height` is a whole number, and ascent, descent, line gap and cap height are scaled to match (`pixel_size`
  stays as asked). In Titillium Web at 16 px the top row of 'z' and 'u' goes from 26% ink to 100%. It only puts
  the x-height's top edge on the grid: a horizontal stroke elsewhere or of a fractional thickness (the bar of
  'e', the cross of 't') still straddles a pixel edge, round tops still overshoot a little, capitals and
  ascenders aren't snapped, and rounding changes the size (10 px Titillium gets about 9% shorter).
  `BTBH_GPU_FONT_FLAG_SNAP_X_HEIGHT_DOWN` (asked for by CHIMERA) rounds down instead, so a face never grows
  taller than asked. In Titillium Web, ascent - descent at 16 px is 15.2 px with either flag; at 12 px it is
  9.1 px rounded down and 12.2 px rounded to the nearest. Under one pixel of x-height it bakes as without the
  flag; the two snap flags together are refused.
- Native test `btbh_gpu_font_smoke`: the pairs against `btbh_gpu_font_kerning`; the R8 atlas against the RGBA8
  one (its alpha texel for texel, a quarter of the bytes, the same drawn text); a present that needs the
  coverage shader and can't find it fails with the path; the snapped metrics; and the top row of
  "xxx zzz uuu vvv nnn ooo eee" with and without the snap. New PNGs: `text-<size>px-ex-r8.png`,
  `text-<size>px-ex-snap.png`, `probe-<size>px-ex-vs-snap.png` and `text-extras.png` / `text-extras-x4.png`.
- **Batches that cast no sun shadow**: `BTBHGPUSceneGeometryBatch.flags` (a byte that was `ssao_reserved[0]`)
  with `BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW`. Such a batch is drawn and shadowed as usual but stays out of both directional shadow maps (the primary sun's and the secondary's), for
  decals, ground overlays and small props whose shadow isn't worth the shadow pass. Every scene call takes it.
  The `_with_visibility` calls' `directional_shadow_visibility` bytes already did this per batch, through those
  calls only; a batch casts when both let it. The spot (or omni) light's shadow stays with
  `spot_shadow_visible`, as before: 0 already casts none there, so a batch that should cast no shadow at all sets
  the flag and leaves `spot_shadow_visible` 0. A shadow map kept over several frames shows a change of the flag
  at its next update. An unknown bit fails the present with `BTBH_GPU_INVALID_ARGUMENT`.
- **Front-to-back opaque pass**: `BTBHGPUScenePost.opaque_sort` (a byte that was `ssao_reserved[0]`, so the
  struct keeps its size) with `BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK`. The opaque pass then draws its batches
  nearest first, so the depth test throws hidden pixels away before they are shaded. The key is the view depth
  (clip w; clip z for an orthographic view) of the batch's centre: the mean, over its instances, of the instance
  transform applied to the centre of the model's or custom mesh's bounds. The sort is stable. It moves only a
  batch whose picture can't depend on what was drawn before it: opaque (not transparent, the alpha blend mode,
  not refracting), visible, `depth_compare` LESS, the stencil off, transient instances, bounds known. Every other
  opaque batch keeps its place and nothing is moved across it: depth compares other than LESS (`LESS_EQUAL`
  overlays, `ALWAYS`), stencil writers and testers, persistent instance buffers (their positions live on the
  GPU), custom meshes with a position that isn't finite, and batches with `BTBH_GPU_SCENE_BATCH_KEEP_ORDER`, a
  second new flag for an order the renderer can't see (a coplanar overlay drawn with LESS, the ground left
  deliberately after the units). Transparent and refracting batches, the shadow maps and the radiance cascades'
  sources draw in the order given, as before. The picture stays the same except where two opaque surfaces have
  exactly the same depth (with LESS the first drawn shows). An unknown value fails the present. One key stands
  for a whole batch, so an instanced batch spread over the view (trees across a map, tiled ground) sorts by a
  mean that lands mid-scene; such batches gain little, and the header says so.
- **`BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK_LESS_EQUAL`**: the same sort, also moving batches drawn with
  `LESS_EQUAL`, for hosts that draw everything with it (as Tyrian3D's batch setup does, and CHIMERA after it);
  under plain `FRONT_TO_BACK` nothing of theirs moves. With `LESS_EQUAL` the last drawn of two surfaces at the
  same depth shows, so a coplanar overlay (a decal, a road on the ground, a selection ring) needs `KEEP_ORDER`
  after what it covers.
- Custom meshes measure their vertices' bounds on create and update, for that key.
- `BTBH_GPU_SCENE_HAS_BATCH_FLAGS` and `BTBH_GPU_SCENE_HAS_OPAQUE_SORT`, defined when these exist, for hosts that
  build against several releases.
- Native test `btbh_gpu_scene_order` (no GPU): which batches sort and which keep their place, the depth they sort
  by (bounds, instance mean, perspective and orthographic, behind the camera), stability, and the two structs'
  sizes and offsets. In `btbh_gpu_scene_target_smoke` (GPU), read back from a render target: a cube's shadow on a
  slab gone with the cube's flag (those texels then match a render without shadows) while the cube is still drawn,
  and kept when the slab has the flag; the sort flipping a depth tie between two copies of a slab (so it does
  reorder), not flipping it when one of them is pinned, writes the stencil, or draws with `LESS_EQUAL` or
  `ALWAYS`, and flipping a `LESS_EQUAL` tie under `FRONT_TO_BACK_LESS_EQUAL` unless one is pinned; a layered
  scene with see-through cubes byte for byte the same sorted; and the refusals. `btbh_gpu_sdf_terrain_smoke`:
  a dug batch with a fragment shader that doesn't name the mask fails the present with its path, and a plain
  batch still draws. `btbh_gpu_font_smoke`: the rounded-down metrics at seven sizes.
  `BTBH_SMOKE_BENCH=1` prints the timings below.

### Changed
- `btbh_gpu_custom_mesh_update` keeps its buffers when the new data fits and otherwise makes them a quarter
  bigger than needed (grow-only), instead of reallocating for every size change. Nothing renders differently.
- Shaders: `production_model*.frag`, `production_model_unlit.frag` and `production_rc_material_source.frag` take
  one more texture (after their others) and a second fragment uniform buffer; `production_shadow.frag` takes a
  texture and a uniform buffer; `production_shadow.vert` and `production_animated_shadow.vert` pass the world
  position on. Shader file names are unchanged.

### Fixed
- Under FSR 3, the relief from brightness (an unlit material with a negative `normal_scale`) sampled its four
  albedo taps without the negative mip bias the albedo itself uses, so it read a blurrier mip and looked flatter
  than at native resolution. The taps now take the same bias. Without FSR 3 the bias is 0 and nothing changes.
  Found by `testFSR3PicksTextureDetailForTheOutputSize`; it dates from the tyrian3d merge (`1021d8b1`).
- Swift GPU tests: the 10 cases that failed on 0.3.0 and 0.4.0 (stale source checks, and three that ignored
  `BTBH_GPU_SHADER_DIR`) check today's renderer; the suite passes.

### Measured
Windows, RTX 3070 Ti, 1920x1080 renders to a target with a heavy pixel (soft sun shadow, 40 lamps, 32 point
lights), `BTBH_SMOKE_BENCH=1`. SDL 3.4 has no GPU timestamps, so a sample is the wall time of 20 frames rendered
back to back and one wait for the GPU, over 20; the configurations took 8 turns each. The machine was shared
(another game held the GPU at 100 %), so turns varied up to fivefold; the fastest turn of each of two runs is
quoted.
- 48 screen-filling slabs given far to near (the worst case): 125 / 133 ms a frame as given, 2.3 / 2.2 ms sorted;
  the nearest slab alone takes 1.1 / 2.0 ms.
- A ground slab and 1024 small units in 64 batches, seen from 45 degrees up, the ground given first: 6.3 / 7.3 ms;
  sorted 5.9 / 5.8 ms (the ground's centre lands among the units, so it moves only part-way back); the ground
  given last, sorted or not (`KEEP_ORDER`), 5.2 / 5.2 ms. The ground alone takes 2.4 / 3.1 ms, the units alone
  4.1 / 4.2 ms.
- In CHIMERA (the main pass's 10th percentile, 770 frames a side, A/B in one run), with `KEEP_ORDER` on the
  ground and everything lying on it: `FRONT_TO_BACK_LESS_EQUAL` alone gained 0.002 ms with 132 units and
  0.019 ms in its town. Scenery drawn before the pinned ground, which `KEEP_ORDER` allows, gained 0.049 and
  0.072 ms; both together, 0.044 and 0.092 ms. A game that already draws its ground last gains little from the
  sort itself.
- CPU (Ryzen 9 9950X, as contended), `btbh_gpu_scene_opaque_order` alone, 200 calls averaged: 17 µs for 256
  batches of 16 instances, 57-200 µs for 2048 batches of one, 0.23-0.31 ms for 1024 batches of 64 (one pass over
  the instances, then the sort). A custom mesh update of 100 000 vertices spends 0.35-0.38 ms on its bounds. The
  default order costs nothing new.
- Swift, same CPU: while a terrain is attached, the scene backend reads every chunk once a frame
  (`btbh_gpu_sdf_terrain_chunk`, for the meshes and their revisions): 14-24 µs a frame for 2116 chunks (Be The
  Bullet Hell's 1440 m map at 0.5 m cells and 64-cell chunks; `testChunkWalkAtBTBHScale`, three runs). The cost
  follows the chunk count: 32-cell chunks would make 16 562 of them on that map (two layers instead of one).

### Not added
- A depth pre-pass. It would draw every opaque batch twice (double the vertex work and draw calls, skinned units
  most of all), need depth-only pipelines for every vertex path (skinning, billboards, world curvature, the
  dissolve and shatter surfaces) and alpha-tested ones, and an `EQUAL` main pass that only holds if both passes
  produce bit-identical depth. Stencil users and depth-compare overrides would have to stay out of it. With the
  sort, early depth already drops most hidden pixels; a pre-pass is worth measuring again once the GPU can be
  timed per pass.

### Known
- `btbh_gpu_sdf_terrain_update` can overrun its budget, because a chunk's mesh build and upload don't split.
  Be The Bullet Hell measured up to 3.8 ms in one frame with 32-cell chunks (5.6 ms with 64-cell ones), and
  about 8 ms of work in all per 13 m crater. Meshing only the bricks near active ones (RFC 0007's next step), or
  splitting the upload, would remove the spikes.

### Upgrading
- Nothing to set: zeroed batches (`= {0}`, `..Default::default()`, Swift's `init()`) have `dug_by` NULL.
  Rebuild the shaders with the C core.
- To adopt the terrain, see RFC 0007 ("Compatibility") and its implementation notes: a base, `dug_by` on the
  host's ground batches, one patch batch per chunk with a mesh, `update` once a frame.
- Swift hosts: create a `GPUSdfTerrain`, call `update` once a frame and `GPUPlatform.setSdfTerrain(terrain)`; the
  backend draws the chunks. Mark the ground with `dugByTerrain: true` in its `ModelMaterialPatch` (or
  `MaterialDescriptor`), next to `castsShadow: false`. Before destroying the window or the terrain nothing needs
  detaching; `setSdfTerrain(nil)` at the end of a level lets the terrain go. Existing calls compile unchanged:
  the new initialiser parameters have defaults.
- Nothing changes unless a game sets `BTBHGPUFontDesc.flags` or calls `btbh_gpu_font_kerning_pairs`.
- A game that bakes R8 atlases must ship `production_canvas_coverage.frag` (`.spv` or `.metallib`) next to
  `production_canvas_textured.frag`. It is in the renderer's shader list in `CMakeLists.txt`, so build scripts
  that read that list pick it up.
- Nothing to set: a zeroed batch and post (`= {0}`, `..Default::default()`) draw as in 0.4.0. A host that names
  every field sees `ssao_reserved` shrink by one byte in both structs.
- To keep a hand-made "units before the ground" order and still sort the units, give the ground `KEEP_ORDER`
  and leave it last.
- `FRONT_TO_BACK` moves only `LESS` batches. A host whose batches start from Tyrian3D's setup draws with
  `LESS_EQUAL`, so turning it on alone moves nothing: use `FRONT_TO_BACK_LESS_EQUAL`, with `KEEP_ORDER` on
  coplanar overlays.
- A dug batch needs the 0.5.0 scene shaders; with older ones the present fails and names the shader.
- SwiftPM hosts: 0.5.0 adds a C file to the package (`btbh_gpu_sdf_terrain_bridge.c`). After checking the
  renderer out from 0.5 back to an older release, SwiftPM may keep its old build plan and fail with
  "couldn't build ... btbh_gpu_sdf_terrain_bridge.c.o because of missing inputs". Deleting `.build/*.yaml` and
  `.build/release/description.json` fixes it (found by Be The Bullet Hell).
- Swift: no wrapper for the batch flags or the sort. Its draws already keep out of the sun's shadow maps
  (`castsSunShadow`, a material's `castsShadow`) through the `_with_visibility` bytes.

## [0.4.0] — 2026-11-12

0.3.0 plus three opt-in features: models that share external textures and V-Sync through `GPUPlatform` (asked for
by Be The Bullet Hell), and readable small text (RFC 0004, option A, asked for by CHIMERA). Nothing changes until
a game uses them. No shader changed.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes (17/17), the Swift build and the Swift GPU tests.
- Be The Bullet Hell: 5699 tests, 0 failures, plus its debug and release builds and a real start. It shared the
  textures of every army body and boss, and its night army capture matched the old build, emission glow included.
  It toggled V-Sync between frames from its Options row, and each switch took the mode asked for.
- CHIMERA: 951 workspace tests against 0.3.0 and the candidate, then 206 against the final one, with no failures.
  On the HUD at 720, 900 and 1440, spacing became even, sharpness was unchanged, small rows at 720 read better,
  frame time was the same, and the font atlases got smaller (31.9 vs 48.8 MB at 1440).
- macOS (Metal) isn't verified, as for 0.2.0.

### Added
- **Models share external textures** (asked for by Be The Bullet Hell, whose 37 army models each uploaded
  their own copy of the same `textures/mc_*.png`): `BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES` for
  `btbh_gpu_window_model_load_ex`. Models loaded with it share one texture per external image (a glTF image
  with a `uri`) and format, through a window-level cache keyed by the image's normalised resolved path: an sRGB
  albedo or emission texture never shares with a linear normal or ORM one. A composed ORM texture is shared by
  its pair of external images, so it is composed once. Embedded (buffer-view) images stay each model's own.
  The path key is lexical (`\` and `/` alike, `.` and `name/..` folded); spellings that differ otherwise
  (letter case, links) load twice, as without the flag. Without the flag nothing changes.
- Ownership, now in the header: a model's textures (`BTBHGPUModelMaterialInfo`) belong to the model. A shared
  one is counted per material slot that holds it; the last model destroyed frees it, the window's destroy frees
  what is left, and `btbh_gpu_texture_destroy` on it does nothing (so a host can't free it twice). Any other
  model texture is the model's alone, as before.
- `BTBH_GPU_MODEL_HAS_SHARED_EXTERNAL_TEXTURES`, defined when the flag exists, for hosts that build against
  several releases.
- Swift: `ModelImportFlags.shareExternalTextures`, and `ModelMaterialPatch.emissionTexture`, which replaces
  an imported material's emission texture as `albedoTexture`, `normalTexture` and `ormTexture` replace theirs.
  It wins over `clearEmissionTexture`. Load it with `colorSpace: .sRGB` to match the importer. Existing calls
  compile unchanged.
- **Readable small text** (RFC 0004, option A): `btbh_gpu_window_font_load_ex`
  bakes a font from a `BTBHGPUFontDesc` with stb_truetype's packer, oversampled (`oversample_x`, `oversample_y`,
  up to 8) and prefiltered. `BTBHGPUFontGlyph` then has fractional offsets and advances and UVs that undo the
  oversampling, so a glyph drawn on the 1/`oversample_x` pixel grid stays sharp and spacing stays even. Its atlas
  is always linear. `snap_advances` rounds advances and kerning to whole pixels. `coverage_gamma` (0.25 to 4,
  0 = 1) is applied once to the atlas while baking: 1.2-1.4 thickens light-on-dark text, and the canvas shader
  doesn't change. An invalid descriptor returns NULL with `BTBH_GPU_INVALID_ARGUMENT` and the reason in the
  report.
- `btbh_gpu_font_metrics`: ascent, descent, line gap and size in pixels (for a plain font, what its report says),
  and x-height and cap height (the tops of 'x' and 'H', unrounded), so a host can pick a size that puts the
  x-height on a whole pixel.
- `btbh_gpu_font_kerning(font, left, right)`: the font's kerning in pixels (GPOS pairs or its kern table),
  precomputed between the baked glyphs. 0 for fonts from `btbh_gpu_window_font_load`.
- `BTBH_GPU_HAS_FONT_LOAD_EX`, defined when these exist, for hosts that build against several releases.
- Native test `btbh_gpu_font_smoke` (GPU): `_ex`'s validation, its metrics against the plain loader (within a
  pixel), kerning, the coverage curve, and a line of text at 10, 12 and 16 px with and without `_ex`, read back
  into PNGs (`font-smoke/` in the build directory). Its face is Titillium Web SemiBold (OFL), added under
  `Tests/Fixtures` with its licence. `check.ps1 -SkipGpuTests` and `SKIP_GPU_TESTS=1 check.sh` skip it.
- **V-Sync through `GPUPlatform`** (asked for by Be The Bullet Hell, which opens its window through it):
  `GPUPlatform.setPresentMode(_:)` switches the present mode between frames without reopening the window
  (`.vsync` for on, `.automatic` for off), and `GPUPlatform.presentMode` says what the window took. While a
  chosen mode resolves to V-Sync, a `.displayRefresh` frame-rate policy stops throttling and leaves the pacing
  to the swapchain, so a whole-hertz throttle can't miss a vblank on a panel that is a little faster; `.fixed`
  caps still apply. Until a game calls it, pacing is as before.

### Upgrading
- Nothing changes unless a model is loaded with `BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES` or a patch sets
  `emissionTexture`.
- Nothing changes unless a game calls `btbh_gpu_window_font_load_ex`: `btbh_gpu_window_font_load` is byte for
  byte the same. No shader changed.
- Swift: no font wrapper yet (Be The Bullet Hell doesn't need one).

## [0.3.0] — 2026-11-11

0.2.1 plus a choosable present mode (V-Sync), asked for by CHIMERA's Graphics tab. New API, opt-in: a zeroed
`BTBHGPUWindowDescriptor` takes the same present mode as before, and nothing else changed. No shader changed.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes, the Swift build, and CHIMERA's build and on-screen
test at 60 Hz. In a running mission, V-Sync toggled on and off without recreating the window, and the report
followed. On capped the frame rate at the refresh. Off left 7 scenes with 0 differing pixels against 0.2.1, at
the same frame rate within noise. macOS (Metal) isn't verified, as for 0.2.0.

### Added
- **Choosable present mode**: `BTBHGPUWindowDescriptor.present_mode` (a `BTBHGPUPresentMode` in a byte that
  was `reserved`, so the struct keeps its size). `BTBH_GPU_PRESENT_MODE_INVALID` (0) takes the first of
  IMMEDIATE, MAILBOX and VSYNC that the window supports, as before. `BTBH_GPU_PRESENT_MODE_VSYNC`,
  `_IMMEDIATE` or `_MAILBOX` asks for that mode, and takes VSYNC, which every window supports, where the window
  lacks it. Any other value fails `btbh_gpu_window_create`. `BTBHGPUWindowReport.present_mode` says what was
  taken.
- `btbh_gpu_window_set_present_mode(window, mode, report)`: switches the mode at run time, without recreating
  the window, by the same rules (0 is the default choice again). The swapchain keeps its SDR composition.
  Call it between frames: with a frame pending (a scene presented, its canvas not yet) it changes nothing and
  returns `BTBH_GPU_INVALID_ARGUMENT`. Switching rebuilds the swapchain and may wait for the GPU to finish
  the frames in flight; a request that resolves to the mode in use does nothing. Before the claim it sets the
  mode the claim asks for.
- `BTBH_GPU_WINDOW_HAS_PRESENT_MODE`, defined when both exist, for hosts that build against several releases.
- Swift: `GPUPresentMode` (`.automatic`, `.vsync`, `.immediate`, `.mailbox`), `GPUWindowProbe`'s
  `presentMode:` parameter (defaults to `.automatic`) and `GPUWindowProbe.setPresentMode(_:)`. Existing calls
  compile unchanged. `GPUPlatform` and `WindowDescriptor` don't take a present mode yet.

### Upgrading
- Nothing to set: a zeroed descriptor, `= {0}` or `..Default::default()`, presents as in 0.2.1.
- For a V-Sync option, V-Sync on is `BTBH_GPU_PRESENT_MODE_VSYNC`, and V-Sync off is 0 (the fastest mode the
  window has). Asking for IMMEDIATE instead gives VSYNC on a window that has only MAILBOX besides it.

## [0.2.1] — 2026-11-11

0.2.0 plus a skinning fix found by CHIMERA. No API changed, but the skinned vertex shaders and the model
loader did: rebuild the shaders together with the C core.

Tested on Windows (Vulkan): `check.ps1` with the GPU smokes, the Swift build, and CHIMERA's build and on-screen
A/B (its original infantry no longer shard at 175 units). macOS (Metal) isn't verified, as for 0.2.0.

### Fixed
- **Skinned vertices away from the world origin** were thrown towards or away from it. A vertex blended from
  several bones moved by (Σw − 1) times its instance's translation, along the line through the world origin.
  At 175 units from the origin that is about 1 unit, enough for long shards on CHIMERA's infantry. Present
  since 0.1.0. Two causes, both fixed:
  - The skinned vertex shaders took the skinned point's w from the blended bone matrix, which makes it the
    weights' sum rather than 1, and the instance matrix then scaled its translation by that sum. They now
    take the point with w = 1. This covers `production_animated_model.vert` (the scene draw, its previous
    pose for motion vectors, and the radiance-cascade source variant
    `production_rc_animated_material_source.vert`) and `production_animated_shadow.vert`.
  - Loading quantised each bone weight to a 255th on its own, so a multi-bone vertex's weights added up to
    254–257 255ths. They now add up to exactly 255: each share is rounded down, and the 255ths left over go to
    the largest remainders. Weights that already added up to 255 (every single-bone vertex among them) pack
    exactly as before.

### Known
- A rigid mesh on a node inside a skin's skeleton (a soldier's gun under its hand) is drawn where the file
  puts it at rest; it doesn't follow its node through the pose. Following it is a feature for a later release.
  Until then, bind such meshes into the skin offline (CHIMERA does so with `asset-tool bind-skin`).

### Upgrading
- All three games: bump to `v0.2.1` and rebuild the shaders. There is nothing to set.
- Skinned models with vertices blended from several bones change where they were wrong. Where such a vertex's
  weights didn't add up to 255, one or two of them change by a 255th, and the vertex comes back to where its
  bones put it: by up to 2/255 of its instance's distance from the world origin.
- Every other skinned vertex moves only by float rounding: its instance's translation is added in a different
  order. A/B captures show scattered single edge pixels on skinned meshes, more of them further from the
  origin, and nothing visible side by side. CHIMERA, whose skins all add up to 255 already, measured this at
  1920 × 1080: 28 pixels differ near the origin and 318 at 175 units out (8 mechs), with no shape change.
  Static meshes are unchanged.

## [0.2.0] — 2026-11-10

Tyrian3D's last four `tyrian3d` commits, ported to master as opt-in features: with every new field zeroed
a scene looks as it did in 0.1.0. After this release the `tyrian3d` branch is retired and all three games
build from tags on `master`.

It also contains 0.1.1 (a scene into a render target, per-batch reactive mask, `upscale_mode` in the
report; RFC 0006), merged from `master`.

Tested on Windows (Vulkan) with all three games:
- CHIMERA is byte-identical to 0.1.0.
- Be The Bullet Hell builds unchanged from `e95b392` and keeps its look.
- Tyrian3D matches `tyrian3d` @ `89266d2` with the settings below.

macOS (Metal), including the new HBAO metallibs, isn't verified yet. Its check is pending in issue #1 and
didn't hold up this release.

### Added
- **Soft sun shadows** (from `f7c3773`): `BTBHGPUSceneLighting.directional_shadow_filter`
  (`BTBHGPUSceneShadowFilter`). `BTBH_GPU_SCENE_SHADOW_FILTER_TENT` (0) is the filter as before;
  `BTBH_GPU_SCENE_SHADOW_FILTER_SOFT` (1) is percentage-closer soft shadows: a blocker search, a penumbra
  0.035 world units wide per unit of the blockers' height, times `directional_shadow_softness` (at least
  0.75 texel), and 4 to 32 comparison taps against the receiver's own plane. With the soft filter,
  `unlit_enabled` 3 is a plain four-tap lookup for see-through layers that are drawn many times. With the
  tent filter, 3 behaves like 2. As before, unlit batches in the transparent pass with no surface variant
  take the fast unlit pipeline, which has no shadows.
- `btbh_gpu_window_scene_set_directional_shadow_size`: sets the primary directional shadow map's size
  (256–8192 each way; 2048 × 2048 by default), for a light-space region that isn't square.
- **Horizon-based ambient occlusion** (from `beaf727`): `BTBHGPUScenePost.ssao_enabled` 2. It runs at half
  resolution and uses 4 directions of 4 steps. A depth-aware denoise and a depth-aware upsample follow, and
  the result is laid over the opaque scene before the transparent draws.
  - New post fields: `ssao_radius`, `ssao_intensity`, `ssao_power` and `ssao_bias`. A field left at 0 takes
    its default (1, 1, 1, 0.03).
  - `ssao_contact` darkens all the light but the emission.
  - `ssao_debug_view` shows the occlusion alone, in grey.
  - Per-batch `ssao_mode` (`BTBHGPUSceneSSAOMode`: full, receive only, cast only, none).
  - Procedural pixel water never takes it.
  - Its ambient mode subtracts light through the blend, so it needs the floating-point scene colour. On
    devices that fall back to 8-bit colour, only the contact mode and the radiance-cascade mode darken.
  - The SSAO of `ssao_enabled` 1 (with `ao_*` and the SSR in its resolve) is unchanged. With HBAO on,
    screen-space reflections still run through that resolve.
- **Point-light ceiling** (from `89266d2`): `BTBHGPUSceneLighting.point_light_ceiling` (luminance, finite;
  0 means none). The light that point lights add to a surface eases out towards the room the surface has left under
  the ceiling. Dark ground still flashes bright, and pale ground under a stream of shots doesn't burn white.

### Changed
- `PIXEL_WATER`'s mask is smooth (from `96486ab`): it is interpolated between its texels and cut at a half,
  with an edge about a screen pixel soft. Shores no longer run in the game's pixel steps. Only Tyrian3D uses
  the surface.
- The scene shader's samplers changed: the primary directional map is bound again at t8 through a
  comparison sampler, and the omni map moved to t9. Rebuild the shaders together with the C core.
- The tent filter reads the primary map's size from the texture, so it is unchanged at the default 2048.
- New appended fields (`point_light_ceiling`, `directional_shadow_filter`, `ssao_mode`, the `ssao_*` post
  fields) carry reserved padding. Zero-initialise the structs, as before.

### Upgrading
- **Be The Bullet Hell** (from `e95b392`):
  - Bump the submodule to `v0.2.0` and rebuild the shaders.
  - There is nothing to set. The look stays the same, because 0.1.0's fixes only change zeroed fields and the
    log contrast is already in `e95b392`.
  - Text: the font atlas filters linearly since 0.1.0.
    - Text drawn at whole pixels is unchanged.
    - A pixel font drawn at half a pixel (centred labels, outlines) gets a soft fringe.
    - Round text positions and outline offsets to whole pixels to keep it sharp.
  - `build-gpu-game` stages an explicit shader list. Add `production_hbao*.spv` to it before using
    `ssao_enabled` 2.
  - On macOS, FSR 3 falls back to FSR 1.
- **CHIMERA** (from `v0.1.0` or `v0.1.1`): point `renderer.pin` at a `v0.2.0` checkout and rebuild the shaders. There is
  nothing to set.
- **Tyrian3D** (from `tyrian3d` @ `89266d2`):
  - Bump the submodule to `v0.2.0`.
  - In its CMake, change `shaders/gpu_spike` to `shaders/gpu` (the source path and its `-I`).
  - To keep its look, set:
    - `lighting->directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT`;
    - `post->ssao_enabled = 2` instead of 1, keeping its `ssao_*` values and the per-batch `ssao_mode`.
  - `point_light_ceiling`, `set_directional_shadow_size` and `unlit_enabled` 3 keep their names.
  - Two looks from 0.1.0 differ from `tyrian3d` and are retuned in the game rather than kept as options:
    - Bloom: `bloom_knee` and `bloom_radius` are gone. Retune with master's `bloom_intensity`,
      `bloom_threshold` (in exposed units, so the old threshold times the exposure), `bloom_soft_knee` and
      `bloom_scatter`. Master blends its mip levels, where `tyrian3d` added all six, so the intensity is
      about 6.4 times the old one (Tyrian3D: 0.35 became 2.25, with knee 0.2 → soft knee 0.16, radius
      1.2 → scatter 0.75).
    - Radiance cascades (`1917761`): a source is as opaque as it is bright against the light behind it, so
      rays pass the soft edges of additive glows. The light around explosions is slightly brighter.

## [0.1.1] — 2026-11-09

0.1.0 plus three opt-in additions requested by CHIMERA ([RFC 0006](docs/rfc/0006-scene-render-to-target.md)).
C code only: no shader, uniform or G-buffer changed. A host that doesn't call the new function or set the
new field renders exactly as with 0.1.0. Additive, so a patch release under the pre-1.0 rule in
`COORDINATION.md`.

### Added
- **A scene into a render target, apart from the window's frame** (`btbh_gpu_window_scene_render_to_target`,
  marker `BTBH_GPU_SCENE_HAS_RENDER_TO_TARGET`). It is meant for a picture inside the frame, such as a unit
  portrait. It takes the arguments of `btbh_gpu_window_scene_present_instances_with_visibility`, plus a render
  target of the window (`btbh_gpu_window_render_target_create`, any size).
  - The scene renders at its own render size. When it is smaller than the target, it is enlarged with
    FSR 1 or Lanczos (as `upscale_mode` asks). At the target's size or bigger it is scaled bilinearly without
    sharpening, so a render twice the target's size is halved exactly.
  - It runs on a second scene runtime the window keeps for these scenes. That runtime has its own targets,
    shadow maps and pipelines, so the frame's targets keep their size.
  - It is never temporal: FSR 3 runs as FSR 1 and `post`'s `temporal_*` fields are ignored. The window's
    FSR 3 history, previous view-projection, bone palettes, retained shadow maps and radiance-cascade history
    are neither read nor written. The next frame reprojects as if the portrait had not been drawn. Each call
    also starts afresh itself: its shadow maps are redrawn whatever the shadow update periods, and it keeps no
    cascade history from the last portrait.
  - Call it before the frame's scene present or after its canvas present. While a scene waits for its
    canvas, it is refused and the waiting frame is kept.
- **Per-batch reactive mask** (`BTBHGPUSceneGeometryBatch.reactive_mode`). `BTBH_GPU_SCENE_REACTIVE_NONE`
  keeps a transparent batch out of FSR 3's reactive mask, so it is accumulated like the opaque scene. This
  suits ground detail layers drawn over their base, which made the whole ground "reactive". The default
  (`BTBH_GPU_SCENE_REACTIVE_SCALED`, 0) is as before: alpha times `temporal_reactive_scale`.
- **What upscaling ran** (`BTBHGPUSceneReport.upscale_mode`). It is `post->upscale_mode`, or
  `BTBH_GPU_SCENE_UPSCALE_FSR1` where FSR 3 was asked for and is unavailable (the device, a failed encode, or a
  scene rendered to a target). Before, a fallback was only a log line.

### Notes
- The first scene rendered to a target creates its runtime: pipelines (a one-time hitch of about 10–20 ms
  CPU in the smoke) and, with shadows, its own shadow maps (about 21 MB with the directional and spot maps).
- `BTBH_GPU_COST_LOG`: a scene rendered to a target is no frame of its own. It counts in the frame it is
  drawn for, and it doesn't split the GPU timing.
- Known, unchanged: with `temporal_reactive_scale` 0, transparent batches leave the shading's ambient term in
  the reactive mask. The shader writes the mask only for a positive scale. `REACTIVE_NONE` does not have this
  problem.
- Not in this release: motion vectors for meshes updated in place (cloth, decals). The vertex shader would
  need each vertex's previous position, which is a vertex-layout change (RFC 0006, open questions).
- Merged into `release/v0.2.0` (the v0.2.0 candidate) on 2026-11-10.

## [0.1.0] — 2026-11-01 (first tagged release)

The first version under semver. The public C header `include/btbh_gpu/btbh_gpu.h` is the contract:
anything it declares is covered by semver from here on; the Swift package (`BTBHRenderer`,
`BTBHRendererGPU`) wraps it. This is what the SDL3 GPU (SDL_GPU) renderer offers today.

### Device, window, input and gamepad
- Device creation with capability validation (`btbh_gpu_device_create`, `btbh_gpu_validate_capabilities`, `BTBH_GPU_REQUIRED_FEATURES`).
- Windows with VSync/immediate/mailbox present modes, resize, minimize/restore; resizable windows open at a share of the display, centred, and keep running while minimized.
- Frame loop: `btbh_gpu_window_begin_frame`, `btbh_gpu_window_poll_events`, `btbh_gpu_window_present_clear`.
- Keyboard and mouse queries (`btbh_gpu_window_key_down/_pressed`, `btbh_gpu_window_mouse_button_*`), cursor visibility and warping, clipboard text.
- Gamepad snapshots and rumble (`btbh_gpu_window_gamepad_snapshot`, `btbh_gpu_window_gamepad_rumble` via `SDL_RumbleGamepad`).
- Native open/save file dialogs (`btbh_gpu_window_show_file_dialog`).
- Asynchronous GPU frame telemetry and per-pass CPU timings in `BTBHGPUSceneReport`; opt-in GPU cost log (GPU time and triangles per pass, per model).

### Textures and fonts
- Texture loading with nearest/linear/trilinear filtering, clamp/repeat/mirror wrap and sRGB/linear colour space (`btbh_gpu_window_texture_load_ex`).
- Off-screen render targets (`btbh_gpu_window_render_target_create`).
- TrueType font atlases rasterized on the GPU path, with glyph metrics (`btbh_gpu_window_font_load`, `btbh_gpu_font_glyph`, `btbh_gpu_font_atlas`).

### Models, materials, skinning and animation
- glTF model loading (cgltf) with relative material textures; Assimp import on Windows and Linux (`btbh_gpu_window_model_load_ex`).
- Model introspection: material slots, material info, mesh info, positions and indices (`btbh_gpu_model_material_info`, `btbh_gpu_model_mesh_copy_*`).
- PBR materials: albedo, normal, ORM and emission textures and factors; per-batch material overrides and patches.
- Per-batch blend (alpha/additive/multiplied/premultiplied), billboard, cull, depth-compare, stencil and alpha-cutoff state.
- Materials can stay out of the shadow maps; model patches can fade a model and pick their depth test.
- GPU skinning with animation libraries and poses (`btbh_gpu_animation_library_load`, `btbh_gpu_animation_pose_create`, `btbh_gpu_animation_pose_set_samples`).
- Geometry arena: model primitives share a few vertex and index buffers.

### Custom meshes and instancing
- Custom meshes, created and updated at runtime (`btbh_gpu_window_custom_mesh_create`, `btbh_gpu_custom_mesh_update`).
- Instance buffers and transform streams (`btbh_gpu_window_instance_buffer_create`, `btbh_gpu_pack_transform_stream_instances`).
- Persistent instance ranges, lazily uploaded, with adjacent persistent batches consolidated.
- LOD: persistent ranges small on screen draw a simplified model.
- Frustum and camera-ray queries; authored cluster culling for spot shadows.

### Scene lighting and shadows
- Direct PBR shading with ambient, procedural sky/ground/sun environment and SH irradiance (`BTBHGPUSceneLighting`).
- Primary and secondary directional lights with soft shadows; the primary shadow can cover a sphere around the camera target.
- Spot light with shadow, or an omni (cube) shadow (`spot_shadow_is_omni`); a near-occluder shadow share (`spot_occluder_shadow_strength/_reach`).
- Street lamps: up to `BTBH_GPU_SCENE_MAX_LAMPS` (40) per-pixel point lights per scene.
- Cloud shadows on the sun (`cloud_*`), surface wetness (`surface_wetness`), rain ripples (`rain`) and lit night windows (`window_glow`).
- Shadow-pass specialization and budgeting; scenes without shadows skip the shadow resources entirely.

### Surfaces
- Surface variants (`BTBHGPUSceneSurfaceVariant`): glitter (static and animated), water, dissolve, shatter, soft particle, rim light.
- Procedural surface detail (`detail_parameters`): ground, grass, facade, paving, glass and lamp-lens patterns with albedo variation and bump.
- Water with world-space waves; foam only on the highest crests.
- Render-only world curvature (`world_curvature`): small-planet and hyperbolic looks.
- Screen-space refraction (`BTBH_GPU_SCENE_SURFACE_REFRACT` = 10, `BTBH_GPU_SCENE_HAS_REFRACTION`): batches that show the scene
  behind them through a flowing displacement with dispersion, chromatic lines and a normal push for shockwaves, in a pass
  of their own after the transparent one; frames without one pay nothing (RFC 0005, requested by CHIMERA).

### Radiance cascades (global illumination)
- Holographic radiance cascades (`BTBHGPUSceneRadianceCascades`) with low/high/auto tiers, typed emitters (disk, rectangle, segment) and debug views.
- Status and per-pass telemetry, with a fallback reason when RC turns itself off (`BTBHGPUSceneRadianceCascadesStatus`).

### Post chain (`BTBHGPUScenePost`)
- SSAO (radius, intensity, contact strength, direct share) and screen-space reflections (`ssr_*`), resolved before effects.
- HDR composite: distance fog with world-edge fade, soft-threshold bloom, vignette.
- Tone mapping (Reinhard, PBR Neutral, ACES), exposure, log-space contrast, saturation, 3D LUT grading.
- Contrast-adaptive sharpening (CAS) and tilt-shift.
- Anti-aliasing: SMAA (medium/high) or FXAA.
- Upscaling: linear, Lanczos, FSR 1 (EASU + RCAS), FSR 3.1 temporal (`BTBH_GPU_SCENE_UPSCALE_FSR3`, with motion vectors, reactive mask and texture LOD bias; falls back to FSR 1).
- Horizontal mirror (`mirror_horizontal`).

### Canvas / 2D
- Canvas2D batches (`BTBHGPUCanvasPass`) with alpha/additive/multiplied/premultiplied blend modes, presented with the scene in one frame (`btbh_gpu_window_canvas_present`).

### Readback and capture
- Presented-frame readback (`btbh_gpu_window_request_presented_frame_readback`, `btbh_gpu_window_readback_presented_frame`); PNGs are written opaque (`btbh_gpu_write_png_rgba8`).
- Scenes render into sub-rectangles; a finished scene can be copied or captured aside (`btbh_gpu_window_copy_pending_scene_texture`, `btbh_gpu_window_capture_pending_scene_texture`).

### Platforms and build
- Windows and Linux on Vulkan (SPIR-V); macOS on Metal (metallib). There is no Direct3D backend.
- HLSL shaders in `shaders/gpu`, compiled by SDL_shadercross; pinned SDL3, SDL_shadercross and Assimp in `external/`.
- SwiftPM package (`Package.swift`, `Sources/`) and CMake; `BTBH_RENDERER_BUILD_ROOT` overrides the native build directory; native tests are opt-in (`BTBH_BUILD_GPU_NATIVE_TESTS`).

### From the tyrian3d branch (merged for v0.1.0)

The branch up to `92b3b35`. Its later commits (`96486ab`, `f7c3773`, `beaf727`, `89266d2`: smooth pixel-water
mask, PCSS sun shadows, HBAO SSAO, point-light ceiling) are planned for v0.2.0 as opt-in features.

- Raw RGBA8 textures from memory, region updates for streaming, and access to the SDL window (`btbh_gpu_window_texture_create_rgba8_ex`, `btbh_gpu_texture_update_rgba8`, `btbh_gpu_window_sdl_window`).
- Unlit surfaces that receive the primary directional shadow (`unlit_enabled = 2`); public per-batch shadow visibility (`btbh_gpu_window_scene_present_instances_with_visibility`).
- Glints surface for water drawn in textures (`BTBH_GPU_SCENE_SURFACE_GLINTS`).
- Small point lights without shadows for flashes, up to 32 (`point_light_count`, `point_lights`).
- Relief from albedo brightness for unlit surfaces under point lights (negative `normal_scale`).
- Procedural pixel water surface (`BTBH_GPU_SCENE_SURFACE_PIXEL_WATER`).
- Radiance cascades for pixel art: unlit receivers (`rc_receiver`) and an additive mode (`additive`).
- Dark scenes: unlit surfaces darkened, lit by the spot light, brightest pixels glowing (`unlit_darkness`, `unlit_glow_threshold`).
- Font atlases filtered linearly (text at any size).
- Mip caps: `generate_mipmaps` n > 1 limits a texture to at most n levels, for atlases whose cells would bleed.

### Changed for consumers of tyrian3d
- Surface variants renumbered: `GLINTS` 6 → 8, `PIXEL_WATER` 7 → 9 (master already had `SOFT_PARTICLE` = 6, `RIM` = 7); `BTBH_GPU_SCENE_SURFACE_COUNT` = 10.
- The tyrian3d bloom (`bloom_knee`, `bloom_radius` and its own bloom down/up/composite shaders) was dropped in favour of master's HDR-composite bloom: `bloom_enabled`, `bloom_intensity`, `bloom_threshold` (in exposed units), `bloom_soft_knee` (0..1), `bloom_scatter` (0..1).
- Only the primary directional shadow map is 2048; the secondary stays 512 (master's split), instead of tyrian3d's global 2048.
- Font atlases are now linear for all consumers.

### Fixed for zero-initialised hosts
- `BTBHGPUScenePost`'s vignette fields are only validated when `vignette_enabled` is set; before, a zeroed struct
  failed every scene present (`vignette_smoothness` had to be positive). Found by Tyrian3D on the Mac.
- `BTBHGPUScenePost.ao_radius` no longer has to be positive: zero (a host that never set the AO controls) keeps
  the previous fixed AO values (radius 1, intensity 0.4, contact 0.75, direct share 0.2). Before, every scene
  present from a zeroed `BTBHGPUScenePost` failed validation.

### Notes for every consumer
- **Changed look for hosts from before 2026-10-16** (added after the release): `contrast` scales in log space around
  mid grey 0.18 since `0722f5f`, so black stays black and darks no longer clip. With `contrast` above 1, darks and
  mid-tones come out lighter than with the old linear curve around 0.5 (CHIMERA's estuary at 1.12: shaded ground and
  the abyss). CHIMERA kept the new look. A switch back (`contrast_mode`) exists on branch `fix/contrast-mode` and
  ships only if a game asks for it.
- `BTBH_GPU_PHASE2_REQUIRED_FEATURES` is now `BTBH_GPU_REQUIRED_FEATURES`; the old name stays as a deprecated alias.
- FSR 3 is not available on Metal yet: six of its compute passes produce MSL whose bindings collide with SDL_GPU's
  Metal convention, so they are not built as metallibs and `BTBH_GPU_SCENE_UPSCALE_FSR3` falls back to FSR 1 on macOS
  (with a log line). Windows and Linux are unchanged. A proper binding fix is planned for v0.2.0.
- macOS builds no longer need `CMAKE_OSX_DEPLOYMENT_TARGET` to link SDL_shadercross, and `tools/check.sh` uses Unix
  Makefiles when Ninja is not installed.
- Hosts that zero-initialise the scene structs get every feature added since their last update switched off.
- The scene shader's uniform block grew (street lamps, clouds, point lights): rebuild the shaders together with
  the C core; mixing shader and C versions is not supported.

## History before v0.1.0

### 2025-02 – 2026-07: r3d upstream (Bigfoot71 and contributors)
- 2025-02: r3d starts as a raylib OpenGL deferred renderer: IBL, bloom, SSAO, soft shadows (dir/spot/omni), FXAA, instancing, forward pass, billboards, particles.
- 2025-03 – 04: PCSS shadows, AgX tonemapping, animated sprites, physically based bloom.
- 2025-07 – 08: GPU skinning and model animations, depth of field, fog, SSR, sprite shadows.
- 2025-11 – 12: decals, primitive instancing, complete SSR and skinning, draw-call grouping, SSIL, à-trous SSAO denoiser.
- 2026-01 – 03: procedural skyboxes, reflection probes, SMAA, custom instance buffers, animation state trees.
- 2026-04 – 07: custom instance attribute layouts, volumetric fog, handle pools, temp allocator.

### 2026-07: the fork and the SDL_GPU renderer
- 07-18: fork design for Be The Bullet Hell; package foundation, POD types and generational handles.
- 07-19 – 07-24: backend-neutral renderer seams: math, platform lifecycle, mesh/model streams, material descriptors, animation tree graphs, presentation viewport.
- 07-26: SDL_GPU vertical spike, GPU resource lifecycle, Phase 2 deterministic scene runtime with shadow maps (Windows gate closed).
- 07-27: production package: textures, glTF models and animations, Assimp on Windows, instancing, custom meshes, GPU skinning, font atlases, Canvas2D, frame capture/readback.
- 07-28: persistent instance buffers, PBR material channels, file dialogs, direct PBR, procedural IBL, directional shadows.
- 07-29 – 07-31: Windows Vulkan visual parity (SSAO, SMAA), FXAA, shadow specialization and budgets, pass profiling; Vulkan gameplay migration finalized.

### 2026-08 – 09: Metal and radiance cascades
- 08-02: production Metal renderer parity on macOS (adds Lanczos upscale, CAS, tilt-shift and LUT stages).
- 09-01: production radiance cascades renderer (classic and holographic).
- 09-03 – 09-05: lighting polish, omni shadows in the RC path, Metal RC stabilized, faster debug asset imports.

### 2026-10: one renderer, then features
- 10-01: r3d/OpenGL renderer, GPU spikes and classic radiance cascades removed; holographic RC kept, `shaders/gpu_spike` became `shaders/gpu` (~81k lines deleted).
- 10-02 – 10-03: horizontal mirror; HDR composite (fog, bloom, vignette); procedural surface detail; shadow-excluded materials.
- 10-05: softer shadows, window sizing, sub-rectangle scenes, soft particles, world-space water waves, continuous shatter collapse.
- 10-07: paving detail and the spot light's near-occluder shadow share.
- 10-10: Linux build and run (Vulkan, X11/Wayland); LOD for small persistent ranges.
- 10-13 – 10-14: FSR 1, rim-light surface variant, FSR 3.1 temporal upscaling with motion vectors.
- 10-15 – 10-18: world curvature, wetness, omni street lamps (32, then 40), GPU cost log, glass and lamp-lens detail, cloud shadows, SSR and tunable AO, geometry arena, rain ripples, gamepad rumble.
- 10-19 – 10-22: opaque presented-frame PNGs; water foam on the highest crests (HEAD `e95b392`).
- 10: tyrian3d branch (raw textures, pixel-art lighting, glints, pixel water) merged for v0.1.0.
