"""Chords by name, and voicings that move as little as possible from one to the next."""

import re

import numpy as np

from basics import pitch_class

QUALITIES = {
    "": (0, 4, 7),
    "m": (0, 3, 7),
    "7": (0, 4, 7, 10),
    "m7": (0, 3, 7, 10),
    "maj7": (0, 4, 7, 11),
    "9": (0, 4, 7, 10, 14),
    "m9": (0, 3, 7, 10, 14),
    "maj9": (0, 4, 7, 11, 14),
    "add9": (0, 4, 7, 14),
    "madd9": (0, 3, 7, 14),
    "sus2": (0, 2, 7),
    "sus4": (0, 5, 7),
    "7sus4": (0, 5, 7, 10),
    "6": (0, 4, 7, 9),
    "m6": (0, 3, 7, 9),
    "m11": (0, 3, 7, 10, 14, 17),
    "5": (0, 7),
    "dim": (0, 3, 6),
    "m7b5": (0, 3, 6, 10),
    "13": (0, 4, 10, 14, 21),
    "7b9": (0, 4, 7, 10, 13),
}
CAMELOT_MINOR = {8: 1, 3: 2, 10: 3, 5: 4, 0: 5, 7: 6, 2: 7, 9: 8, 4: 9, 11: 10, 6: 11, 1: 12}


class Chord:
    def __init__(self, name):
        self.name = name
        body, _, bass = name.partition("/")
        root, quality = re.fullmatch(r"([A-G][#b]?)(.*)", body).groups()
        self.root = pitch_class(root)
        self.bass = pitch_class(bass) if bass else self.root
        self.intervals = QUALITIES[quality]

    def classes(self):
        return [(self.root + i) % 12 for i in self.intervals]

    def bass_note(self, lowest=33):
        """The bass of the chord as a MIDI note in the octave from `lowest` up."""
        return lowest + (self.bass - lowest) % 12


def progression(text):
    """'Am7 | F C' is one bar of Am7 and half a bar each of the others: [(beat, beats, Chord)], total beats."""
    out, beat = [], 0.0
    for bar in text.split("|"):
        names = bar.split()
        for name in names:
            out.append((beat, 4.0 / len(names), Chord(name)))
            beat += 4.0 / len(names)
    return out, beat


def voicing(chord, center=62, previous=None, notes=4):
    """Close notes around `center`, chosen near the previous voicing. Drops the fifth, then the root, if
    the chord has more notes than there is room for."""
    classes = list(dict.fromkeys(chord.classes()))
    for spare in (7, 0):
        if len(classes) > notes and (chord.root + spare) % 12 in classes:
            classes.remove((chord.root + spare) % 12)
    classes = classes[:notes]
    best, least = None, 1e9
    for lowest in range(center - 12, center + 6):
        if lowest % 12 not in classes:
            continue
        pitches = sorted(lowest + (c - lowest) % 12 for c in classes)
        cost = abs(np.mean(pitches) - center)
        if previous:
            cost = 0.35 * cost + np.mean([min(abs(p - q) for q in previous) for p in pitches])
        if pitches[0] < 52 and pitches[1] - pitches[0] < 3:
            cost += 4  # seconds in the low register are mud
        if cost < least:
            best, least = pitches, cost
    return best


def camelot(key):
    tonic, minor = pitch_class(key.rstrip("m")), key.endswith("m")
    return f"{CAMELOT_MINOR[tonic if minor else (tonic + 9) % 12]}{'A' if minor else 'B'}"
