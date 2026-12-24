#!/usr/bin/env python3
"""Makes test music with known truth. Usage: generate.py OUT_FOLDER [NAME ...], or generate.py --list."""

import json
import sys
import time
from pathlib import Path

import numpy as np

import songbook
from truth import describe
from wav import write_wav


def make(name, folder):
    began = time.time()
    song = songbook.SONGS[name]()
    assert song.name == name, (song.name, name)
    # Made beside the old one and then moved, so that nobody reads half a file.
    final, place = Path(folder) / name, Path(folder) / f".{name}"
    final.mkdir(parents=True, exist_ok=True)
    place.mkdir(exist_ok=True)
    mix = np.zeros_like(next(iter(song.stems.values())))
    for stem, sound in song.stems.items():
        # The mix is the sum of the rounded stems, so it is exact in the files too.
        mix += write_wav(place / f"{stem}.wav", sound)
    write_wav(place / "mix.wav", mix)
    facts = describe(song, mix)
    (place / "truth.json").write_text(json.dumps(facts, indent=1) + "\n")
    for file in place.iterdir():
        file.replace(final / file.name)
    place.rmdir()
    print(
        f"{name}: {facts['seconds']:.0f} s, {facts['loudness']['drop']:.1f} LUFS in the drop, "
        f"peak {facts['loudness']['truePeak']:.2f} dBTP, {song.mastering}, made in {time.time() - began:.0f} s",
        flush=True,
    )


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    if sys.argv[1] == "--list":
        print("\n".join(songbook.SONGS))
    else:
        for song_name in sys.argv[2:] or songbook.SONGS:
            make(song_name, sys.argv[1])
