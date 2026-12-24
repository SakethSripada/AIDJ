#!/usr/bin/env python3
"""Makes the starter bank of the sampler. Usage: generate.py OUT_FOLDER [NAME ...], or generate.py --list.

All of it is original and computed from scratch: the same script gives the same sound. Needs NumPy and, for
FLAC, ffmpeg. index.json says for each sound its name, file, kind, length in beats at `bpm`, and whether it ends
on its beat instead of starting there."""

import json
import subprocess
import sys
from pathlib import Path

import numpy as np
from tones import BPM, RATE, leveled, seconds_of

import hits
import signals
import sweeps

# name: (kind, beats or 0 if it has no length in music, loudest 400 ms in LUFS, how it is made). Tracks play
# at -14 LUFS. What stands alone may be as loud, and what lies over the music has to leave it room.
SOUNDS = {
    "riser 4": ("riser", 16, -14, lambda: sweeps.riser(4)),
    "riser 8": ("riser", 32, -14, lambda: sweeps.riser(8)),
    "riser 16": ("riser", 64, -14, lambda: sweeps.riser(16)),
    "downlifter 4": ("downlifter", 16, -16, lambda: sweeps.downlifter(4)),
    "downlifter 8": ("downlifter", 32, -16, lambda: sweeps.downlifter(8)),
    "sweep up": ("riser", 4, -16, lambda: sweeps.sweep(4, up=True)),
    "sweep down": ("downlifter", 8, -16, lambda: sweeps.sweep(8, up=False)),
    "impact": ("impact", 0, -12, lambda: hits.impact("impact", 3.4, 41, 170, 0.07, 9000, 2.4)),
    "impact deep": ("impact", 0, -12, lambda: hits.impact("impact deep", 4.6, 32, 95, 0.16, 2600, 3.6)),
    "impact short": ("impact", 0, -12, lambda: hits.impact("impact short", 1.1, 50, 260, 0.035, 11000, 0.7)),
    "crash": ("impact", 0, -17, hits.crash),
    "sub drop": ("sub", 4, -14, lambda: hits.sub_drop(4)),
    "clap": ("clap", 0, -16, hits.dry_clap),
    "clap big": ("clap", 0, -14, hits.big_clap),
    "vinyl stop": ("stop", 0, -14, signals.vinyl_stop),
    "air horn": ("signal", 0, -12, signals.air_horn),
    "siren": ("signal", 16, -14, lambda: signals.siren(16)),
}


FLAC_FRAME = 4096


def rounded(x, distance=48.0):
    """16-bit samples whose lowest bits are zero as far as nobody can tell. Most sounds here are noise, which FLAC
    can only shrink by leaving out such bits. What rounding adds stays this many decibels below the quietest
    moment of its frame."""
    out = np.zeros(x.shape, dtype="<i2")
    for start in range(0, x.shape[1], FLAC_FRAME):
        frame = x[:, start : start + FLAC_FRAME] * 32768.0
        quietest = min(np.sqrt(np.mean(part**2)) for part in np.array_split(frame, 8, axis=1))
        step = quietest * 10 ** (-distance / 20) * np.sqrt(12)
        bits = 2.0 ** max(0, np.floor(np.log2(max(step, 1.0))))
        most = 32767 // bits
        out[:, start : start + FLAC_FRAME] = np.clip(np.round(frame / bits), -most, most) * bits
    return out


def write_flac(path, x):
    whole = rounded(x)
    command = ["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "2", "-i", "-"]
    command += ["-c:a", "flac", "-compression_level", "12", "-frame_size", str(FLAC_FRAME), "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact", str(path)]
    subprocess.run(command, input=whole.T.tobytes(), check=True)


def make(name, folder):
    kind, beats, loudest, sound = SOUNDS[name]
    x = leveled(sound(), loudest)
    file = f"{name}.flac"  # the sampler knows a sound by the name of its file
    write_flac(folder / file, x)
    assert beats == 0 or abs(x.shape[1] / RATE - seconds_of(beats)) < 0.001, name
    print(f"{name}: {x.shape[1] / RATE:.2f} s, {(folder / file).stat().st_size / 1024:.0f} KB", flush=True)
    return {"name": name, "file": file, "kind": kind, "beats": beats, "endsOnBeat": kind == "riser"}


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    if sys.argv[1] == "--list":
        print("\n".join(SOUNDS))
    else:
        out = Path(sys.argv[1])
        out.mkdir(parents=True, exist_ok=True)
        some = sys.argv[2:]
        entries = [make(name, out) for name in some or SOUNDS]
        if not some:
            lines = ",\n".join("  " + json.dumps(entry) for entry in entries)
            (out / "index.json").write_text(f'{{ "bpm": {BPM:g}, "sounds":\n[\n{lines}\n] }}\n')
