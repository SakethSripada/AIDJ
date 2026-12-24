"""What is between the hits. A real mix is never empty there: cymbals ring on, rooms answer, a loop of small
noises runs along. Without it every hat stands in a hole, which is how toys sound."""

import numpy as np

from basics import RATE, filtered, frames, high_pass, low_pass, noise, random_for, smooth
from drums import metal
from effects import ducking


def bed(song, bars, depth=0.55):
    """High noise and metal through these bars, a little louder on some sixteenths than on others. The pattern
    lasts two bars and slowly becomes another one, and it swells through every phrase of eight bars."""
    random = random_for(song.name, "bed")
    out = np.zeros((2, song.length), dtype=np.float32)
    if not bars:
        return out
    shape = lambda f: high_pass(f, 3800) * low_pass(f, 11000)
    loop = frames(7.3)  # no whole number of bars, so that it never repeats against the beat
    ring = filtered(metal(random, loop, 1.63) + 0.6 * metal(random, loop, 1.21), shape)
    middle = noise(random, song.length, shape) + 1.2 * np.resize(ring, song.length)
    side = noise(random, song.length, shape) * 0.38

    inside, steps = set(bars), 32
    weight = random.uniform(0.35, 1.0, steps)
    seconds, levels = [], []
    for bar in range(song.bars):
        weight = np.clip(weight + random.normal(0, 0.07, steps), 0.3, 1.0)
        swell = 0.7 + 0.3 * (bar % 8) / 7
        for step in range(16):
            seconds.append(float(song.grid.seconds(bar * 4 + step / 4)))
            levels.append(weight[(bar % 2) * 16 + step] * swell if bar in inside else 0.0)
    coarse = np.interp(np.arange(song.length // 256 + 2) * 256 / RATE, seconds, levels, right=0.0)
    level = np.interp(np.arange(song.length), np.arange(coarse.size) * 256, smooth(coarse, 7)).astype(np.float32)
    level *= ducking(song.length, song.kicks, depth, 0.5 * 60 / song.grid.bpm)
    out[0], out[1] = (middle + side) * level, (middle - side) * level
    return out


def varied(random, hard, step, more=0.05):
    """One step of a pattern as it is played this time: some soft hits are left out and some are added."""
    chance = random.random()
    if hard == ".":
        return str(random.integers(2, 5)) if step % 2 and chance < more else hard
    return "." if hard < "8" and step % 4 and chance < 0.1 else hard


def wander(song, *names, decibels=0.8, every=2):
    """[(bar, decibels)] for Bus.ride: a hand that never quite leaves the fader alone."""
    random = random_for(song.name, "fader", *names)
    return [(bar, float(np.clip(random.normal(0, decibels), -1.8, 1.8))) for bar in range(0, song.bars + every, every)]
