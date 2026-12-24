"""What leads from one section to the next: risers, falls, impacts and rolls."""

import numpy as np

from basics import bell, frames, high_pass, low_pass, noise, normalized, random_for, stereo, times
from drums import swept_sine
from effects import moving_filter, opening


def riser(seconds, seed=0, low=300.0, high=9000.0, tone=0.0):
    """Noise whose filter opens and whose pulse gets louder, with an optional tone that climbs an octave."""
    random = random_for("riser", seed, seconds)
    count = frames(seconds)
    t = times(count)
    x = np.stack([noise(random, count, lambda f: high_pass(f, 150)) for _ in range(2)])
    x = moving_filter(x, opening([(0, low), (seconds, high)], resonance=2.6))
    if tone:
        phase = 2 * np.pi * tone * seconds / np.log(2) * (2 ** (t / seconds) - 1)
        for k in range(1, 9):
            x += (0.5 / k * np.sin(k * phase)).astype(np.float32)
    return normalized(x * ((t / seconds) ** 1.8).astype(np.float32))


def fall(seconds, seed=0):
    """The other way around, for the first bars after a drop."""
    random = random_for("fall", seed, seconds)
    count = frames(seconds)
    x = np.stack([noise(random, count, lambda f: high_pass(f, 250)) for _ in range(2)])
    x = moving_filter(x, opening([(0, 9000), (seconds, 400)], resonance=1.8))
    return normalized(x * np.exp(-times(count) * 3.2 / seconds) * np.linspace(1, 0, count, dtype=np.float32))


def impact(seed=0, low=38.0, seconds=2.6):
    random = random_for("impact", seed)
    t = times(frames(seconds))
    boom = swept_sine(t, low, low * 3.2, 0.09) * np.exp(-t / (seconds * 0.22))
    out = stereo(np.tanh(1.8 * boom))
    for side in range(2):
        out[side] += 0.8 * noise(random, t.size, lambda f: bell(f, 900, 5, 0) * low_pass(f, 6000)) * np.exp(-t / 0.35)
    return normalized(out * np.linspace(1, 0, t.size, dtype=np.float32) ** 0.5)


def reversed_cymbal(cymbal, seconds):
    count = min(frames(seconds), cymbal.shape[1])
    return cymbal[:, :count][:, ::-1] * np.linspace(0, 1, count, dtype=np.float32) ** 1.2


def lead_in(bus, bar, bars, level=0.35, tone=0.0, seed=0, high=9000.0):
    """A riser over the last `bars` before a bar."""
    beat = (bar - bars) * 4
    seconds = float(bus.song.grid.seconds(bar * 4) - bus.song.grid.seconds(beat))
    bus.put(beat, riser(seconds, seed, tone=tone, high=high), level)


def landing(bus, bar, level=0.5, seed=0):
    """An impact on a downbeat, with noise falling away after it."""
    bus.put(bar * 4, impact(seed), level)
    bus.put(bar * 4, fall(4 * 60 / bus.song.grid.bpm * 2, seed), level * 0.35)


def roll(song, bus, kit, drum, bar, bars, level=0.6, late_steps=32):
    """Hits that double their rate from quarters to sixteenths or faster while getting louder."""
    beat, end = bar * 4.0, (bar + bars) * 4.0
    while beat < end - 1e-6:
        done = (beat - bar * 4) / (bars * 4)
        step = 1.0 if done < 0.5 else 0.5 if done < 0.75 else 0.25 if done < 0.875 or late_steps < 32 else 0.125
        bus.put(beat, kit.next(drum), level * (0.3 + 0.7 * done ** 1.3))
        beat += step
