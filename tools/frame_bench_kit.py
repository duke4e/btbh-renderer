r"""Summarises btbh_gpu_frame_bench's CPU mode for the kit windows (Tests/btbh_gpu_frame_bench.c, 0.19.0's bench; RFC 0011
phase 2's submit-cost measurement).

    python tools/frame_bench_kit.py [--skip 2] [--pairs A:B ...] log [log ...]

The logs come from BTBH_FRAME_BENCH_CPU=1 (with BTBH_FRAME_BENCH_SUBMIT=1 for the canvas, submit and gpu fields).
Per log and window (mode): per round, the mean of each turn's frames after --skip; the median over the rounds of
every field, in milliseconds. With --pairs A:B (two modes of the same log), per round A's turn minus B's, over the
difference of their draw counts (or over A's draws when they are equal): the microseconds a draw, the median with the
25th and 75th percentiles over the rounds. Example, a draw that continues a run against the same instances in 32 times
fewer draws: --pairs kit1+table+arena+noshadow:kit32+table+arena+noshadow.
"""
import argparse
import re
import statistics
from collections import defaultdict

FIELDS = ("prepare", "shadow", "geometry", "present", "upload", "acquire", "post", "canvas", "submit", "gpu")


def percentile(values, fraction):
    ordered = sorted(values)
    if not ordered:
        return float("nan")
    position = fraction * (len(ordered) - 1)
    low = int(position)
    high = min(low + 1, len(ordered) - 1)
    return ordered[low] + (ordered[high] - ordered[low]) * (position - low)


def parse(paths, skip):
    """turns[(log, mode)][round] = {field: mean}; draws[mode]."""
    turns = defaultdict(dict)
    draws = {}
    for log_index, path in enumerate(paths):
        windows = {}
        frames = defaultdict(list)
        with open(path, encoding="utf-8", errors="replace") as handle:
            for line in handle:
                match = re.match(r"BENCH window (\d+) .* mode=(\S+) ", line)
                if match:
                    windows[int(match.group(1))] = match.group(2)
                    continue
                match = re.match(r"BENCH cpu (\d+) (\d+) ring=\d (.*)", line)
                if not match:
                    continue
                window = int(match.group(1))
                round_index = int(match.group(2))
                values = dict((k, float(v)) for k, v in re.findall(r"(\w+)=([-\d.]+)", match.group(3)))
                frames[(window, round_index)].append(values)
        for (window, round_index), values in frames.items():
            kept = values[skip:]
            if not kept:
                continue
            mode = windows[window]
            draws[mode] = int(kept[0]["draws"])
            turns[(log_index, mode)][round_index] = {
                field: statistics.mean(v[field] for v in kept) for field in FIELDS if field in kept[0]}
    return turns, draws


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("logs", nargs="+")
    parser.add_argument("--skip", type=int, default=2)
    parser.add_argument("--pairs", nargs="*", default=[])
    arguments = parser.parse_args()
    turns, draws = parse(arguments.logs, arguments.skip)
    logs = sorted({log for log, _ in turns})
    modes = []
    for _, mode in turns:
        if mode not in modes:
            modes.append(mode)
    for log in logs:
        print(f"== log {arguments.logs[log]}")
        for mode in modes:
            rounds = turns.get((log, mode))
            if not rounds:
                continue
            parts = []
            for field in FIELDS:
                values = [r[field] for r in rounds.values() if field in r]
                if values:
                    parts.append(f"{field} {statistics.median(values):.3f}")
            print(f"  {mode:40s} draws {draws[mode]:5d} | " + ", ".join(parts))
        for pair in arguments.pairs:
            a, b = pair.split(":")
            ra, rb = turns.get((log, a)), turns.get((log, b))
            if not ra or not rb:
                continue
            delta = (draws[a] - draws[b]) or draws[a]
            common = sorted(set(ra) & set(rb))
            parts = []
            for field in FIELDS:
                if field not in ra[common[0]]:
                    continue
                per = [1000.0 * (ra[r][field] - rb[r][field]) / delta for r in common]
                parts.append(f"{field} {statistics.median(per):.3f} [{percentile(per, 0.25):.3f}, "
                             f"{percentile(per, 0.75):.3f}]")
            print(f"  us/draw {a} - {b} ({delta} draws, {len(common)} rounds): " + "; ".join(parts))


if __name__ == "__main__":
    main()
