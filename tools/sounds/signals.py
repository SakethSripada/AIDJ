"""What everybody in the room turns around for: horn, siren, and a record that is stopped by hand."""

import numpy as np
from tones import between, frames, gliding, pasted, phase_of, saw, seconds_of

from basics import RATE, bell, fade_edges, filtered, hertz, high_pass, low_pass, noise, normalized, random_for, stereo, times
from drums import clap, hat, kick
from effects import delayed, driven, reverb

HORN = (466.2, 554.4, 622.3)                    # its three trumpets, which are never quite in tune


def blast(random, seconds):
    """The pressure takes a moment to come up and goes at once, and the pitch goes with it."""
    count = frames(seconds)
    t = times(count)
    pressure = np.minimum(1, t / 0.018) * np.clip((seconds - t) / 0.035, 0, 1)
    out = np.zeros((2, count), dtype=np.float32)
    for index, tune in enumerate(HORN):
        for detune in (-0.004, 0.005):
            flutter = 1 + 0.0025 * np.sin(2 * np.pi * (31 + 3 * index) * t + random.random() * 6)
            pitch = tune * (1 + detune) * (0.93 + 0.07 * pressure**0.5) * flutter
            out += stereo(saw(pitch.astype(np.float64), random.random(), darkness=0.75), 0.5 * (index - 1) + detune * 40)
    air = noise(random, count, lambda f: bell(f, 3000, 2.5, 0)) * 0.25
    # The bell of the horn: little below 400 Hz, a hard edge at 1 and 2.6 kHz.
    shape = lambda f: high_pass(f, 380, 2) * low_pass(f, 7500, 2) * bell(f, 1050, 0.9, 7) * bell(f, 2600, 1.0, 6)
    return driven(normalized(filtered(out + air, shape) * pressure.astype(np.float32)), 2.6)


def air_horn():
    """Two short and a long one, as on a sound system."""
    random = random_for("air horn")
    count = frames(3.0)
    out = pasted(count, *((moment, blast(random, length)) for moment, length in ((0, 0.13), (0.19, 0.13), (0.38, 1.0))))
    out += 0.3 * delayed(out, 0.25, feedback=0.45, repeats=5, low=500, high=3800)
    out += 0.22 * normalized(reverb(out, 1.1, seed="horn"))
    return fade_edges(out * between(count, (0, 1), (0.6, 1), (1, 0)).astype(np.float32), 0.0005, 0.02)


def siren(beats):
    """The siren box of a dub sound system: an oscillator turned up and down twice a bar, into an echo."""
    count = frames(seconds_of(beats))
    beat = np.arange(count) / RATE / seconds_of(1)
    playing = 0.62 * count
    turn = 0.5 - 0.5 * np.cos(np.pi * beat)
    pitch = 520 * 2 ** (1.15 * turn)
    x = saw(pitch, odd_only=True) + 0.25 * np.sin(2 * np.pi * phase_of(pitch / 2))
    x = filtered(x.astype(np.float32), lambda f: high_pass(f, 300) * low_pass(f, 3600, 2) * bell(f, 1300, 1.2, 5))
    x *= np.clip((playing - np.arange(count)) / frames(0.03), 0, 1) * np.minimum(1, times(count) / 0.005)
    out = stereo(normalized(x))
    out += 0.55 * delayed(out, seconds_of(0.75), feedback=0.6, repeats=9, low=450, high=2600)
    return fade_edges(out * between(count, (0, 1), (0.8, 1), (1, 0)).astype(np.float32), 0.001, 0.02)


def groove(random):
    """Something on the record that can be stopped: drums and a chord."""
    beat = seconds_of(1)
    count = frames(4 * beat)
    drum, hands, tick = kick(random, 52.0), clap(random), hat(random, 0.03)
    parts = [(b * beat, 0.9 * drum) for b in range(4)] + [(b * beat, 0.5 * hands) for b in (1, 3)] + [((b + 0.5) * beat, 0.35 * tick) for b in range(4)]
    chord = sum(saw(np.full(count, hertz(note)), random.random()) for note in (45, 52, 55, 60, 64))
    chord = filtered(chord, lambda f: low_pass(f, 1500, 1) * high_pass(f, 90))
    return pasted(count, *parts, (0, stereo(normalized(chord) * 0.4)))


def vinyl_stop():
    """A hand on the platter: the record comes to rest within a beat and a half."""
    random = random_for("vinyl stop")
    count, stopping = frames(1.1), frames(0.72)
    record = groove(random)
    rate = np.zeros(count)
    rate[:stopping] = (1 - np.arange(stopping) / stopping) ** 1.35
    place = np.cumsum(rate)
    out = np.stack([np.interp(place, np.arange(record.shape[1]), side) for side in record])

    # A needle hears speed, not place, so a slow record is a quiet one. Then the rumble and dust of the groove.
    out *= np.minimum(1, rate * 3)
    dust = noise(random, count, lambda f: bell(f, 2200, 3, 0) * low_pass(f, 7000)) * np.clip(rate, 0, 1) ** 0.7
    out += stereo(normalized(dust) * 0.07)
    thump = np.sin(2 * np.pi * phase_of(gliding(frames(0.12), (0, 95), (1, 45)))) * np.exp(-times(frames(0.12)) / 0.03)
    out += pasted(count, (stopping / RATE, stereo(thump * 0.22)))
    return fade_edges(out.astype(np.float32), 0.0005, 0.01)
