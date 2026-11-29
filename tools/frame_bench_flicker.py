r"""RFC 0021 phase 2: the sparkle under motion, from the frame bench's dump sequences.

    python tools/frame_bench_flicker.py <dir> [names...]

The dir holds w<n>_f<kk>_<mode>.png (BTBH_FRAME_BENCH_DUMP_SEQ). Window 0 is the scene without SSR, window 1 the
full-resolution reflections (the reference), window 2 phase 1's half resolution, windows 3.. other variants. Per
window i >= 1 the reflection term R_i(t) = L_i(t) - L_0(t) (luma, 0-255 levels): what the reflections add, the scene's
own motion (the kaiju's cubes, the moving light, the pan, the rain's rings on the ground) cancelled. Over the
reflecting pixels (the time mean of |R_1| or |R_2| above 3 levels):

- d2: the temporal second difference R(t) - (R(t-1) + R(t+1)) / 2, which smooth motion keeps small and flicker
  doesn't: its mean, and the share of (pixel, frame) samples above 8 levels ("sparkle").
- blocks: the same on the mean of R over 8 x 8 output pixel blocks (a block flickers when a blob comes and goes):
  its mean and the share above 2 levels.
- look: per frame, R against the full-resolution R in 6 x 6 blocks (mean error, levels), and the energy (sum of R over
  sum of R_1).
- ff8: the plain frame-to-frame |L(t) - L(t-1)| > 8 share over the reflecting pixels (RFC 0021's still-camera measure).
"""
import glob
import os
import re
import sys

import numpy as np
from PIL import Image

LUMA = np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)


def load(path):
    return np.asarray(Image.open(path).convert('RGB')).astype(np.float32) @ LUMA


def blocks(x, k):
    h, w = x.shape[-2] // k * k, x.shape[-1] // k * k
    y = x[..., :h, :w]
    return y.reshape(y.shape[:-2] + (h // k, k, w // k, k)).mean(axis=(-3, -1))


def main():
    folder = sys.argv[1]
    names = sys.argv[2:]
    windows = {}
    for f in sorted(glob.glob(os.path.join(folder, 'w*_f*_*.png'))):
        m = re.match(r'w(\d+)_f(\d+)_', os.path.basename(f))
        windows.setdefault(int(m.group(1)), {})[int(m.group(2))] = f
    ids = sorted(windows)
    frames = sorted(windows[ids[0]])

    def stack(i):
        return np.stack([load(windows[i][t]) for t in frames])

    base = stack(ids[0])
    reference = stack(1) - base
    mask = np.abs(reference).mean(axis=0) > 3
    if 2 in windows:
        mask |= np.abs(stack(2) - base).mean(axis=0) > 3
    H, W = mask.shape
    print(f'{os.path.basename(folder)}: {len(frames)} frames, {W}x{H}, reflecting {100 * mask.mean():.1f} %')
    bmask = blocks(mask.astype(np.float32), 8) > 0.5
    b6mask = blocks(mask.astype(np.float32), 6) > 0.5
    ref6 = blocks(reference, 6)
    print(f'{"window":30s} {"d2 mean":>8s} {"d2>8 %":>7s} {"blk d2":>7s} {"blk>2 %":>8s} {"look 6x6":>9s} '
          f'{"energy":>7s} {"ff>8 %":>7s}')
    for i in ids[1:]:
        full = reference + base if i == 1 else stack(i)
        r = full - base
        d2 = np.abs(r[1:-1] - 0.5 * (r[:-2] + r[2:]))[:, mask]
        b = blocks(r, 8)
        bd2 = np.abs(b[1:-1] - 0.5 * (b[:-2] + b[2:]))[:, bmask]
        ff = np.abs(full[1:] - full[:-1])[:, mask]
        e6 = np.abs(blocks(r, 6) - ref6)[:, b6mask]
        energy = r[:, mask].sum() / max(reference[:, mask].sum(), 1e-6)
        name = names[i - 1] if i - 1 < len(names) else f'w{i}'
        print(f'{name:30s} {d2.mean():8.3f} {100 * (d2 > 8).mean():7.3f} {bd2.mean():7.3f} {100 * (bd2 > 2).mean():8.3f} '
              f'{e6.mean():9.2f} {energy:7.3f} {100 * (ff > 8).mean():7.3f}', flush=True)
        del full, r, d2, b, bd2, ff, e6


if __name__ == '__main__':
    main()
