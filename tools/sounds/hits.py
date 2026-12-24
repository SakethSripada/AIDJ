"""What lands on a beat: impacts, drops of the sub, claps and a crash."""

import numpy as np
from tones import between, frames, gliding, pasted, phase_of, seconds_of

from basics import bell, fade_edges, filtered, high_pass, low_pass, noise, normalized, random_for, stereo, times
from drums import clap, cymbal, swept_sine
from effects import driven, reverb


def boom(seconds, low, high, fall):
    """The body of an impact. The third harmonic lets small speakers hear it too."""
    t = times(frames(seconds))
    x = swept_sine(t, low, high, fall) + 0.12 * swept_sine(t, 3 * low, 3 * high, fall)
    return driven(x * np.exp(-t / (seconds * 0.3)), 2.2) * np.minimum(1, t / 0.0015)


def impact(name, seconds, low, high, fall, bright, room):
    random = random_for(name)
    count = frames(seconds)
    t = times(count)
    crack = noise(random, count, lambda f: high_pass(f, 300) * low_pass(f, bright, 1)) * (np.exp(-t / 0.012) + 0.25 * np.exp(-t / 0.12))
    dust = np.stack([noise(random, count, lambda f: high_pass(f, 220) * low_pass(f, bright * 0.5, 1)) for _ in range(2)]) * np.exp(-t / 0.3)
    top = stereo(normalized(crack)) * 0.55 + normalized(dust) * 0.45
    space = reverb(pasted(count, (0, top)), room, before=0.012, dark=0.3, low_cut=180, seed=name)
    out = stereo(normalized(boom(seconds, low, high, fall))) + top + 1.3 * normalized(space)
    return fade_edges((out * between(count, (0, 1), (0.6, 1), (1, 0)) ** 1.5).astype(np.float32), 0.0002, 0.01)


def crash():
    random = random_for("crash")
    x = cymbal(random, length=1.1, low=2600.0)
    x += 0.35 * normalized(noise(random, x.shape[1], lambda f: bell(f, 480, 2.0, 0)) * np.exp(-times(x.shape[1]) / 0.05))
    return fade_edges(x[:, : frames(3.2)] * between(frames(3.2), (0, 1), (0.6, 1), (1, 0)).astype(np.float32), 0.0005, 0.05)


def sub_drop(beats):
    """A sine that falls from where it is felt in the chest to where only the big speakers are left."""
    count = frames(seconds_of(beats))
    x = np.sin(2 * np.pi * phase_of(gliding(count, (0, 118), (0.12, 72), (1, 29))))
    x = driven(x, 1.4) * between(count, (0, 1), (0.45, 0.95), (1, 0)) ** 1.3
    return fade_edges(stereo(x), 0.003, 0.02)


def dry_clap():
    return clap(random_for("clap"), tone=1350.0, length=0.12, spread=0.5)


def big_clap():
    """Three claps that aren't quite together, in a hall."""
    random = random_for("clap", "big")
    count = frames(2.2)
    hands = pasted(count, *((moment, clap(random, tone, 0.14, 0.7) * level) for moment, tone, level in ((0, 1200, 1.0), (0.004, 1650, 0.7), (0.009, 950, 0.6))))
    hands += pasted(count, (0, stereo(filtered(swept_sine(times(frames(0.12)), 170, 260, 0.02), lambda f: high_pass(f, 90)) * np.exp(-times(frames(0.12)) / 0.03)))) * 0.35
    out = hands + 0.9 * normalized(reverb(hands, 1.5, dark=0.45, low_cut=300, seed="clap"))
    return fade_edges((out * between(count, (0, 1), (0.5, 1), (1, 0))).astype(np.float32), 0.0002, 0.02)
