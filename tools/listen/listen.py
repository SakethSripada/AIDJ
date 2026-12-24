#!/usr/bin/env python3
"""Listens to a rendered mix for people and agents who can't: prints how loud, low and wide it is, and every level
jump, click, silence and clipped peak with its time and bar, and draws a picture. Needs numpy and scipy, matplotlib
for the picture, and ffmpeg for anything but WAV."""

import argparse
import json
import sys
from collections import Counter
from pathlib import Path

import numpy as np

import faults
import measure
from sound import Bars, read


def clock(seconds):
    return f"{int(seconds // 60)}:{seconds % 60:06.3f}"


def rows(sound, bars, loudness, lows, width):
    """A line for every few bars, or every ten seconds without a grid: about 20 to 40 for a track."""
    if bars and len(bars.starts) > 1:
        inside = [index for index, start in enumerate(bars.starts) if 0 <= start < sound.seconds]
        step = next(step for step in (1, 2, 4, 8, 16, 32, 1024) if len(inside) / step <= 40)
        chosen = [index for index in inside if index % step == 0]
        starts, names = [float(bars.starts[index]) for index in chosen], [f"bar {index + 1}" for index in chosen]
    else:
        starts = np.arange(0, sound.seconds, max(10.0, sound.seconds / 40)).tolist()
        names = [""] * len(starts)
    mean = lambda curve: float(measure.decibels(np.mean(10 ** (curve / 10)), 1e-10))
    for name, a, b in zip(names, starts, starts[1:] + [sound.seconds]):
        place = slice(round(a / measure.STEP), max(round(a / measure.STEP) + 1, round(b / measure.STEP)))
        peak = np.abs(sound.part(a, b).samples).max(initial=0)
        yield {
            "bar": name,
            "seconds": round(a, 3),
            "loudness": round(mean(loudness.momentary[place]), 1),
            "peak": round(float(measure.decibels(peak**2)), 1),
            "lows": round(mean(lows.level[place]), 1),
            "alike": round(float(np.median(width.likeness[place])), 2),
            "lowsAlike": round(float(np.median(lows.likeness[place])), 2),
        }


def report(name, sound, start, bars, loudness, found, table):
    before, after = faults.edges(sound)
    print(
        f"{name}: {clock(sound.seconds)}, {sound.rate} Hz, starts at {clock(start)}"
        if start
        else f"{name}: {clock(sound.seconds)}, {sound.rate} Hz"
    )
    print(
        f"loudness {loudness.integrated:.1f} LUFS, at most {loudness.short.max():.1f} over 3 s, range {loudness.range:.1f} LU, "
        f"true peak {loudness.peak:+.1f} dBTP, silence at the start {before:.2f} s and at the end {after:.2f} s"
    )
    if table:
        print("\n   bar      time   LUFS   peak   lows  alike  lows alike")
        for row in table:
            print(
                f"{row['bar'][4:]:>6} {clock(start + row['seconds']):>10} {row['loudness']:6.1f} {row['peak']:6.1f} {row['lows']:6.1f}"
                f" {row['alike']:6.2f} {row['lowsAlike']:11.2f}"
            )
        print("LUFS and dBFS; lows are below 120 Hz; alike is left against right: 1 mono, 0 wide, -1 canceled")
    print()
    if not found:
        print("no level jumps, clicks, silence, clipping, thin or canceled lows")
    counts = Counter(fault.kind for fault in found)
    for kind, count in counts.items():
        if count > 20:
            print(f"{count} times {kind}: the 20 largest are listed")
    largest = {
        id(f) for kind in counts for f in sorted((f for f in found if f.kind == kind), key=lambda f: -f.size)[:20]
    }
    for fault in found:
        if id(fault) in largest:
            place = f", {bars.name(fault.seconds)}" if bars else ""
            print(f"{clock(start + fault.seconds)}{place}: {fault.kind}, {fault.text}")


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mix", type=Path)
    parser.add_argument("--grid", type=Path, help='JSON with "beats" in seconds, such as truth.json')
    parser.add_argument("--bpm", type=float, help="in place of --grid, for a steady tempo")
    parser.add_argument("--first", type=float, default=0.0, help="with --bpm: seconds of the first downbeat")
    parser.add_argument("--from", dest="start", type=float, default=0.0, help="seconds at which to begin")
    parser.add_argument("--to", dest="end", type=float, help="seconds at which to stop")
    parser.add_argument("--picture", type=Path, help="PNG to draw; the default is the mix's name with .png")
    parser.add_argument("--no-picture", action="store_true")
    parser.add_argument("--json", action="store_true", help="print JSON in place of text")
    return parser.parse_args()


def main():
    options = arguments()
    whole = read(options.mix)
    sound = whole.part(options.start, options.end or whole.seconds)
    if sound.seconds < 0.5:
        sys.exit("less than half a second to listen to")
    bars = None
    if options.grid:
        bars = Bars.from_file(options.grid, whole.seconds)
    elif options.bpm:
        bars = Bars.steady(options.bpm, options.first, whole.seconds)
    if bars and options.start:
        bars.starts -= options.start

    loudness, lows, width = measure.loudness(sound), measure.lows(sound), measure.width(sound)
    found = faults.find(sound, loudness, lows, width)
    table = list(rows(sound, bars, loudness, lows, width))
    if options.json:
        facts = {name: round(getattr(loudness, name), 2) for name in ("integrated", "range", "peak")}
        told = [
            {
                "seconds": round(options.start + f.seconds, 4),
                "bar": bars.name(f.seconds) if bars else None,
                "kind": f.kind,
                "text": f.text,
            }
            for f in found
        ]
        print(json.dumps({"seconds": sound.seconds, "loudness": facts, "table": table, "faults": told}, indent=1))
    else:
        report(options.mix.name, sound, options.start, bars, loudness, found, table)

    if options.no_picture:
        return
    try:
        import picture
    except ImportError:
        print("no picture: matplotlib isn't installed", file=sys.stderr)
        return
    path = options.picture or options.mix.with_suffix(".png")
    picture.draw(
        path, "/".join(options.mix.resolve().parts[-2:]), sound, options.start, bars, loudness, lows, width, found
    )
    print(f"picture: {path}", file=sys.stderr)


if __name__ == "__main__":
    main()
