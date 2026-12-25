"""Where the beats are. Beat 0 is the first downbeat, and whatever comes before it has negative beats."""

import numpy as np

from basics import random_for, smooth


class Grid:
    """Straight lines between anchors of (beat, seconds), as spritz::BeatGrid has them."""

    def __init__(self, beats, seconds, bpm):
        self.beats = np.asarray(beats, dtype=np.float64)
        self.anchors = np.asarray(seconds, dtype=np.float64)
        self.bpm = bpm

    @staticmethod
    def steady(bpm, first=0.0):
        return Grid([0, 4], [first, first + 240.0 / bpm], bpm)

    @staticmethod
    def changing(tempos, first=0.0):
        """tempos is [(beat, bpm)]: each holds from its beat on. The first is at beat 0."""
        seconds = [first]
        for (beat, bpm), (after, _) in zip(tempos, tempos[1:]):
            seconds.append(seconds[-1] + (after - beat) * 60.0 / bpm)
        beats = [beat for beat, _ in tempos]
        beats.append(beats[-1] + 4)
        seconds.append(seconds[-1] + 240.0 / tempos[-1][1])
        longest = max(zip(np.diff(beats), (bpm for _, bpm in tempos)))[1]
        return Grid(beats, seconds, longest)

    @staticmethod
    def played(bpm, bars, seed, first=0.0, wander=0.012, hand=0.004, push=()):
        """A drummer without a click: the tempo wanders by about `wander` (relative) over many bars, each
        beat is off by about `hand` seconds, and `push` gives (bar, relative tempo) for whole sections."""
        random = random_for("drummer", seed)
        count = bars * 4 + 9
        slow = smooth(random.standard_normal(count + 64), 49)[32 : 32 + count]
        medium = smooth(random.standard_normal(count + 64), 13)[32 : 32 + count]
        tempo = 1 + wander * (slow / slow.std() * 0.8 + medium / medium.std() * 0.35)
        if push:
            tempo *= np.interp(np.arange(count) / 4, *zip(*push))
        seconds = first + np.concatenate([[0], np.cumsum(60.0 / (bpm * tempo))[:-1]])
        seconds[1:] += random.normal(0, hand, count - 1)
        return Grid(np.arange(count), seconds, float(60 * (count - 9) / (seconds[count - 9] - seconds[0])))

    def seconds(self, beat):
        beat = np.asarray(beat, dtype=np.float64)
        b, s = self.beats, self.anchors
        inside = np.interp(beat, b, s)
        before = s[0] + (beat - b[0]) * (s[1] - s[0]) / (b[1] - b[0])
        after = s[-1] + (beat - b[-1]) * (s[-1] - s[-2]) / (b[-1] - b[-2])
        return np.where(beat < b[0], before, np.where(beat > b[-1], after, inside))

    def beat_length(self, beat):
        return float(self.seconds(beat + 0.5) - self.seconds(beat - 0.5))
