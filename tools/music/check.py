#!/usr/bin/env python3
"""Reads finished tracks back from disk and compares the sound with its truth. Usage: check.py FOLDER ..."""

import json
import sys
from pathlib import Path

import numpy as np

from basics import RATE, filtered, high_pass
from master import CLUB
from song import STEMS
from wav import read_wav


def attacks(drums, moments, reach=0.012):
    """When the sound really rises near each of these moments: where a millisecond has much more energy
    than the one before it. If several moments are like that, such as a hit and its echo from the nearest wall,
    the first counts."""
    clicks = filtered(drums.mean(axis=0, keepdims=True), lambda f: high_pass(f, 1200))[0]
    energy = np.concatenate([[0.0], np.cumsum(np.square(clicks, dtype=np.float64))])
    window, span = RATE // 1000, int(reach * RATE)
    found = []
    for moment in moments:
        at = np.arange(int(moment * RATE) - span, int(moment * RATE) + span)
        if at[0] < window or at[-1] + window >= energy.size:
            continue
        after, before = energy[at + window] - energy[at], energy[at] - energy[at - window]
        rise = np.sqrt(np.maximum(after, 0)) - 3 * np.sqrt(np.maximum(before, 0))
        early = np.argmax(rise > 0.5 * rise.max())
        found.append(at[early + np.argmax(rise[early : early + window])] / RATE - moment)
    return np.array(found)


def check(folder):
    facts = json.loads((folder / "truth.json").read_text())
    mix = read_wav(folder / "mix.wav")
    stems = {stem: read_wav(folder / f"{stem}.wav") for stem in STEMS}
    problems = []
    if np.abs(sum(stems.values()) - mix).max() > 0:
        problems.append("the stems don't add up to the mix")
    if np.abs(mix).max() >= 1 or facts["loudness"]["truePeak"] > -0.5:
        problems.append("too loud")
    # Only the first beats of bars, since the bursts of a clap would hide the kicks below it.
    downbeats = np.array(facts["beats"])[-facts["firstBeat"] :: 4]
    kicks = np.array(facts["kicks"])
    on_beat = kicks[np.abs(kicks[:, None] - downbeats[None]).min(axis=1) < 0.002]
    off = attacks(stems["drums"], on_beat) * 1000
    typical, spread = np.median(off), np.median(np.abs(off))
    if abs(typical) > 1 or spread > 1:
        problems.append("the kicks aren't on the grid")
    if sum(s["bars"] for s in facts["sections"]) != facts["bars"]:
        problems.append("the sections don't fill the song")
    away = max(abs(facts["thirdOctaves"][str(f)] - CLUB[f]) for f in CLUB if 80 <= f <= 12500)
    print(
        f"{folder.name}: {len(off)} kicks on downbeats, {typical:+.2f} ms typical and within {spread:.2f} ms for half of them, "
        f"up to {away:.0f} dB from the usual spectrum, {'; '.join(problems) or 'good'}",
        flush=True,
    )
    return not problems


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    sys.exit(0 if all([check(Path(name)) for name in sys.argv[1:]]) else 1)
