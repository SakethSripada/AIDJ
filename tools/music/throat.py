"""The sound of a voice: a glottal source through moving formants, breath, and the noises of consonants."""

import numpy as np

from basics import RATE, bell, frames, hertz, smooth
from effects import moving_filter

STEP = 0.004  # seconds between two states of the mouth
OPEN = (690.0, 1300.0, 2500.0)  # the formants of breathing in


def tract(f, formants, size):
    """The complex response of the throat at frequencies f (steps, n) for formants (steps, 3)."""
    result = np.ones(np.broadcast_shapes(f.shape, formants[:, :1].shape), dtype=np.complex64)
    places = [formants[:, i : i + 1] for i in range(3)] + [
        f * size for f in (3450.0, 4300.0, 5500.0, 6700.0, 8000.0, 9500.0)
    ]
    for place, width in zip(places, (85.0, 105.0, 150.0, 230.0, 300.0, 420.0, 550.0, 700.0, 900.0)):
        result *= place**2 / (place**2 - f**2 + 1j * f * width)
    # A trained voice, and the way it is recorded, keep the upper formants up in dark vowels too.
    for place in (2900.0, 3700.0, 4700.0, 6000.0, 7600.0, 9500.0):
        result += 0.3j * f * 900 / ((place * size) ** 2 - f**2 + 1j * f * 900)
    return result


def voiced(pitch, formants, voice, singer, random, clock):
    """The harmonics, each with its own unrest. The folds never close twice in the same way, so the higher a
    harmonic, the more it smears into noise; without that a voice sounds like an organ pipe."""
    steps = np.arange(len(pitch)) * STEP
    f0 = hertz(pitch)
    phase = np.cumsum(np.interp(clock, steps, f0)) * (2 * np.pi / RATE)
    out = np.zeros(len(clock), dtype=np.float32)
    for k in range(1, int(min(95, 13000 / f0.min())) + 1):
        f = (f0 * k)[:, None]
        source = k ** -(0.1 + 0.6 * singer.tilt) * np.clip((13000 - f) / 5000, 0, 1)
        # A louder voice is a brighter one.
        level = (tract(f, formants, singer.size) * source)[:, 0] * voice ** (1 + 0.03 * min(k, 30))
        unrest = np.minimum(1.0, (f[:, 0] / 5200) ** 1.4)
        turn = np.cumsum(random.standard_normal(len(pitch))) * 0.35
        turn = (turn - smooth(turn, 41)) * unrest * 1.5
        level = level * np.exp(1j * turn) * (1 + 0.35 * unrest * random.standard_normal(len(pitch))).clip(0.2, 2)
        real, imaginary = np.interp(clock, steps, level.real), np.interp(clock, steps, level.imag)
        out += (real * np.cos(phase * k) - imaginary * np.sin(phase * k)).astype(np.float32)
    return out, phase


def render(pitch, formants, voice, mouth, singer, random):
    """mouth has the noises: `hiss`, levels by (center, width), and `breath`."""
    clock = np.arange(frames(len(pitch) * STEP)) / RATE
    steps = np.arange(len(pitch)) * STEP
    over = lambda curve: np.interp(clock, steps, curve).astype(np.float32)
    out, phase = voiced(pitch, formants, voice, singer, random, clock)
    white = random.standard_normal(len(clock)).astype(np.float32)

    def throat(f, seconds):
        shapes = np.stack([np.interp(seconds, steps, formants[:, i]) for i in range(3)], axis=1)
        return np.minimum(np.abs(tract(f[None, :], shapes, singer.size)), 6) * (0.25 + f / 4500)

    # Air escapes in puffs, at the moments when the folds are open.
    puffs = singer.breath * white * (0.5 + 0.5 * np.cos(phase)).astype(np.float32) * over(voice)
    out += moving_filter(puffs[None], throat, size=512)[0]
    if mouth.breath.any():
        shape = np.minimum(np.abs(tract(np.fft.rfftfreq(512, 1 / RATE)[None], np.array([OPEN]) * singer.size, 1.1)), 5)
        rush = moving_filter(white[None], lambda f, s: np.repeat(shape * (f > 500), len(s), 0), 512)[0]
        out += 0.045 * rush * over(mouth.breath)
    for (center, width), level in mouth.hiss.items():
        spread = max(width, 0.5)
        shape = lambda f, s: np.repeat(bell(f, center, spread, 24)[None] / 16, len(s), 0)
        out += moving_filter(white[None], shape, 512)[0] * over(smooth(level, 3)) * 3.0
    loud = np.sqrt(np.mean(np.square(out)))
    return np.tanh(out * (0.16 / max(loud, 1e-6)) * 1.1).astype(np.float32)
