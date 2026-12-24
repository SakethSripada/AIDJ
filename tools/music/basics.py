"""Numbers and small signal tools that everything else here uses. Sound is float32, shaped (2, frames)."""

import re
import zlib

import numpy as np

RATE = 44100
NOTE_NAMES = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "b": 11}


def random_for(*names):
    """The same names give the same random numbers, whatever else was rendered before."""
    return np.random.Generator(np.random.PCG64(zlib.crc32("/".join(map(str, names)).encode())))


def gain(decibels):
    return 10.0 ** (decibels / 20.0)


def hertz(midi):
    return 440.0 * 2.0 ** ((midi - 69.0) / 12.0)


def pitch_class(name):
    """'c' is 0, 'f#' is 6, 'bb' is 10."""
    return (NOTE_NAMES[name[0].lower()] + name.count("#") - name[1:].count("b")) % 12


def midi_of(name):
    """'a4' is 69."""
    letter, accidental, octave = re.fullmatch(r"([a-gA-G])([#b]*)(-?\d)", name).groups()
    shift = accidental.count("#") - accidental.count("b")
    return NOTE_NAMES[letter.lower()] + shift + 12 * (int(octave) + 1)


def frames(seconds):
    return int(round(seconds * RATE))


def times(count):
    return np.arange(count, dtype=np.float32) / RATE


def stereo(mono, pan=0.0):
    """Constant-power panning, 0 dB in the center. pan is -1 to 1."""
    angle = (pan + 1.0) * np.pi / 4.0
    sides = np.array([[np.cos(angle)], [np.sin(angle)]], dtype=np.float32) * np.float32(np.sqrt(2.0))
    return sides * mono.astype(np.float32)


def smooth(x, window):
    """Moves a curve by a Hann-shaped average of `window` points, without shifting it."""
    if window < 3:
        return x
    shape = np.hanning(window + 2)[1:-1]
    padded = np.pad(x, (window // 2, window - 1 - window // 2), mode="edge")
    return np.convolve(padded, shape / shape.sum(), mode="valid")


def fast_length(count):
    """The next length that a Fourier transform likes."""
    best = 1 << int(np.ceil(np.log2(count)))
    for factor in (3, 5, 9, 15):
        power = int(np.ceil(np.log2(count / factor)))
        if power > 0:
            best = min(best, factor << power)
    return best


def filtered(x, response):
    """Applies a zero-phase response, a function of the frequency in Hz, to all of x. Long sounds are done
    in overlapping blocks, whose edges are thrown away; a response may ring for a third of a second."""
    count = x.shape[-1]
    edge = 1 << 14
    size = min(fast_length(count + 2 * edge), 1 << 17)
    shape = response(np.fft.rfftfreq(size, 1.0 / RATE)).astype(np.float32)
    return in_blocks(x, size, edge, edge, lambda spectrum, _: spectrum * shape)


def in_blocks(x, size, before, after, change):
    """Overlap-save: change (spectrum, channel) may smear a block by `before` and `after` frames."""
    count, hop = x.shape[-1], size - before - after
    channels = x.reshape(-1, count)
    out = np.zeros(channels.shape, dtype=np.float32)
    for index, channel in enumerate(channels):
        padded = np.concatenate([np.zeros(before, np.float32), channel, np.zeros(after + hop, np.float32)])
        for start in range(0, count, hop):
            block = padded[start : start + size]
            if not block.any():
                continue
            length = min(hop, count - start)
            made = np.fft.irfft(change(np.fft.rfft(block, size), index), size)
            out[index, start : start + length] = made[before : before + length]
    return out.reshape(x.shape)


def low_pass(f, cutoff, order=2):
    return 1.0 / np.sqrt(1.0 + (f / cutoff) ** (2 * order))


def high_pass(f, cutoff, order=2):
    ratio = (f / cutoff) ** order
    return ratio / np.sqrt(1.0 + ratio * ratio)


def bell(f, center, octaves, decibels):
    distance = np.log2(np.maximum(f, 1.0) / center) / (0.5 * octaves)
    return gain(decibels * np.exp(-0.5 * distance * distance))


def shelf(f, corner, decibels):
    """Raises or lowers what is above the corner. A low shelf is this with the overall gain moved."""
    return gain(decibels / (1.0 + (corner / np.maximum(f, 1.0)) ** 2))


def noise(random, count, response=None):
    x = random.standard_normal(count, dtype=np.float32)
    return x if response is None else filtered(x, response)


def fade_edges(x, start=0.0005, end=0.004):
    """Takes the click out of the beginning and end of a sound, in place."""
    a, b = min(frames(start), x.shape[-1] // 2), min(frames(end), x.shape[-1] // 2)
    if a > 0:
        x[..., :a] *= np.linspace(0, 1, a, dtype=np.float32)
    if b > 0:
        x[..., -b:] *= np.linspace(1, 0, b, dtype=np.float32)
    return x


def normalized(x, peak=1.0):
    return x * np.float32(peak / max(1e-9, np.abs(x).max()))
