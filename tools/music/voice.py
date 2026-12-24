"""A singing and speaking voice: what its mouth and its pitch do. throat.py makes the sound of it.

A phrase is written as syllables, 'h-ow-l-d:a4:1 -:.5', which is phonemes, pitch and beats. As a singer
does, the vowel falls on the beat and the consonants before it come early."""

from dataclasses import dataclass

import numpy as np

from basics import midi_of, random_for, smooth
from throat import STEP, render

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
    breath: float = 0.05
    vibrato: float = 42.0  # cents, on the notes that get one
    quickness: float = 7.0  # hertz at which the larynx follows a new pitch; it swings a little past it
    scoop: float = 1.4  # semitones below the note from which a phrase begins
    fall: float = 0.0  # semitones that each syllable drops, for speech
    tilt: float = 1.0  # 1 is a full voice, higher is softer
    legato: float = 0.95


ALTO = Singer()
SOPRANO = Singer(size=1.2, breath=0.065, vibrato=48)
TENOR = Singer(size=1.02, vibrato=34, tilt=0.95)
RAPPER = Singer(size=0.98, vibrato=0, quickness=9, scoop=1.0, fall=3.2, tilt=0.85, legato=0.84, breath=0.05)
TALKER = Singer(size=1.0, vibrato=0, quickness=8, scoop=0.8, fall=2.4, tilt=1.1, legato=0.87, breath=0.06)
CHOPPED = Singer(size=1.35, vibrato=0, quickness=9, scoop=0.6)
WHISPERY = Singer(size=1.18, breath=0.2, vibrato=20, tilt=1.4)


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
        self.hiss = {}
        self.breath = np.zeros(count)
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


def vowel(mouth, first, last, start, end, accent):
    """From one vowel to the other of a glide, or just through one. The mouth opens over the first part of a
    long note and closes toward its end, and the voice swells and gives way with it."""
    a, b = mouth.at(start), mouth.at(end)
    mouth.shape(start, end, VOWELS[first], 1.0)
    mouth.formants[a:] = VOWELS[last]
    way = np.clip((np.linspace(0, 1, b - a)[:, None] - 0.3) / 0.7, 0, 1) ** 1.5
    mouth.formants[a:b] = (1 - way) * np.array(VOWELS[first]) + way * np.array(VOWELS[last])
    place = np.linspace(0, 1, b - a)
    open_wide = np.sin(np.pi * place**0.7)
    mouth.formants[a:b, 0] *= 0.93 + 0.13 * open_wide
    mouth.voice[a:b] = (1 + accent) * (0.72 + 0.28 * open_wide) * (1 - 0.2 * place**3)


def inhale(mouth, random, end, room):
    """The breath before a phrase."""
    length = min(room - 0.05, random.uniform(0.2, 0.38))
    a, b = mouth.at(end - 0.03 - length), mouth.at(end - 0.03)
    place = np.linspace(0, 1, b - a)
    mouth.breath[a:b] = random.uniform(0.6, 1.1) * np.sin(np.pi * place**1.6) ** 1.3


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


def followed(target, quickness, damping=0.62):
    """How the larynx gets from pitch to pitch: like a weight on a spring, so it starts late, passes the
    note by a little and settles."""
    pull = 2 * np.pi * quickness
    place, speed, out = float(target[0]), 0.0, np.empty(len(target))
    for index, goal in enumerate(target.tolist()):
        speed += (pull * pull * (goal - place) - 2 * damping * pull * speed) * STEP
        place += speed * STEP
        out[index] = place
    return out


def wavering(random, count, seconds):
    """Slow noise of about unit size that changes over this time."""
    window = max(3, int(seconds / STEP) | 1)
    x = smooth(random.standard_normal(count + 2 * window), window)[window : window + count]
    return x * np.sqrt(window / 1.5)


def sing(text, beat_seconds, singer=ALTO, seed=0, transpose=0):
    """Returns (mono sound, seconds before the first beat that it starts, [(beat, beats, syllable)])."""
    notes = parse(text)
    random = random_for("voice", text, singer, seed)
    before = 0.75
    total = before + sum(beats for _, _, beats in notes) * beat_seconds + 0.6
    count = int(total / STEP) + 1
    mouth = Mouth(count)
    target, bend = np.full(count, np.nan), np.zeros(count)
    trembling = np.zeros(count)
    spans, beat, silent_since = [], 0.0, 0.0

    for index, (phonemes, midi, beats) in enumerate(notes):
        if not phonemes:
            beat += beats
            continue
        vowel_at = next(i for i, p in enumerate(phonemes) if p in VOWELS or p in GLIDES)
        first, last = GLIDES.get(phonemes[vowel_at], (phonemes[vowel_at],) * 2)
        start = before + beat * beat_seconds + (random.normal(0.004, 0.009) if beat else 0.0)
        end = start + max(beats * beat_seconds * singer.legato - 0.02, 0.09)
        onset, coda = phonemes[:vowel_at], phonemes[vowel_at + 1 :]
        voice_end = max(start + 0.05, end - sum(map(duration, coda)))
        moment = start - sum(map(duration, onset))
        is_first = index == 0 or not notes[index - 1][0]
        is_last = index + 1 == len(notes) or not notes[index + 1][0]
        if is_first and moment - silent_since > 0.4:
            inhale(mouth, random, moment, min(moment - silent_since, 0.45))

        a, b = mouth.at(moment), mouth.at(voice_end)
        target[a:] = midi + transpose
        for name in onset:
            moment = consonant(mouth, name, moment, VOWELS[first])
        vowel(mouth, first, last, start, voice_end, accent=random.normal(0, 0.1) + 0.1 * (beat % 2 == 0))
        long = voice_end - start
        since = np.arange(mouth.at(voice_end) - mouth.at(start)) * STEP
        a = b - len(since)
        if is_first:
            bend[a - 8 : b] -= singer.scoop * random.uniform(0.5, 1.3) * np.exp(-np.arange(b - a + 8) * STEP / 0.045)
        elif random.random() < 0.3:
            bend[a:b] -= 0.5 * singer.scoop * np.exp(-since / 0.04)
        if is_last and singer.fall == 0 and long > 0.25:
            bend[a:b] -= random.uniform(0.3, 2.2) * np.clip((since - long + 0.11) / 0.11, 0, 1) ** 1.6
        bend[a:b] -= singer.fall * random.uniform(0.7, 1.3) * np.linspace(-0.4, 1, b - a)
        if long > 0.35:  # vibrato comes late and grows, and not every note has it
            strength = random.uniform(0.45, 1.25) if random.random() < 0.8 else 0.1
            trembling[a:b] = strength * np.clip((since - 0.22) / 0.4, 0, 1)
        moment = voice_end
        for name in coda:
            moment = consonant(mouth, name, moment, VOWELS[last])
        silent_since = moment
        spans.append((beat, beats, "".join(phonemes)))
        beat += beats

    target = np.where(np.isnan(target), target[np.isfinite(target)][0], target)
    pitch = followed(target + bend, singer.quickness)
    rate = 5.6 + 0.35 * wavering(random, count, 0.5) + random.normal(0, 0.25)
    swing = np.sin(2 * np.pi * np.cumsum(rate) * STEP + random.random() * 6)
    pitch += singer.vibrato / 100 * smooth(trembling, 21) * swing
    # A held note is never still: it drifts, and trembles faster than a vibrato.
    pitch += 0.12 * wavering(random, count, 0.3) + 0.05 * wavering(random, count, 0.03)
    formants = np.stack([smooth(mouth.formants[:, i], 15) for i in range(3)], axis=1)
    formants[formants[:, 0] < 100] = VOWELS["ah"]
    formants *= 1 + np.stack([size * wavering(random, count, 0.18) for size in (0.045, 0.03, 0.02)], axis=1)
    voice = smooth(mouth.voice, 11) * (1 + 0.07 * wavering(random, count, 0.12)).clip(0.6, 1.4)
    voice *= 1 + 0.12 * smooth(trembling, 21) * swing
    return render(pitch, formants * singer.size, voice, mouth, singer, random), before, spans
