"""What the sounds here are made from, on top of the tools for test music in tools/music."""

import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "music"))

from basics import RATE, frames, gain, normalized, smooth  # noqa: E402
from master import block_loudness, oversampled_peaks  # noqa: E402

# Risers and the like are written for this tempo. The deck's own tempo is close enough for the rest.
BPM = 126.0


def seconds_of(beats):
    return beats * 60.0 / BPM


def between(count, *points):
    """A curve through (part of the way from 0 to 1, value), straight in between."""
    places, values = zip(*points)
    return np.interp(np.linspace(0, 1, count, endpoint=False), places, values)


def gliding(count, *points):
    """The same for frequencies, which are heard in octaves."""
    return 2.0 ** between(count, *((place, np.log2(value)) for place, value in points))


def phase_of(frequency, start=0.0):
    """In turns, for a frequency at every frame."""
    return start + np.concatenate([[0.0], np.cumsum(frequency[:-1])]) / RATE


def saw(frequency, start=0.0, odd_only=False, darkness=1.0):
    """Harmonics up to where hearing ends, so that nothing folds back however high it glides."""
    phase = phase_of(frequency, start)
    out = np.zeros(frequency.size, dtype=np.float64)
    for k in range(1, int(17000 / frequency.min()) + 1, 2 if odd_only else 1):
        audible = np.clip((18000 - k * frequency) / 2000, 0, 1)
        if audible.any():
            out += audible * np.sin(2 * np.pi * k * phase) / k**darkness
    return out.astype(np.float32)


def spread_saws(random, frequency, voices=5, cents=14.0):
    """Several of them, a little out of tune, from left to right."""
    out = np.zeros((2, frequency.size), dtype=np.float32)
    for place in np.linspace(-1, 1, voices):
        voice = saw(frequency * 2 ** (place * cents / 1200), random.random())
        out += np.array([[np.sqrt(0.5 - 0.35 * place)], [np.sqrt(0.5 + 0.35 * place)]], dtype=np.float32) * voice
    return out / np.float32(np.sqrt(voices))


def pasted(count, *parts):
    """Puts (seconds, sound) on top of each other in a sound of this length."""
    out = np.zeros((2, count), dtype=np.float32)
    for moment, sound in parts:
        start = frames(moment)
        length = min(sound.shape[-1], count - start)
        out[:, start : start + length] += sound[..., :length]
    return out


def leveled(x, loudest, ceiling=-1.5):
    """Brings the loudest 400 ms to this many LUFS, unless the peaks are in the way."""
    x = normalized(x)
    padded = np.pad(x, ((0, 0), (0, max(0, frames(0.4) - x.shape[1]))))
    wanted = loudest - float(block_loudness(padded).max())
    room = ceiling - 20 * np.log10(float(oversampled_peaks(padded).max()))
    return x * np.float32(gain(min(wanted, room)))
