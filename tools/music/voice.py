"""A singing and speaking voice: a glottal source through moving formants, with consonants of noise.

A phrase is written as syllables, 'h-ow-l-d:a4:1 -:.5', which is phonemes, pitch and beats. As a singer
does, the vowel falls on the beat and the consonants before it come early."""

from dataclasses import dataclass

import numpy as np

from basics import RATE, bell, frames, hertz, midi_of, random_for, smooth
from effects import moving_filter

STEP = 0.004  # seconds between two states of the mouth

VOWELS = {
    "aa": (730, 1090, 2440),
    "ae": (660, 1720, 2410),
    "ah": (640, 1190, 2390),
    "ao": (570, 840, 2410),
    "eh": (530, 1840, 2480),
    "ih": (390, 1990, 2550),
    "iy": (270, 2290, 3010),
    "uh": (440, 1020, 2240),
    "uw": (300, 870, 2240),
    "er": (490, 1350, 1690),
}
GLIDES = {"ay": ("aa", "ih"), "ey": ("eh", "iy"), "ow": ("ao", "uw"), "aw": ("aa", "uw"), "oy": ("ao", "ih")}
# formants, loudness of the voice, seconds
SONORANTS = {
    "m": ((250, 900, 2200), 0.28, 0.07),
    "n": ((250, 1500, 2500), 0.3, 0.06),
    "ng": ((250, 2000, 2600), 0.3, 0.07),
    "l": ((360, 1100, 2600), 0.5, 0.055),
    "r": ((350, 1200, 1600), 0.5, 0.06),
    "w": ((300, 650, 2200), 0.45, 0.06),
    "y": ((270, 2300, 3000), 0.5, 0.05),
}
# center and width in octaves of the noise, its loudness, loudness of the voice, seconds
FRICATIVES = {
    "s": (7200, 0.9, 0.30, 0.0, 0.10),
    "z": (6900, 0.9, 0.16, 0.35, 0.07),
    "sh": (3600, 1.1, 0.30, 0.0, 0.10),
    "f": (6500, 3.0, 0.09, 0.0, 0.08),
    "v": (5000, 3.0, 0.05, 0.35, 0.05),
    "th": (6000, 3.0, 0.07, 0.0, 0.07),
    "dh": (5000, 3.0, 0.05, 0.4, 0.04),
    "h": (1800, 3.0, 0.10, 0.0, 0.06),
}
# center and width of the burst, its loudness, closure, breath after it
STOPS = {
    "p": (1200, 3.0, 0.30, 0.045, 0.035),
    "t": (4800, 1.6, 0.45, 0.04, 0.04),
    "k": (2100, 1.6, 0.40, 0.045, 0.045),
    "b": (900, 3.0, 0.22, 0.035, 0.0),
    "d": (3800, 2.0, 0.28, 0.03, 0.0),
    "g": (1900, 1.8, 0.28, 0.035, 0.0),
    "ch": (3500, 1.2, 0.45, 0.04, 0.07),
    "jh": (3300, 1.4, 0.32, 0.035, 0.02),
}


@dataclass(frozen=True)
class Singer:
    size: float = 1.16  # formants compared with an average man; about 1.16 for a woman
    breath: float = 0.035
    vibrato: float = 32.0  # cents
    glide: float = 0.055  # seconds from one pitch to the next
    fall: float = 0.0  # semitones that each syllable drops, for speech
    tilt: float = 1.0  # 1 is a full voice, higher is softer
    legato: float = 0.94


ALTO = Singer()
SOPRANO = Singer(size=1.2, breath=0.05, vibrato=38)
TENOR = Singer(size=1.02, vibrato=24, tilt=0.9)
RAPPER = Singer(size=0.98, vibrato=0, glide=0.03, fall=2.2, tilt=0.8, legato=0.8, breath=0.03)
TALKER = Singer(size=1.0, vibrato=0, glide=0.03, fall=1.5, tilt=1.1, legato=0.85)
CHOPPED = Singer(size=1.35, vibrato=0, glide=0.05, breath=0.03)
WHISPERY = Singer(size=1.18, breath=0.14, vibrato=14, tilt=1.35)


def parse(text):
    """[(phonemes, midi, beats)], with no phonemes for a rest."""
    notes = []
    for word in text.split():
        parts = word.split(":")
        if parts[0] == "-":
            notes.append(([], None, float(parts[1])))
        else:
            notes.append((parts[0].split("-"), midi_of(parts[1]), float(parts[2])))
    return notes


class Mouth:
    """What each part of the voice does at every step of the phrase."""

    def __init__(self, count):
        self.formants = np.zeros((count, 3))
        self.voice = np.zeros(count)
        self.air = np.zeros(count)
        self.hiss = {}
        self.count = count

    def at(self, seconds):
        return int(np.clip(round(seconds / STEP), 0, self.count))

    def shape(self, start, end, formants, voice):
        a, b = self.at(start), self.at(end)
        self.formants[a:] = formants
        self.voice[a:b] = voice

    def noise(self, start, end, center, width, level):
        a, b = self.at(start), max(self.at(end), self.at(start) + 2)
        self.hiss.setdefault((center, width), np.zeros(self.count))[a:b] = level


def consonant(mouth, name, start, vowel):
    """Puts one consonant at `start` and returns when it is over."""
    if name in SONORANTS:
        formants, level, length = SONORANTS[name]
        mouth.shape(start, start + length, formants, level)
        return start + length
    if name in FRICATIVES:
        center, width, level, voice, length = FRICATIVES[name]
        mouth.shape(start, start + length, vowel, voice)
        mouth.noise(start, start + length, center, width, level)
        return start + length
    center, width, level, closed, breath = STOPS[name]
    mouth.shape(start, start + closed, vowel, 0.08 if name in "bdg" else 0.0)
    burst = start + closed
    mouth.noise(burst, burst + 0.012, center, width, level)
    if breath:
        mouth.noise(burst + 0.012, burst + 0.012 + breath, center * 0.9, width + 1, level * 0.22)
    return burst + 0.012 + breath


def duration(name):
    if name in SONORANTS:
        return SONORANTS[name][2]
    if name in FRICATIVES:
        return FRICATIVES[name][4]
    return STOPS[name][3] + 0.012 + STOPS[name][4]


def sing(text, beat_seconds, singer=ALTO, seed=0, transpose=0):
    """Returns (mono sound, seconds before the first beat that it starts, [(beat, beats, syllable)])."""
    notes = parse(text)
    random = random_for("voice", text, singer, seed)
    before = 0.35
    total = before + sum(beats for _, _, beats in notes) * beat_seconds + 0.6
    count = int(total / STEP) + 1
    mouth = Mouth(count)
    pitch = np.full(count, np.nan)
    held = np.zeros(count)
    spans, beat = [], 0.0

    for phonemes, midi, beats in notes:
        if phonemes:
            vowel_at = next(i for i, p in enumerate(phonemes) if p in VOWELS or p in GLIDES)
            first, last = GLIDES.get(phonemes[vowel_at], (phonemes[vowel_at],) * 2)
            start = before + beat * beat_seconds
            if beat:
                start += random.normal(0, 0.006)
            end = start + max(beats * beat_seconds * singer.legato - 0.02, 0.09)
            onset = phonemes[:vowel_at]
            coda = phonemes[vowel_at + 1 :]
            voice_end = max(start + 0.05, end - sum(map(duration, coda)))
            moment = start - sum(map(duration, onset))
            pitch[mouth.at(moment) :] = midi + transpose
            for name in onset:
                moment = consonant(mouth, name, moment, VOWELS[first])
            mouth.shape(start, voice_end, VOWELS[first], 1.0)
            a, b = mouth.at(start + 0.35 * (voice_end - start)), mouth.at(voice_end)
            mouth.formants[a:] = VOWELS[last]
            way = np.linspace(0, 1, b - a)[:, None] ** 1.5
            mouth.formants[a:b] = (1 - way) * np.array(VOWELS[first]) + way * np.array(VOWELS[last])
            a, b = mouth.at(start), mouth.at(voice_end)
            held[a:b] = np.arange(b - a) * STEP
            mouth.voice[a:b] *= 1 - 0.25 * np.linspace(0, 1, b - a) ** 2
            pitch[a:b] -= singer.fall * np.linspace(-0.4, 1, b - a)
            moment = voice_end
            for name in coda:
                moment = consonant(mouth, name, moment, VOWELS[last])
            spans.append((beat, beats, "".join(phonemes)))
        beat += beats

    first_pitch = pitch[np.isfinite(pitch)][0]
    pitch = np.where(np.isnan(pitch), first_pitch - 0.7, pitch)
    pitch = smooth(pitch, int(singer.glide * 2 / STEP) | 1)
    drift = smooth(random.standard_normal(count), 61) * 0.5 + smooth(random.standard_normal(count), 9) * 0.05
    moments = np.arange(count) * STEP
    trembling = np.clip((held - 0.28) / 0.35, 0, 1)
    trembling = smooth(trembling, 25)
    pitch += drift * 0.35 + singer.vibrato / 100 * trembling * np.sin(2 * np.pi * 5.5 * moments + random.random() * 6)
    formants = np.stack([smooth(mouth.formants[:, i], 13) for i in range(3)], axis=1)
    formants[formants[:, 0] < 100] = VOWELS["ah"]
    voice = smooth(mouth.voice, 11)
    return render(pitch, formants * singer.size, voice, mouth.hiss, singer, random), before, spans


def tract(f, formants, size):
    """The complex response of the throat at frequencies f (steps, n) for formants (steps, 3)."""
    result = np.ones(np.broadcast_shapes(f.shape, formants[:, :1].shape), dtype=np.complex64)
    places = [formants[:, i : i + 1] for i in range(3)] + [
        f * size for f in (3450.0, 4300.0, 5500.0, 6700.0, 8000.0, 9500.0)
    ]
    for place, width in zip(places, (75.0, 95.0, 130.0, 210.0, 280.0, 420.0, 550.0, 700.0, 900.0)):
        result *= place**2 / (place**2 - f**2 + 1j * f * width)
    # A trained voice, and the way it is recorded, keep the upper formants up in dark vowels too.
    for place in (2900.0, 3700.0, 4700.0, 6000.0, 7600.0, 9500.0):
        result += 0.3j * f * 900 / ((place * size) ** 2 - f**2 + 1j * f * 900)
    return result


def render(pitch, formants, voice, hiss, singer, random):
    total = frames(len(pitch) * STEP)
    clock = np.arange(total) / RATE
    grid = np.arange(len(pitch)) * STEP
    f0 = hertz(pitch)
    phase = np.cumsum(np.interp(clock, grid, f0)) * (2 * np.pi / RATE)
    out = np.zeros(total, dtype=np.float32)
    most = int(min(95, 14000 / f0.min()))
    for k in range(1, most + 1):
        f = (f0 * k)[:, None]
        # Harmonics fade out before 14 kHz, and a louder voice is a brighter one.
        source = k ** -(0.1 + 0.6 * singer.tilt) * np.clip((14000 - f) / 4000, 0, 1)
        level = (tract(f, formants, singer.size) * source)[:, 0] * voice ** (1 + 0.012 * k)
        out += (
            np.interp(clock, grid, level.real) * np.cos(phase * k)
            - np.interp(clock, grid, level.imag) * np.sin(phase * k)
        ).astype(np.float32)

    white = random.standard_normal(total).astype(np.float32)
    pulse = 0.55 + 0.45 * np.cos(phase)
    air = singer.breath * white * (pulse * np.interp(clock, grid, voice)).astype(np.float32)
    centers = grid

    def throat(f, seconds):
        shapes = np.stack([np.interp(seconds, centers, formants[:, i]) for i in range(3)], axis=1)
        return np.minimum(np.abs(tract(f[None, :], shapes, singer.size)), 6) * (0.25 + f / 5000)

    out += moving_filter(air[None], throat, size=512)[0]
    for (center, width), level in hiss.items():
        spread = max(width, 0.5)
        colored = moving_filter(
            white[None], lambda f, s: np.repeat(bell(f, center, spread, 24)[None] / 16, len(s), 0), 512
        )[0]
        out += colored * np.interp(clock, grid, smooth(level, 3)).astype(np.float32) * 2.2
    loud = np.sqrt(np.mean(np.square(out)))
    return np.tanh(out * (0.16 / max(loud, 1e-6)) * 1.1).astype(np.float32)
