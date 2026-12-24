"""How loud, how low and how wide a mix is over time."""

from dataclasses import dataclass

import numpy as np
from scipy import signal

STEP = 0.1  # seconds between two points of every curve
LOW = 120.0  # hertz; below it is the kick and the bass
SILENT = -70.0


def decibels(power, floor=1e-12):
    return 10 * np.log10(np.maximum(power, floor))


def weighted(sound):
    """K-weighting of ITU-R BS.1770, for any sample rate."""
    tangent = np.tan(np.pi * 1681.974450955533 / sound.rate)
    high, middle, q = (
        10 ** (3.999843853973347 / 20),
        10 ** (3.999843853973347 / 20 * 0.4996667741545416),
        0.7071752369554196,
    )
    scale = 1 + tangent / q + tangent * tangent
    shelf = [
        (high + middle * tangent / q + tangent * tangent) / scale,
        2 * (tangent * tangent - high) / scale,
        (high - middle * tangent / q + tangent * tangent) / scale,
        1.0,
        2 * (tangent * tangent - 1) / scale,
        (1 - tangent / q + tangent * tangent) / scale,
    ]
    tangent, q = np.tan(np.pi * 38.13547087602444 / sound.rate), 0.5003270373238773
    scale = 1 + tangent / q + tangent * tangent
    cut = [1.0, -2.0, 1.0, 1.0, 2 * (tangent * tangent - 1) / scale, (1 - tangent / q + tangent * tangent) / scale]
    return signal.sosfilt([shelf, cut], sound.samples, axis=1)


def powers(x, rate, seconds):
    """Mean power around each point of the curves, in windows of this length that the ends cut short."""
    total = np.concatenate([[0.0], np.cumsum(np.square(x, dtype=np.float64))])
    centers = np.arange(0, len(x) / rate, STEP) * rate
    a = np.clip(centers - seconds * rate / 2, 0, len(x)).astype(np.int64)
    b = np.clip(centers + seconds * rate / 2, 1, len(x)).astype(np.int64)
    return (total[b] - total[a]) / np.maximum(b - a, 1)


def true_peak(sound):
    """The highest level between the samples, at four times the rate, in dBTP."""
    highest = 0.0
    block, edge = 1 << 18, 64
    for start in range(0, sound.samples.shape[1], block):
        a = max(0, start - edge)
        fine = signal.resample_poly(sound.samples[:, a : start + block + edge], 4, 1, axis=1)
        highest = max(highest, float(np.abs(fine[:, (start - a) * 4 : (start - a + block) * 4]).max()))
    return float(decibels(highest**2))


@dataclass
class Loudness:
    momentary: np.ndarray  # LUFS over 0.4 s, at every STEP
    short: np.ndarray  # over 3 s
    integrated: float
    range: float  # LU, by EBU Tech 3342
    peak: float  # dBTP


def loudness(sound):
    heard = weighted(sound)
    over = lambda seconds: -0.691 + decibels(sum(powers(x, sound.rate, seconds) for x in heard), 1e-10)
    momentary, short = over(0.4), over(3.0)
    mean = lambda values: float(decibels(np.mean(10 ** (values / 10)))) if values.size else SILENT
    above = lambda values, below: values[(values > SILENT) & (values > mean(values[values > SILENT]) - below)]
    lasting = above(short, 20)
    spread = float(np.diff(np.percentile(lasting, [10, 95]))[0]) if lasting.size else 0.0
    return Loudness(momentary, short, mean(above(momentary, 10)), spread, true_peak(sound))


@dataclass
class Lows:
    level: np.ndarray  # dBFS below LOW over 0.4 s
    likeness: np.ndarray  # -1 to 1 between left and right, 1 where there is hardly any bass


@dataclass
class Width:
    likeness: np.ndarray  # correlation of left and right over 0.4 s
    side: np.ndarray  # decibels of the side against the middle, everything above LOW
    lean: np.ndarray  # decibels by which the right is louder


def compared(left, right, rate, floor=1e-7):
    """The powers of both, and how alike they are: 1 is mono, 0 unrelated, -1 canceled in mono."""
    a, b = powers(left, rate, 0.4), powers(right, rate, 0.4)
    # The product of two signals follows from the powers of their sum and difference.
    product = (powers(left + right, rate, 0.4) - powers(left - right, rate, 0.4)) / 4
    return a, b, np.where(a + b > 2 * floor, product / np.sqrt(np.maximum(a * b, 1e-30)), 1.0).clip(-1, 1)


def lows(sound):
    shape = signal.butter(4, LOW, output="sos", fs=sound.rate)
    a, b, likeness = compared(*signal.sosfiltfilt(shape, sound.samples, axis=1), sound.rate)
    return Lows(decibels((a + b) / 2), likeness)


def width(sound):
    shape = signal.butter(2, LOW, "highpass", output="sos", fs=sound.rate)
    left, right = signal.sosfiltfilt(shape, sound.samples, axis=1)
    a, b, likeness = compared(left, right, sound.rate)
    side = decibels(powers(left - right, sound.rate, 0.4)) - decibels(powers(left + right, sound.rate, 0.4))
    loud = a + b > 1e-7
    return Width(likeness, np.where(loud, side.clip(-40, 20), -40), np.where(loud, decibels(b) - decibels(a), 0))
