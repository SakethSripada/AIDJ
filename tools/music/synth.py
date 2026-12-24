"""Pitched instruments. A note is made at once, as an array, from tables that hold only the harmonics that
fit below the Nyquist frequency, so nothing aliases."""

from dataclasses import dataclass, replace

import numpy as np

from basics import RATE, bell, fade_edges, frames, hertz, noise, random_for, times

TABLE = 2048
LEVELS = 20                                     # how many positions of the filter a note is made from


@dataclass(frozen=True)
class Patch:
    """A subtractive voice: unison oscillators, a low-pass filter with a decay, and an envelope."""
    shape: str = "saw"                          # saw, square, triangle, organ, hollow, reed
    voices: int = 1
    detune: float = 0.0                         # cents from the middle to the outermost voice
    width: float = 0.0                          # 0 to 1, how far the voices are spread
    cutoff: float = 2000.0
    sweep: float = 0.0                          # octaves that the filter starts above the cutoff
    sweep_time: float = 0.15
    resonance: float = 0.8
    tracking: float = 0.4                       # how much of the pitch the filter follows
    attack: float = 0.003
    decay: float = 0.3
    sustain: float = 0.7
    release: float = 0.08
    sub: float = 0.0                            # a sine an octave below
    breath: float = 0.0
    drive: float = 0.0
    vibrato: float = 0.0                        # cents
    glide_from: float = 0.0                     # semitones, over the first 60 ms

    def but(self, **changes):
        return replace(self, **changes)


def harmonics_of(shape, count):
    k = np.arange(1, count + 1, dtype=np.float64)
    if shape == "saw":
        return 1.0 / k
    if shape == "square":
        return np.where(k % 2 == 1, 1.0 / k, 0.0)
    if shape == "triangle":
        return np.where(k % 2 == 1, 1.0 / (k * k), 0.0)
    if shape == "hollow":
        return np.abs(np.sin(np.pi * k * 0.28)) / k
    if shape == "reed":
        return (0.35 + np.exp(-((k - 5.0) / 3.0) ** 2)) / k ** 0.9
    if shape == "organ":
        bars = np.zeros(count)
        for harmonic, level in ((1, 1.0), (2, 0.8), (3, 0.55), (4, 0.3), (6, 0.18), (8, 0.12)):
            if harmonic <= count:
                bars[harmonic - 1] = level
        return bars
    raise ValueError(shape)


def envelope(patch, held, total):
    t = times(total)
    level = patch.sustain + (1.0 - patch.sustain) * np.exp(-np.maximum(t - patch.attack, 0) / patch.decay)
    level *= np.minimum(1.0, t / max(patch.attack, 1e-4)) ** 0.7
    return level * np.exp(-np.maximum(t - held, 0) * (5.0 / patch.release))


def play(patch, midi, seconds, velocity=0.8, seed=0):
    """One note, held for `seconds`; its release comes after that. Stereo."""
    random = random_for(patch, midi, seed)
    total = frames(seconds + patch.release)
    t = times(total)
    pitch = np.zeros(total, dtype=np.float32)
    if patch.vibrato:
        pitch += patch.vibrato / 100 * np.sin(2 * np.pi * 5.4 * t) * np.clip((t - 0.25) / 0.3, 0, 1)
    if patch.glide_from:
        pitch += patch.glide_from * np.exp(-t / 0.02)
    base = hertz(midi)
    steps = (base * 2.0 ** (pitch / 12.0) / RATE).astype(np.float64)

    octaves = patch.sweep * (0.45 + 0.7 * velocity) * np.exp(-t / patch.sweep_time)
    cutoff = patch.cutoff * (base / 261.6) ** patch.tracking
    most = float(octaves.max()) + 1e-6
    count = max(1, min(TABLE // 2 - 1, int(0.46 * RATE / (base * 1.03))))
    f = base * np.arange(1, count + 1)
    corner = cutoff * 2.0 ** (np.linspace(0, most, LEVELS))[:, None]
    ratio = f[None, :] / corner
    q = max(0.55, patch.resonance)
    response = 1.0 / np.sqrt((1 - ratio ** 2) ** 2 + (ratio / q) ** 2) / np.sqrt(1 + ratio ** 4)
    spectrum = np.zeros((LEVELS, TABLE // 2 + 1), dtype=np.complex128)
    spectrum[:, 1:count + 1] = -0.5j * TABLE * harmonics_of(patch.shape, count) * response
    tables = np.fft.irfft(spectrum, TABLE, axis=1)
    tables = np.concatenate([tables, tables[:, :1]], axis=1).astype(np.float32)
    row = octaves / most * (LEVELS - 1)
    low_row = np.minimum(row.astype(np.int32), LEVELS - 2)
    row_part = (row - low_row).astype(np.float32)
    flat, stride = tables.ravel(), TABLE + 1

    phase = np.cumsum(steps)
    out = np.zeros((2, total), dtype=np.float32)
    for voice in range(patch.voices):
        place = 0.0 if patch.voices == 1 else 2.0 * voice / (patch.voices - 1) - 1.0
        bend = 2.0 ** (place * patch.detune / 1200.0)
        start = random.random() if patch.voices > 1 else 0.0
        position = (phase * bend + start) % 1.0 * TABLE
        column = np.minimum(position.astype(np.int32), TABLE - 1)
        part = (position - column).astype(np.float32)
        index = low_row * stride + column
        low = flat[index] * (1 - part) + flat[index + 1] * part
        index += stride
        high = flat[index] * (1 - part) + flat[index + 1] * part
        tone = low + (high - low) * row_part
        side = place * patch.width * (1 if voice % 2 else -1)
        out[0] += tone * np.sqrt(0.5 * (1 - side))
        out[1] += tone * np.sqrt(0.5 * (1 + side))
    out *= np.float32(np.sqrt(2.0 / patch.voices))
    if patch.sub:
        out += (patch.sub * np.sin(np.pi * phase)).astype(np.float32)
    if patch.breath:
        out += patch.breath * noise(random, total, lambda f: bell(f, 4 * base, 3, 0) * (f > 200))
    out *= (envelope(patch, seconds, total) * (0.35 + 0.65 * velocity)).astype(np.float32)
    if patch.drive:
        out = np.tanh(out * (1 + patch.drive)) / np.float32(np.tanh(1 + patch.drive))
    return fade_edges(out, 0.0004, 0.01)


@dataclass(frozen=True)
class Struck:
    """Something hit or plucked: each partial has its own level and dies away on its own."""
    partials: int = 24
    slope: float = 1.2                          # how fast the levels fall with the number of the partial
    decay: float = 1.6                          # seconds for the first partial of middle C
    damping: float = 0.35                       # how much sooner higher partials die
    stiffness: float = 0.0004                   # stretches the partials, as in a piano
    position: float = 0.13                      # where it is hit; takes out some partials
    knock: float = 0.1
    release: float = 0.12
    spread: float = 0.3
    ratios: tuple = ()                          # partials of a bell or a bar in place of harmonics


def strike(sound, midi, seconds, velocity=0.8, seed=0):
    random = random_for(sound, midi, seed)
    base = hertz(midi)
    ring = min(seconds + sound.release, 4.5 * sound.decay * (261.6 / base) ** 0.35)
    total = frames(ring)
    t = times(total)
    out = np.zeros((2, total), dtype=np.float32)
    ratios = sound.ratios or [k * np.sqrt(1 + sound.stiffness * k * k) for k in range(1, sound.partials + 1)]
    for number, ratio in enumerate(ratios, 1):
        f = base * ratio
        if f > 0.45 * RATE:
            break
        level = number ** -(sound.slope + 0.9 * (1 - velocity))
        if sound.position and not sound.ratios:
            level *= abs(np.sin(np.pi * number * sound.position)) + 0.05
        life = sound.decay * (261.6 / base) ** 0.35 / (1 + sound.damping * (number - 1))
        # Two strings a fraction of a hertz apart give the slow beating that a single sine lacks.
        turn = random.random() * 2 * np.pi
        fall = np.exp(-t * (3.0 / life)) * 0.75 + np.exp(-t * (0.9 / life)) * 0.25
        apart = 0.15 + 0.0004 * f
        for side, offset in enumerate((-apart, apart)):
            out[side] += (level * fall * np.sin(2 * np.pi * (f + offset) * t + turn)).astype(np.float32)
    if sound.knock:
        thump = noise(random, total, lambda f: bell(f, 900, 3.5, 0)) * np.exp(-t / 0.006)
        out += np.float32(sound.knock * 6) * thump
    middle = out.mean(axis=0, keepdims=True)
    out = middle + (out - middle) * np.float32(1 + sound.spread)
    out *= ((0.25 + 0.75 * velocity) * np.exp(-np.maximum(t - seconds, 0) * (5 / sound.release))).astype(np.float32)
    return fade_edges(out, 0.0006, 0.01)


def tine(midi, seconds, velocity=0.8, seed=0, bark=1.0):
    """An electric piano: one sine bends the phase of another, harder when hit harder."""
    f = hertz(midi)
    t = times(frames(seconds + 0.15))
    body = 2 * np.pi * f * t
    index = bark * (0.3 + 1.5 * velocity) * np.exp(-t / 0.45)
    bell_index = 0.35 * velocity * np.exp(-t / 0.05)
    tone = np.sin(body + index * np.sin(body)) + 0.35 * np.sin(body * 1.003 + bell_index * np.sin(14 * body))
    tone *= np.exp(-t / (1.7 * (261.6 / f) ** 0.3)) * np.exp(-np.maximum(t - seconds, 0) * 35)
    sway = 0.22 * np.sin(2 * np.pi * 4.6 * t)
    out = np.stack([tone * (1 - sway), tone * (1 + sway)]).astype(np.float32) * (0.3 + 0.6 * velocity)
    return fade_edges(out, 0.001, 0.01)


PIANO = Struck()
PLUCK = Struck(partials=30, slope=0.9, decay=0.7, damping=0.25, position=0.2, knock=0.04, stiffness=0.00005)
MUTED = Struck(partials=18, slope=1.1, decay=0.16, damping=0.3, position=0.12, knock=0.15, stiffness=0.0001)
FINGER_BASS = Struck(partials=22, slope=1.15, decay=0.8, damping=0.3, position=0.17, knock=0.05,
                     stiffness=0.00008, spread=0.0, release=0.05)
MARIMBA = Struck(slope=1.6, decay=0.35, damping=1.5, knock=0.12, ratios=(1.0, 3.93, 9.6))
GLASS = Struck(slope=1.0, decay=1.4, damping=0.4, knock=0.02, ratios=(1.0, 2.76, 5.4, 8.93, 13.3))
