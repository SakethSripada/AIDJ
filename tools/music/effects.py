"""Effects that work on a whole stem at once."""

import numpy as np

from basics import RATE, bell, fast_length, filtered, frames, high_pass, in_blocks, low_pass, random_for, smooth, times


def moving_filter(x, response, size=2048):
    """A zero-phase filter that changes over time. response (hertz, seconds) gives (moments, hertz)."""
    hop = size // 4
    count = x.shape[-1]
    window = np.hanning(size + 1)[:-1].astype(np.float32)
    padded = np.pad(x, ((0, 0), (size, size + hop)))
    out = np.zeros_like(padded)
    total = (padded.shape[-1] - size) // hop + 1
    f = np.fft.rfftfreq(size, 1 / RATE)
    batch = 1024
    for start in range(0, total, batch):
        index = np.arange(start, min(start + batch, total))
        blocks = np.lib.stride_tricks.sliding_window_view(padded, size, axis=1)[:, index * hop] * window
        if not blocks.any():
            continue
        moments = (index * hop - size / 2) / RATE
        spectra = np.fft.rfft(blocks, axis=2) * response(f, moments).astype(np.float32)
        blocks = np.fft.irfft(spectra, size, axis=2).astype(np.float32) * window
        for lane in range(4):  # every fourth block doesn't overlap, so it can be added at once
            some = blocks[:, lane::4]
            if some.shape[1]:
                a = (start + lane) * hop
                out[:, a : a + some.shape[1] * size] += some.reshape(x.shape[0], -1)
    return out[:, size : size + count] / np.float32(1.5)


def opening(points, low=False, resonance=2.0):
    """A response for moving_filter whose corner goes through (seconds, hertz), as a low-pass or high-pass."""
    seconds, corners = zip(*points)
    corners = np.log2(corners)

    def response(f, moments):
        corner = 2.0 ** np.interp(moments, seconds, corners)[:, None]
        ratio = np.maximum(f, 1.0)[None, :] / corner
        if low:
            ratio = 1 / ratio
        shape = 1 / np.sqrt(1 + ratio**6)
        return shape * (1 + (resonance - 1) * np.exp(-0.5 * (np.log2(ratio) / 0.18) ** 2))

    return response


def convolved(x, impulse):
    length = impulse.shape[-1]
    size = max(fast_length(4 * length), 1 << 16)
    spectra = np.fft.rfft(impulse, size)
    return in_blocks(x, size, length, 0, lambda spectrum, channel: spectrum * spectra[channel])


def reverb(x, seconds=1.8, before=0.018, dark=0.35, low_cut=220.0, seed="room"):
    """The sound of the room alone. `dark` is how long the highs last compared with the middle."""
    random = random_for("reverb", seed, seconds)
    count = frames(seconds * 1.3)
    t = times(count)
    impulse = np.zeros((2, count), dtype=np.float32)
    white = random.standard_normal((2, count), dtype=np.float32)
    shared = white.mean(axis=0, keepdims=True) * np.float32(np.sqrt(2))
    for center in (250, 500, 1000, 2000, 4000, 8000):
        life = seconds * (1.05 if center < 1500 else 1.0 - (1 - dark) * np.log2(center / 1000) / 3)
        # Rooms and plates are less wide at the top, and so are records.
        alike = np.float32(0.7 if center >= 4000 else 0.0)
        band = filtered(alike * shared + np.sqrt(1 - alike**2) * white, lambda f: bell(f, center, 1.0, 40) / 100)
        impulse += band * np.exp(-6.9 * t / life) * (1000 / center) ** 0.25
    impulse *= np.minimum(1, t / 0.012)
    for _ in range(14):  # the first echoes, from the walls
        at = frames(random.uniform(0.004, 0.06))
        impulse[random.integers(2), at] += random.choice([-1, 1]) * 5.0 * np.exp(-at / RATE / 0.04)
    impulse /= np.sqrt(np.sum(impulse**2, axis=1, keepdims=True))
    impulse = np.pad(impulse, ((0, 0), (frames(before), 0)))
    return convolved(filtered(x, lambda f: high_pass(f, low_cut) * low_pass(f, 9500)), impulse)


def delayed(x, seconds, feedback=0.45, repeats=6, low=350.0, high=4200.0, crossed=True):
    """The echoes alone, going from side to side if `crossed`."""
    source = filtered(x, lambda f: high_pass(f, low) * low_pass(f, high))
    out = np.zeros_like(x)
    for n in range(1, repeats + 1):
        shift = frames(seconds * n)
        if shift >= x.shape[1]:
            break
        echo = source[:, :-shift]
        if crossed:
            level = (1.0, 0.25) if n % 2 else (0.25, 1.0)
            echo = echo.mean(axis=0, keepdims=True) * np.array(level, dtype=np.float32)[:, None]
        out[:, shift:] += np.float32(feedback ** (n - 1)) * echo
    return out


def widened(x, seconds=0.013, amount=0.5):
    """Adds a copy a few milliseconds later with opposite signs, which disappears in mono."""
    shift = frames(seconds)
    side = np.zeros(x.shape[1], dtype=np.float32)
    side[shift:] = x[:, :-shift].mean(axis=0) * amount
    side = filtered(side, lambda f: high_pass(f, 300))
    return x + np.stack([side, -side])


def doubled(x, cents=8.0, seed="double"):
    """What a singer's second and third take do, from one take: copies to the left and the right that are never
    quite in time or in tune. Without the original."""
    count = x.shape[1]
    middle = filtered(x.mean(axis=0), lambda f: high_pass(f, 180))
    coarse = np.arange(0, count + 2048, 1024)
    out = np.zeros_like(x)
    for side in range(2):
        random = random_for("doubled", seed, side)
        wander = smooth(random.standard_normal(coarse.size + 64), 41)[32 : 32 + coarse.size]
        speed = wander / wander.std() * cents * np.log(2) / 1200  # how much faster or slower the copy runs
        late = np.cumsum(speed) * 1024 / RATE
        late = 0.021 + 0.004 * side + 0.012 * np.tanh((late - smooth(late, 201)) / 0.012)
        place = np.arange(count) - np.interp(np.arange(count), coarse, late) * RATE
        out[side] = np.interp(place, np.arange(count), middle, left=0.0)
    return out


def driven(x, amount):
    """Soft saturation that leaves quiet sound at its level."""
    return np.tanh(x * amount) / np.float32(amount)


def ducking(count, moments, depth=0.8, seconds=0.3, curve=1.6, attack=0.004):
    """The gain that a compressor keyed by the kick gives: down at each of the moments (in seconds), then up again."""
    level = np.ones(count, dtype=np.float32)
    length = frames(seconds)
    ramp = np.linspace(0, 1, length) ** curve
    dip = (1 - depth * (1 - ramp)).astype(np.float32)
    lead = frames(attack)
    dip = np.concatenate([np.linspace(1, dip[0], lead, dtype=np.float32), dip])
    for moment in moments:
        start = frames(moment) - lead
        a, b = max(start, 0), min(start + dip.size, count)
        if b > a:
            level[a:b] = np.minimum(level[a:b], dip[a - start : b - start])
    return level


def curve(count, points):
    """A gain that goes through (seconds, value), smoothly enough not to click."""
    seconds, values = zip(*points)
    coarse = np.interp(np.arange(count // 64 + 2) * 64 / RATE, seconds, values)
    return np.interp(np.arange(count), np.arange(coarse.size) * 64, smooth(coarse, 9)).astype(np.float32)
