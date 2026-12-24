"""What moves toward a downbeat or away from it: risers, downlifters and sweeps."""

import numpy as np
from tones import between, frames, gliding, seconds_of, spread_saws

from basics import high_pass, noise, normalized, random_for, times
from effects import moving_filter, opening, reverb


def hiss(random, count):
    """Noise with more in the middle than at the sides, so that a mono system loses little."""
    middle, sides = (noise(random, count, lambda f: high_pass(f, 180)) for _ in range(2))
    return np.stack([middle + 0.45 * sides, middle - 0.45 * sides])


def pulse(count, seconds, steps):
    """Dips in time with the beat that get faster: (part of the way, dips in a beat, how deep)."""
    beats = np.arange(count) / count * seconds / seconds_of(1)
    out = np.ones(count)
    for (start, rate, depth), (end, _, _) in zip(steps, [*steps[1:], (1.0, 0, 0)]):
        here = slice(int(start * count), int(end * count))
        out[here] = 1 - depth * (0.5 + 0.5 * np.cos(2 * np.pi * rate * beats[here])) ** 2
    return out


def riser(bars):
    """Noise and a tone that open up, with a pulse that doubles twice near the end. It ends on the downbeat,
    without a tail: what comes next should have the room for itself."""
    seconds = seconds_of(4 * bars)
    count = frames(seconds)
    random = random_for("riser", bars)
    middle, near = 1 - max(2.0, bars / 2) / bars, 1 - max(1.0, bars / 8) / bars

    air = moving_filter(hiss(random, count), opening([(0, 260), (seconds * 0.6, 1700), (seconds, 8500)], resonance=3.2))
    air *= pulse(count, seconds, [(0, 1, 0.25), (middle, 2, 0.4), (near, 4, 0.55)])

    # The tone never rests on a note, so that it is in no key.
    tone = spread_saws(random, gliding(count, (0, 110), (0.5, 185), (1, 880)), cents=22)
    tone = moving_filter(tone, opening([(0, 350), (seconds, 7000)], resonance=1.6))

    # In decibels, since that is how a rise is heard. The last beat gives the rest.
    level = 10 ** (between(count, (0, -34), (0.08, -26), (0.75, -9), (1, 0)) / 20)
    out = (normalized(air) + 0.5 * normalized(tone) * between(count, (0, 0.2), (1, 1))) * level
    out[:, : frames(0.05)] *= np.linspace(0, 1, frames(0.05))
    out[:, -frames(0.006) :] *= np.linspace(1, 0, frames(0.006))
    return out.astype(np.float32)


def downlifter(bars):
    """The other way around, for the bars after a drop. It is loudest where it starts."""
    seconds = seconds_of(4 * bars)
    count = frames(seconds)
    random = random_for("downlifter", bars)
    air = moving_filter(hiss(random, count), opening([(0, 11000), (seconds * 0.3, 2600), (seconds, 220)], resonance=2.4))
    tone = spread_saws(random, gliding(count, (0, 620), (0.35, 210), (1, 65)), cents=18)
    tone = moving_filter(tone, opening([(0, 6000), (seconds * 0.4, 900), (seconds, 200)], resonance=1.4))
    level = 10 ** (between(count, (0, 0), (0.2, -7), (0.7, -22), (1, -50)) / 20) * between(count, (0, 1), (0.9, 1), (1, 0))
    dry = (normalized(air) + 0.4 * normalized(tone)) * level
    dry[:, : frames(0.002)] *= np.linspace(0, 1, frames(0.002))
    out = dry + 0.35 * reverb(dry.astype(np.float32), 2.0, seed="downlifter")
    return (out * between(count, (0, 1), (0.96, 1), (1, 0))).astype(np.float32)


def sweep(beats, up):
    """Noise with a whistle on its edge, like turning a filter by hand."""
    seconds = seconds_of(beats)
    count = frames(seconds)
    random = random_for("sweep", beats, up)
    way = [(0, 320), (seconds * 0.85, 7000), (seconds, 9500)]
    level = between(count, (0, 0), (0.1, 0.08), (0.85, 0.9), (1, 1))

    if not up:
        way = [(0, 9500), (seconds * 0.15, 6500), (seconds, 300)]
        level = between(count, (0, 1), (0.3, 0.6), (1, 0)) ** 1.5

    # A band that travels: a low-pass, and two octaves below it a high-pass.
    x = moving_filter(hiss(random, count), opening(way, resonance=3.5))
    x = moving_filter(x, opening([(moment, hz / 4) for moment, hz in way], low=True, resonance=1.0))
    x *= level
    edge = frames(0.004)
    x[:, :edge] *= np.linspace(0, 1, edge)
    x[:, -edge:] *= np.linspace(1, 0, edge)
    return x.astype(np.float32)
