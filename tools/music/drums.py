"""Drums and cymbals, each made once per song in a few variations that are then played like samples."""

import numpy as np

from basics import bell, fade_edges, filtered, frames, high_pass, low_pass, noise, normalized, random_for, stereo, times


def swept_sine(t, low, high, fall, start=0.0):
    """A sine whose frequency drops from `high` to `low`. The phase is the exact integral."""
    return np.sin(2 * np.pi * (low * t + (high - low) * fall * (1 - np.exp(-t / fall))) + start)


def kick(random, tune=50.0, length=0.32, punch=230.0, click=0.35, drive=1.4, knock=0.0):
    t = times(frames(length * 1.9))
    body = swept_sine(t, tune, punch, 0.028) + 0.35 * swept_sine(t, tune, punch * 9, 0.0035)
    level = np.minimum(1, np.exp(-(t - length * 0.45) / (length * 0.32)))
    x = np.tanh(body * level * (1 + drive)) / np.tanh(1 + drive)
    x += click * noise(random, t.size, lambda f: bell(f, 3800, 2.6, 0)) * np.exp(-t / 0.0028) * 1.4
    if knock:
        x += knock * swept_sine(t, 180, 420, 0.02) * np.exp(-t / 0.05)
    return stereo(normalized(fade_edges(x, 0.0003, 0.03)))


def snare(random, tune=188.0, snap=0.8, length=0.16, bright=6500.0, crack=0.5):
    t = times(frames(length * 3.2))
    shell = swept_sine(t, tune, tune * 1.9, 0.011) * np.exp(-t / 0.075)
    shell += 0.55 * swept_sine(t, tune * 1.72, tune * 2.6, 0.01) * np.exp(-t / 0.05)
    out = stereo(shell)
    rattle = lambda f: high_pass(f, 900) * low_pass(f, bright, 1) * bell(f, 4200, 3, 5)
    middle = noise(random, t.size, rattle)
    for side in range(2):
        wires = 0.88 * middle + 0.47 * noise(random, t.size, rattle)
        out[side] += snap * wires * (np.exp(-t / (length * 0.42)) + 0.25 * np.exp(-t / length)) * 0.55
    out += crack * noise(random, t.size, lambda f: bell(f, 2300, 1.6, 0)) * np.exp(-t / 0.005)
    return normalized(fade_edges(np.tanh(1.3 * out), 0.0003, 0.02))


def clap(random, tone=1250.0, length=0.13, spread=0.6):
    """Several hands: three quick bursts and then the room."""
    t = times(frames(length * 4))
    bursts = np.zeros(t.size, dtype=np.float32)
    for moment, level in ((0.0, 0.6), (0.0105, 0.75), (0.0215, 0.9)):
        bursts += level * np.where(t >= moment, np.exp(-(t - moment) / 0.0045), 0)
    bursts += np.where(t >= 0.031, np.exp(-(t - 0.031) / (length * 0.55)), 0)
    shape = lambda f: high_pass(f, tone * 0.62, 3) * low_pass(f, 7500, 1) * bell(f, tone, 1.1, 9)
    middle = noise(random, t.size, shape)
    out = np.stack([middle * (1 - spread / 2) + spread * noise(random, t.size, shape) for _ in range(2)])
    return normalized(fade_edges(np.tanh(out * bursts * 0.9), 0.0003, 0.03))


def metal(random, count, brightness):
    """The clangor of a cymbal: squares that have nothing to do with each other, and noise."""
    t = times(count)
    x = np.zeros(count, dtype=np.float32)
    for f in (205.3, 304.4, 369.6, 522.7, 540.0, 800.6):
        x += np.sign(np.sin(2 * np.pi * f * brightness * 1.9 * t + random.random() * 7))
    return x * 0.25


def hat(random, length=0.035, bright=1.0, air=0.5):
    count = frames(length * 7)
    t = times(count)
    shape = lambda f: high_pass(f, 7000 * bright, 3) * low_pass(f, 11500, 2)
    ring = noise(random, count, shape) * air + filtered(metal(random, count, bright), shape) * (1 - air) * 1.6
    side = noise(random, count, shape) * 0.12
    level = np.exp(-t / length)
    return normalized(fade_edges(np.stack([(ring + side) * level, (ring - side) * level]), 0.0002, 0.006))


def cymbal(random, length=1.4, low=3200.0, ping=0.0):
    count = frames(length * 3)
    t = times(count)
    out = []
    bow = noise(random, count, lambda f: high_pass(f, low, 2) * low_pass(f, 13500, 2))
    for _ in range(2):
        hiss = noise(random, count, lambda f: high_pass(f, low, 2) * low_pass(f, 13500, 2))
        clang = filtered(metal(random, count, 1.37), lambda f: high_pass(f, low, 2) * low_pass(f, 12500, 2))
        out.append((hiss * 0.4 + bow * 0.7 + clang * 0.5) * (np.exp(-t / length) + 0.7 * np.exp(-t / 0.05)))
    out = np.stack(out)
    if ping:
        for f in (3270.0, 4310.0, 5480.0):
            out += (ping * np.sin(2 * np.pi * f * t) * np.exp(-t / 0.18)).astype(np.float32)
    return normalized(fade_edges(out, 0.0006, 0.1))


def skin(random, tune=200.0, length=0.16, slap=0.2, pan=0.0):
    """A conga, bongo or tom."""
    t = times(frames(length * 5))
    x = swept_sine(t, tune, tune * 1.35, 0.018) * np.exp(-t / length)
    x += 0.35 * np.sin(2 * np.pi * tune * 1.59 * t) * np.exp(-t / (length * 0.4))
    x += 0.18 * np.sin(2 * np.pi * tune * 2.14 * t) * np.exp(-t / (length * 0.3))
    x += slap * 2 * noise(random, t.size, lambda f: bell(f, 2600, 2.5, 0)) * np.exp(-t / 0.006)
    return stereo(normalized(fade_edges(x, 0.0004, 0.02)), pan)


def shaker(random, length=0.045, tone=7800.0, pan=0.25):
    t = times(frames(length * 5))
    level = np.minimum(1, t / (length * 0.4)) * np.exp(-np.maximum(t - length * 0.4, 0) / (length * 0.55))
    return stereo(normalized(fade_edges(noise(random, t.size, lambda f: bell(f, tone, 1.8, 0)) * level)), pan)


def rim(random, tune=1720.0, pan=-0.2):
    t = times(frames(0.12))
    x = np.sin(2 * np.pi * tune * t) * np.exp(-t / 0.011) + 0.7 * np.sin(2 * np.pi * tune * 0.29 * t) * np.exp(
        -t / 0.016
    )
    x += 0.4 * noise(random, t.size, lambda f: high_pass(f, 1500)) * np.exp(-t / 0.002)
    return stereo(normalized(fade_edges(np.tanh(1.5 * x))), pan)


def cowbell(random, tune=562.0, pan=0.3):
    t = times(frames(0.4))
    x = np.sign(np.sin(2 * np.pi * tune * t)) + np.sign(np.sin(2 * np.pi * tune * 1.503 * t))
    x = filtered(x.astype(np.float32), lambda f: bell(f, tune * 1.6, 2.2, 0) * low_pass(f, 9000))
    return stereo(normalized(fade_edges(x * (np.exp(-t / 0.018) + 0.35 * np.exp(-t / 0.09)))), pan)


def tambourine(random, pan=0.35):
    t = times(frames(0.28))
    x = noise(random, t.size, lambda f: bell(f, 8800, 1.4, 0))
    x *= np.exp(-t / 0.02) + 0.4 * np.exp(-np.maximum(t - 0.03, 0) / 0.05) * (t > 0.03)
    return stereo(normalized(fade_edges(x)), pan)


class Kit:
    """Names to sounds. Each has a few takes, which are played in turn."""

    def __init__(self, seed, **makers):
        self.takes = {}
        for name, (maker, options) in makers.items():
            self.takes[name] = []
            for take in range(1 if maker is kick else 5):
                random = random_for(seed, name, take)
                changed = {
                    k: v * random.uniform(0.88, 1.14) if k == "length" and maker is not kick else v
                    for k, v in options.items()
                }
                self.takes[name].append(maker(random, **changed))
        self.turn = dict.fromkeys(self.takes, 0)

    def next(self, name):
        takes = self.takes[name]
        self.turn[name] += 1
        return takes[self.turn[name] % len(takes)]
