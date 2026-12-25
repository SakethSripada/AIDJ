"""What is known about a finished song, as JSON. The names follow spritz::TrackAnalysis."""

import numpy as np

from basics import RATE, frames
from master import block_loudness, integrated_loudness, oversampled_peaks, third_octaves

CLOSE = 1.5  # beats between two sung syllables that are still one phrase


def bar_levels(song, sound):
    """Root mean square of every bar."""
    edges = [frames(float(song.grid.seconds(b * 4))) for b in range(song.bars + 1)]
    return np.array([np.sqrt(np.mean(np.square(sound[:, a:b]))) if b > a else 0 for a, b in zip(edges, edges[1:])])


def vocal_phrases(song):
    syllables = sorted(s for phrase in song.sung for s in phrase)
    phrases = []
    for beat, beats, text in syllables:
        if phrases and beat - phrases[-1]["end"] < CLOSE:
            phrases[-1]["end"] = max(phrases[-1]["end"], beat + beats)
        else:
            phrases.append({"start": beat, "end": beat + beats})
    return [{side: round(value, 3) for side, value in phrase.items()} for phrase in phrases]


def describe(song, mix):
    grid = song.grid
    levels = {stem: bar_levels(song, sound) for stem, sound in song.stems.items()}
    activity = {}
    for stem, level in levels.items():
        usual = np.quantile(level, 0.9) if level.max() > 1e-4 else 1.0
        activity[stem] = np.clip(level / usual, 0, 1).round(3).tolist()
    sections, seconds_at = [], lambda beat: round(float(grid.seconds(beat)), 6)
    for s in song.sections:
        share = {stem: float(np.mean([a > 0.2 for a in activity[stem][s.bar : s.bar + s.bars]])) for stem in activity}
        a, b = (frames(float(grid.seconds(bar * 4))) for bar in (s.bar, s.bar + s.bars))
        sections.append(
            {
                "kind": s.kind,
                "bar": s.bar,
                "bars": s.bars,
                "seconds": seconds_at(s.bar * 4),
                "energy": s.energy,
                "loudness": round(integrated_loudness(mix[:, a:b]), 1),
                "hasDrums": share["drums"] > 0.5,
                "hasBass": share["bass"] > 0.5,
                "hasVocals": share["vocals"] > 0.3,
            }
        )
    heard = np.flatnonzero(np.abs(mix).max(axis=0) > 0.001)
    last = song.bars * 4
    first = int(np.ceil((heard[0] / RATE - float(grid.seconds(0))) / grid.beat_length(0)))
    steady = len(grid.beats) == 2
    ends = [last] if steady or grid.beats[-1] < last else [b for b in grid.beats if b <= last][-1:]
    anchors = sorted({0.0, *(float(b) for b in grid.beats if b <= last), float(ends[0])})
    phrases = sorted({b for s in song.sections for b in range(s.bar, s.bar + s.bars, 8)})
    loud = mix[:, song.loud_part]
    return {
        "name": song.name,
        "title": song.title,
        "artist": song.artist,
        "genre": song.genre,
        "year": song.year,
        "note": song.remark,
        "seconds": round(song.length / RATE, 4),
        "sampleRate": RATE,
        "bpm": round(grid.bpm, 3),
        "steady": steady,
        "beatsPerBar": 4,
        "firstDownbeat": seconds_at(0),
        "firstBeat": min(first, 0),
        "anchors": [{"beat": b, "seconds": seconds_at(b)} for b in anchors],
        "beats": [seconds_at(b) for b in range(min(first, 0), last + 1)],
        "key": song.key,
        "camelot": song.camelot(),
        "tuningCents": 0,
        "chords": [{"beat": round(b, 3), "beats": round(n, 3), "name": c.name} for b, n, c in song.chords],
        "bars": song.bars,
        "sections": sections,
        "phrases": phrases,
        "audibleStart": round(heard[0] / RATE, 4),
        "audibleEnd": round(heard[-1] / RATE, 4),
        "vocals": vocal_phrases(song),
        "stemActivity": activity,
        "kicks": [round(t, 5) for t in sorted(set(song.kicks))],
        "backbeats": [round(t, 5) for t in sorted(set(song.snares))],
        "loudness": {
            "integrated": round(integrated_loudness(mix), 2),
            "drop": round(integrated_loudness(loud), 2),
            "loudest3s": round(float(block_loudness(mix, 3.0, 0.5).max()), 2),
            "truePeak": round(20 * np.log10(float(oversampled_peaks(mix).max())), 2),
        },
        "thirdOctaves": {str(k): round(v, 1) for k, v in third_octaves(loud).items()},
    }
