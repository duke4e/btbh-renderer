# HDR on the Steam Machine: the test v2 deploys and the owner runs (RFC 0017)

For Be The Bullet Hell v2's session and the owner.

- **The first run** (0.17.0's HDR output, RFC 0017 phase 1, through Proton and gamescope to an LG OLED) found white "too
  bright" and everything else "muted". The renderer's diagnosis traced the first to the highlight curve lifting v2's
  diffuse whites toward a 1499-nit peak that isn't real (gamescope's fallback for an EDID with no peak; the TV is told
  799), and the second mostly to things outside the renderer (paper white against a brighter SDR mode, adaptation, the
  TV's SDR gamut stretch, possibly its dimming), with lifted highlights looking pastel.
- **0.21.0 (RFC 0017 phase 2)** answers with v2's decisions: highlight controls per window (knee, shoulder and
  saturation, in heat units), a default shoulder twice as wide, the automatic peak capped (gamescope's 1499 under Wine
  as 800, elsewhere at most 1000), and "Match SDR" as peak = paper.
- **The next run** below is the diagnosis's capture procedure: it measures what the first run could only describe, so
  that v2's defaults (paper white, peak, knee, saturation) come from the owner's TV. The first run's steps follow at
  the end, for reference.

v2 deploys each step with its `tools/deploy_machine.py` (the devkit protocol, `gamescopectl` screenshots, environment
variables per deploy). The owner launches the game and looks at the TV. Everything comes back through v2 as files.

## What to send back, every step

- **v2's own log.** v2 writes the renderer's HDR line into it: `btbh_gpu_window_hdr_describe` at start-up and whenever
  a poll's snapshot has `hdr_changed`, and (for this run) after every settings change. This is the copy that counts.
  Record the environment switches of each launch beside it.
- **Proton's log.** `PROTON_LOG=1` writes `steam-<appid>.log` in the home directory. It holds the gamescope layer's
  line `hdr formats exposed to client: true/false`, and should also hold the renderer's own lines (`BTBH_GPU_HDR ...`,
  printed with `BTBH_GPU_HDR_LOG=1` through SDL_Log to stderr).
- **Screenshots** with `gamescopectl screenshot`: send whatever file it writes (an HDR output gives an AVIF).
- **Photos** where a step asks (a phone on a tripod, exposure locked).
- **The owner's notes:** what the TV showed, in a sentence or two per scene.

## The renderer's line

One line per event; the fields are always in this order:

```
BTBH_GPU_HDR event=set serial=4 cause=host overrides=none gpu=vulkan wine=1 simulate=off display=1 'SSCR2' os_hdr=1
sdr_white=1.000 (80 nits) headroom=18.738 peak_reported=1499 supported=SDR,SDR_LINEAR,HDR_EXTENDED_LINEAR,HDR10_ST2084
available=1 mode=auto composition=HDR10_ST2084 swapchain=RGB10A2_UNORM colorspace=HDR10_ST2084 frame=RGBA16_FLOAT
target=BGRA8_UNORM paper=203 peak=800 peak_source=wine_fallback P=3.94 knee=0.800 tau=6.400 hsat=0.00 metadata=0 (SDL
3.4.2 has no call) fallback=none switch_ms=12.0
```

(Wrapped here; one line in the log. The values are an example.)

| Field | What to look at |
| --- | --- |
| `event` | `claim` (window start), `set` (the game changed the setting), `switch` (Auto followed the OS or display), `os` / `display` (SDL reported a change), `recheck` / `state` (what SDL reports changed with no event), `lost` (the swapchain lost HDR, or 3 presents in a row found no image; the game went to SDR), `encode` (the HDR encode can't be made; SDR). `lost` and `encode` print even without `BTBH_GPU_HDR_LOG=1` |
| `cause`, `overrides` | who made the change (`host`, `system`, `fallback`, `recheck`); the debug switches in force (`mode`, `nits`, `simulate`, and since 0.21.0 `tone` for `BTBH_GPU_HDR_KNEE` or `_SHOULDER`) |
| `wine` | 1 on the Machine |
| `os_hdr`, `sdr_white`, `headroom`, `peak_reported` | what SDL reports. Under Proton these depend on `DXVK_HDR`; `sdr_white` 1.000 (80 nits) is Wine's placeholder, not gamescope's SDR level |
| `supported` | the compositions the swapchain offers. On the Machine with HDR on and the game fullscreen it should list `HDR10_ST2084` and `HDR_EXTENDED_LINEAR` |
| `available` | 1 when HDR can be shown |
| `mode`, `composition`, `swapchain`, `colorspace` | what the game asked for and what is in use. HDR on: `HDR10_ST2084`, `RGB10A2_UNORM`, `HDR10_ST2084` |
| `paper`, `peak`, `P` | the nits in use and their ratio |
| `peak_source` | since 0.21.0: `setting` (the game's or `BTBH_GPU_HDR_NITS`), `reported` (the display's, at most 1000), `default` (none reported: 1000), `wine_fallback` (a reported 1499 under Wine is gamescope's fallback: 800). With `wine_fallback` the TV's EDID gave no peak: show it as "not reported" |
| `knee`, `tau`, `hsat` | since 0.21.0: the highlight knee and shoulder in use, in heat units (the exposed largest channel, the bloom threshold's units), and the highlight saturation. A knee from the tone mapper (and a default shoulder, 8 times it) reads `auto` until the game's first scene present, then the tone mapper's value |
| `metadata` | 0: SDL 3.4.2 can't send HDR metadata; the TV gets gamescope's own values (799 here) |
| `fallback`, `reason` | why HDR is off when it was asked for |

## Before the first step (owner)

1. Game Mode (not Desktop Mode).
2. Steam button, Settings, Display: **HDR on**. The TV in its HDR/game mode.
3. The game fullscreen, with v2's HDR option available (HDR was on at start-up: gamescope offers HDR only to a surface
   made while it was on).

## The next run (0.21.0): the capture procedure

Each step: what v2 deploys, what the owner does and looks for, what comes back. Every launch keeps
`BTBH_GPU_HDR_LOG=1` and `PROTON_LOG=1`. "v2's settings" are its HDR options as wired to `btbh_gpu_window_set_hdr`
(paper white, peak, Highlights, Match SDR, and highlight saturation if v2 wires `highlight_saturation`); where v2's
build lacks one, the environment switch in brackets does the same for the test.

### 0. Record the setup

- **The TV:** model and firmware (the line's display name, `SSCR2`, doesn't identify it: read the TV's About page).
- **For both the HDR and the SDR picture modes:** picture mode, OLED Pixel Brightness, Peak Brightness, Dynamic Tone
  Mapping (DTM: Off, HGIG or On), Color Gamut and Gamma.
- **SteamOS:** its version, and Steam's SDR brightness slider (Settings, Display).
- **gamescope, read only:**
  - `xprop -root GAMESCOPE_SDR_ON_HDR_CONTENT_BRIGHTNESS GAMESCOPE_HDR_INPUT_GAIN GAMESCOPE_COLOR_SDR_GAMUT_WIDENESS
    GAMESCOPE_DISPLAY_HDR_ENABLED`;
  - gamescope's log line `[edid] Patching HDR static metadata` (with the values it patched);
  - `edid-decode` of `/sys/class/drm/card*-HDMI-A-*/edid`: does the HDR static metadata block carry luminance values?
    (If it does, the reported peak isn't 1499 and `peak_source` reads `reported`.)
- **Send back:** all of the above as text.

### 1. The renderer's mid-tones in one TV mode

- **Deploy:** SteamOS HDR on. Launch A: v2's HDR off. Launch B: v2's HDR on, Match SDR (peak = paper; highlight
  saturation 0) with paper white at gamescope's SDR level from step 0 (`BTBH_GPU_HDR=auto`,
  `BTBH_GPU_HDR_NITS=<level>,<level>`).
- **Owner:** the same scene in both. They should look identical, the SDR gamut wideness aside: that proves the
  renderer's path end to end (P = 1 gives exactly the SDR picture at paper white).
- **Send back:** the lines (B: `P=1.00 hsat=0.00`), a `gamescopectl` capture of each, and whether they matched.

### 2. Paper white

- **Deploy:** launches with the TV in SDR mode (SteamOS HDR off, v2's HDR off), then HDR at P = 1 (Match SDR) with
  paper white 203, 250, 300 and 400 (`BTBH_GPU_HDR_NITS=203,203`, `=250,250`, `=300,300`, `=400,400`).
- **Owner:** the same scene each time against the SDR mode's memory or photos; which paper white matches the TV's
  SDR mode.
- **Send back:** the match. It gives the TV's SDR white and v2's default paper white.

### 3. Highlights

- **Deploy:** at the matched paper white `p`, in turn (`BTBH_GPU_HDR_NITS=<p>,<peak>`):
  1. peak 2, 3 and 4 times paper white;
  2. peak 800, then 1499;
  3. peak 800 with the knee at heat 1.6 (v2's bloom threshold; `highlight_knee` 1.6, or `BTBH_GPU_HDR_KNEE=0.9446`
     for PBR Neutral) and at heat 2.0 (`BTBH_GPU_HDR_KNEE=0.9600`);
  4. new in 0.21.0, at the best of 3: the default shoulder (8 times the knee) against phase 1's
     (`BTBH_GPU_HDR_SHOULDER=4`); then highlight saturation 0, 0.5 and 1 (v2's `highlight_saturation`, or
     `BTBH_GPU_HDR_HSAT=0`, `=0.5`, `=1`).
- **Owner:** each time, rate "white too bright" (1-5) and say where highlights stop getting brighter; for the
  saturation steps, whether fire, neon and beams look coloured or pastel, and whether their cores still go white.
- **Send back:** the ratings and notes with each launch's line (`peak`, `P`, `knee`, `tau`, `hsat`).

### 4. Dimming (ABL) and the TV's tone mapping

- **Deploy:** a paused frame with a mid-grey UI panel (v2's pause menu), at P = 1, 3 and 1499 / paper (peak 1499 must
  be set explicitly now: the automatic peak gives 800 under gamescope).
- **Owner:** photograph the panel with a phone on a tripod, exposure and white balance locked, at each P. Repeat with
  DTM Off, HGIG and On.
- **Send back:** the photos, named by P and DTM. If the panel darkens as P rises, the TV is dimming mid-tones.

### 5. The TV's SDR gamut

- **Deploy:** SteamOS HDR off, v2's HDR off.
- **Owner:** the TV in SDR mode, Color Gamut on its current setting, then on Auto Detect: does the SDR picture lose
  saturation with Auto Detect (the HDR picture's accurate colour)?
- **Send back:** the notes, and photos if possible.

### 6. Frame data

- **Deploy:** v2's dev hotkey that dumps the RGBA16F read-back (`btbh_gpu_window_readback_presented_frame_rgba16f`).
- **Owner:** press it in two or three typical scenes (a night street, daylight, a fight).
- **v2 computes and sends back:**
  - the histogram of `v^2.2` (the share of pixels above 1, 2 and 4 times paper white) and the frame average in nits;
  - with `BTBH_GPU_HDR_DEBUG=heat`, the heat histogram (the share above 0.8, 1.6 and 4), without the UI;
  - `gamescopectl` captures of the same frames.

### 7. Logs

- v2's `hdr_describe` lines with the environment switches of each launch; Proton's `hdr formats exposed` line; with a
  1499 report, the renderer's one-time line `BTBH_GPU_HDR peak: the display reports 1499 nits under Wine ...` and
  `peak_source=wine_fallback`.

## The renderer's switches used here

| Switch | Effect |
| --- | --- |
| `BTBH_GPU_HDR_LOG=1` | The `BTBH_GPU_HDR` line at the window's start and at every change |
| `BTBH_GPU_HDR=off\|auto\|force\|hdr10\|scrgb` | Overrides the game's HDR setting (`hdr10` and `scrgb` force that composition) |
| `BTBH_GPU_HDR_NITS=<paper>,<peak>` | Overrides the nits (peak = paper: Match SDR) |
| `BTBH_GPU_HDR_KNEE=<k>`, `BTBH_GPU_HDR_SHOULDER=<scale>` | The highlight curve's knee as the tone mapper's curve output (0.76 is PBR Neutral's default, 0.80 heat; 0.9446 is heat 1.6, 0.9600 heat 2.0) and the shoulder as a multiple of the knee (8 by default since 0.21.0, 4 before). They win over the game's highlight controls (`overrides=tone`) |
| `BTBH_GPU_HDR_HSAT=<s>` | Since 0.21.0: the highlight saturation, 0..1, over the game's (`overrides=tone`); for step 3 when v2 hasn't wired `highlight_saturation` |
| `BTBH_GPU_HDR_DEBUG=heat` | The output pass writes the scene's heat into the frame's alpha (for step 6's histogram) |
| `BTBH_GPU_COST_LOG=1` | The GPU cost log |

Players need none of them, and none of Proton's: no `DXVK_HDR`, no `PROTON_ENABLE_WAYLAND`, no `PROTON_USE_WINED3D`, no
`DISABLE_GAMESCOPE_WSI`, no `ENABLE_HDR_WSI`.

## The first run's steps (0.17.0), for reference

1. **The facts:** the build with `BTBH_GPU_HDR_LOG=1`, `PROTON_LOG=1`, v2's HDR off; the claim line (`wine=1`,
   `supported` with `HDR10_ST2084` and `HDR_EXTENDED_LINEAR`) and the Proton log's gamescope lines. If `supported`
   lacks the HDR compositions, stop and check fullscreen and SteamOS's HDR.
2. **Does Game Mode set `DXVK_HDR`?** As 1 plus `DXVK_HDR=1`: compare `os_hdr`, `headroom`, `peak_reported`.
3. **HDR on:** `BTBH_GPU_HDR=auto` (or v2's option); the TV's HDR badge, the UI as bright as in SDR, lamps and neon
   brighter, the dark parts the same, no banding; the lines and `gamescopectl` captures.
4. **Paper white and peak:** `BTBH_GPU_HDR_NITS=203,1000`, `150,1000`, `250,1000`, `203,600`, `203,1500`; which paper
   white matches the overlay's white, where highlights stop getting brighter.
5. **The game's own toggle:** HDR off and on three times in v2's options; the `set` lines with `switch_ms`.
6. **SteamOS's toggle while the game runs:** every line (`os`, `lost`, `switch`, `fallback`); whether HDR came back
   without a restart (if not, the surface re-make flag, RFC 0017 question 11).
7. **Pause and screenshots:** the paused highlights against the dimmed backdrop; `gamescopectl` captures.
8. **SDR fallback:** SteamOS HDR off before launching: `available=0`, `fallback=unsupported`.
9. **Cost:** `BTBH_GPU_COST_LOG=1` at v2's 4K preset, HDR on and `BTBH_GPU_HDR=off`; the `post` and `ui` groups and
   the frame time.
10. **The Deck OLED (optional):** as 3 on the Deck's panel.
