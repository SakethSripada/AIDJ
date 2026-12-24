"""Loudness, tonal balance and limiting. Whatever the master does is done to all stems alike, so that
they still add up to the mix."""

import numpy as np

from basics import RATE, filtered, frames, gain, smooth

# Third-octave levels of loud club music, relative to the band at 1 kHz. It falls by about 5 dB per octave
# in power density from 100 Hz to 4 kHz and faster above (Pestana et al., "Spectral Characteristics of
# Popular Commercial Recordings 1950-2010", AES 2013), with the raised lows that dance music has.
CLUB = {
    40: 9.0,
    50: 12.0,
    63: 12.0,
    80: 9.5,
    100: 8.5,
    125: 7.0,
    160: 5.5,
    200: 4.5,
    250: 3.5,
    315: 3.0,
    400: 2.5,
    500: 1.5,
    630: 1.0,
    800: 0.5,
    1000: 0.0,
    1250: -0.5,
    1600: -1.0,
    2000: -1.5,
    2500: -2.0,
    3150: -2.5,
    4000: -3.5,
    5000: -4.5,
    6300: -5.5,
    8000: -7.0,
    10000: -8.5,
    12500: -11.0,
    16000: -17.0,
}

# The same for a finished lead vocal. Measured on songs in the real/ folder of which there is a version
# with the voice and one without.
VOICE = {
    40: -25,
    50: -22,
    63: -20,
    80: -17,
    100: -13,
    125: -10,
    160: -7,
    200: -2,
    250: 0,
    315: 1,
    400: 3,
    500: 3,
    630: 4,
    800: 3.5,
    1000: 1.5,
    1250: 1,
    1600: 1,
    2000: 0,
    2500: -1,
    3150: -1.5,
    4000: -2.5,
    5000: -3,
    6300: -3,
    8000: -4,
    10000: -4.5,
    12500: -7.5,
    16000: -14,
}


def weighted(x):
    """K-weighting of BS.1770, by its two biquads at 48 kHz evaluated at our frequencies."""

    def biquad(f, b, a):
        z = np.exp(-2j * np.pi * f / 48000)
        return np.abs((b[0] + b[1] * z + b[2] * z * z) / (1 + a[0] * z + a[1] * z * z))

    def response(f):
        head = biquad(f, (1.53512485958697, -2.69169618940638, 1.19839281085285), (-1.69065929318241, 0.73248077421585))
        return head * biquad(f, (1.0, -2.0, 1.0), (-1.99004745483398, 0.99007225036621))

    return filtered(x, response)


def block_loudness(x, seconds=0.4, step=0.1):
    """LUFS of every block of this length."""
    power = np.sum(weighted(x).astype(np.float64) ** 2, axis=0)
    total = np.concatenate([[0.0], np.cumsum(power)])
    starts = np.arange(0, max(1, x.shape[1] - frames(seconds) + 1), frames(step))
    ends = np.minimum(starts + frames(seconds), x.shape[1])
    return -0.691 + 10 * np.log10((total[ends] - total[starts]) / frames(seconds) + 1e-12)


def integrated_loudness(x):
    blocks = block_loudness(x)
    blocks = blocks[blocks > -70]
    mean = lambda values: 10 * np.log10(np.mean(10 ** (values / 10)))
    return float(mean(blocks[blocks > mean(blocks) - 10])) if blocks.size else -70.0


def third_octaves(x):
    """Decibels in each band of CLUB, relative to 1 kHz."""
    size = 8192
    blocks = x[:, : x.shape[1] // size * size].reshape(2, -1, size)[:, ::2] * np.hanning(size).astype(np.float32)
    power = np.mean(np.abs(np.fft.rfft(blocks, axis=2)) ** 2, axis=(0, 1))
    f = np.fft.rfftfreq(size, 1 / RATE)
    density = np.concatenate([[0.0], np.cumsum(power)])
    edges = np.concatenate([[0.0], f + f[1] / 2])
    levels = {}
    for center in CLUB:
        low, high = np.interp([center * 2 ** (-1 / 6), center * 2 ** (1 / 6)], edges, density)
        levels[center] = 10 * np.log10(high - low + 1e-12)
    return {center: float(level - levels[1000]) for center, level in levels.items()}


def balance(loud_part, amount=0.75, cut=8.0, boost=5.0, target=CLUB):
    """A gentle equalizer that brings a mix part of the way toward the target."""
    measured = third_octaves(loud_part)
    centers = np.log2(list(target))
    off = np.array([target[c] - measured[c] for c in target])
    off -= np.average(off, weights=[1 if 100 <= c <= 8000 else 0.2 for c in target])
    correction = np.clip(smooth(off, 5) * amount, -cut, boost)
    return lambda f: gain(np.interp(np.log2(np.maximum(f, 1)), centers, correction))


def sliding(function, x, window):
    """Minimum or maximum over `window` samples from each one on, by doubling."""
    done, out = 1, x
    while done < window:
        step = min(done, window - done)
        out = function(out, np.concatenate([out[step:], np.repeat(out[-1:], step)]))
        done += step
    return out


def oversampled_peaks(x):
    """For each sample the highest level between it and the next, at four times the rate."""
    peaks = np.abs(x).max(axis=0)
    size = 1 << 18
    for start in range(0, x.shape[1], size - 512):
        block = x[:, start : start + size]
        spectrum = np.fft.rfft(block, size)
        wide = np.zeros((2, size * 2 + 1), dtype=spectrum.dtype)
        wide[:, : spectrum.shape[1]] = spectrum
        fine = np.abs(np.fft.irfft(wide, size * 4)).max(axis=0) * 4
        fine = fine.reshape(-1, 4).max(axis=1)[: block.shape[1]]
        a = 0 if start == 0 else 256
        peaks[start + a : start + fine.size] = np.maximum(peaks[start + a : start + fine.size], fine[a:])
    return peaks


def limiter_gain(x, ceiling=0.89, ahead=0.002, hold=0.008, release=0.07):
    """Never over the ceiling: down before a peak arrives, held a moment, then slowly back up."""
    step = 64
    needed = np.minimum(1.0, ceiling / np.maximum(oversampled_peaks(x), 1e-9)).astype(np.float32)
    count, look = needed.size, frames(ahead)
    needed = np.pad(needed, (0, -count % step + 2 * step), constant_values=1.0)
    # The lowest gain needed from now until the look-ahead is over, in steps, with everything rounded down.
    coming = sliding(np.minimum, needed, look + step).reshape(-1, step).min(axis=1)
    held = sliding(np.minimum, coming[::-1], max(1, frames(hold) // step))[::-1]
    back = 1 - np.exp(-step / RATE / release)
    level, levels = 1.0, np.empty(held.size, dtype=np.float32)
    for i, most in enumerate(held.tolist()):
        level = min(most, level + (1 - level) * back)
        levels[i] = level
    # An average over the look-ahead turns the steps into slopes that are down when the peak arrives.
    fine = np.concatenate([np.repeat(levels[:1], look), np.repeat(levels, step)[:count]])
    total = np.concatenate([[0.0], np.cumsum(fine, dtype=np.float64)])
    return ((total[look + 1 :] - total[1:-look]) / look).astype(np.float32)


def glue(x, threshold=-14.0, ratio=1.8, seconds=0.12):
    """The slow gain of a bus compressor that hears less of the bass."""
    step = 64
    heard = filtered(x, lambda f: 1 / (1 + (90 / np.maximum(f, 1)) ** 2))
    power = np.mean(np.square(heard[:, : x.shape[1] // step * step]).reshape(2, -1, step), axis=(0, 2))
    level = 10 * np.log10(smooth(power, int(seconds * RATE / step)) + 1e-10)
    over = np.maximum(level - threshold, 0) * (1 - 1 / ratio)
    fine = np.interp(np.arange(x.shape[1]), (np.arange(over.size) + 0.5) * step, -over)
    return gain(fine).astype(np.float32)


def finish(stems, loud_part, loudness=-8.5, amount=0.75):
    """Turns raw stems into finished ones, in place. loud_part is a slice of frames, the main drop.
    Returns what it had to do, which should be little if the song is mixed well."""
    raw = sum(stems.values())
    equalizer = balance(raw[:, loud_part], amount)
    for name in stems:
        stems[name] = filtered(stems[name], lambda f: equalizer(f) * f**4 / (f**4 + 24.0**4))
    mix = sum(stems.values())
    level = lambda x: integrated_loudness(x[:, loud_part])
    first = np.float32(gain(-12 - level(mix)))
    together = glue(mix * first) * first
    mix *= together
    push = loudness - level(mix)
    for _ in range(3):  # the limiter takes some loudness away, so push again
        limited = mix[:, loud_part] * np.float32(gain(push))
        push += 0.9 * (loudness - integrated_loudness(limited * limiter_gain(limited)))
        push = min(push, loudness - level(mix) + 5)
    mix *= np.float32(gain(push))
    limiting = limiter_gain(mix)
    for stem in stems.values():
        stem *= together * np.float32(gain(push)) * limiting
    correction = 20 * np.log10(equalizer(np.array(list(CLUB))))
    held = 20 * np.log10(limiting[loud_part])
    return (
        f"equalizer {correction.min():.1f} to {correction.max():.1f} dB, limiter {held.mean():.1f} dB on average "
        f"and {held.min():.1f} at most, compressor {20 * np.log10(together[loud_part] / first).mean():.1f}"
    )
