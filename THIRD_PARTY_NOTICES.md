# Third-party notices

Code in this repository that is ported from other projects, with each project's licence. The submodules under
`external/` carry their own licences in their own folders.

## rustlab's SFX Lab (effect volumes)

The effect volumes' shaders are ported by hand from WGSL to HLSL:

- `shaders/gpu/sfx/sfx_common.hlsli`, from `sfxlab/src/common.wgsl` and `sfxlab/src/light.wgsl`;
- `shaders/gpu/sfx/sfx_inferno.hlsli`, from `sfxlab/effects/inferno/effect.wgsl`;
- `shaders/gpu/sfx/sfx_stone_eruption.hlsli`, from `sfxlab/effects/stone-eruption/effect.wgsl`;
- `shaders/gpu/sfx/sfx_waterspout.hlsli`, from `sfxlab/effects/waterspout/effect.wgsl`;
- `shaders/gpu/sfx/sfx_slime_splash.hlsli`, from `sfxlab/effects/slime-splash/effect.wgsl`.

The noise lattice (`btbh_gpu_effect_volume_noise_bytes` in `src/gpu/btbh_gpu_effect_volume.h`) reproduces the one
built in `sfxlab/src/render.rs`.

Source: <https://github.com/octopus7/rustlab>

```text
MIT License

Copyright (c) 2026 octopus7

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
