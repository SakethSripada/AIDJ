"""A song while it is being written: its grid and sections, the buses that sounds are put on, and at the
end the truth about all of it."""

from dataclasses import dataclass, field

import numpy as np

import master
import synth
from basics import RATE, filtered, frames, gain, midi_of, random_for, stereo
from effects import curve, doubled, ducking, opening
from harmony import camelot, progression, voicing
from texture import bed, varied, wander
from voice import ALTO, CHOPPED, sing

STEMS = ("drums", "bass", "melody", "vocals")


@dataclass
class Section:
    kind: str  # as spritz::Section::Kind
    bars: int
    energy: float
    name: str = ""  # what this script calls it, if the kind isn't enough
    bar: int = field(default=0, init=False)


class Bus:
    """Sounds on their way to a stem."""

    def __init__(self, song):
        self.song = song
        self.sound = np.zeros((2, song.length), dtype=np.float32)

    def put(self, beat, sound, level=1.0, late=0.0, lead=0.0):
        """`lead` is how many seconds of the sound come before the beat."""
        start = frames(float(self.song.grid.seconds(beat)) + late - lead)
        a, b = max(start, 0), min(start + sound.shape[1], self.song.length)
        if b > a:
            self.sound[:, a:b] += sound[:, a - start : b - start] * np.float32(level)

    def notes(self, instrument, notes, level=1.0, humanize=0.0):
        """notes is [(beat, midi, beats, velocity)]; instrument is a Patch, a Struck or a function."""
        random = random_for(self.song.name, "hands", str(instrument)[:40])
        for beat, midi, beats, velocity in notes:
            late = random.normal(0, humanize) if humanize else 0.0
            seconds = beats * self.song.grid.beat_length(beat)
            if seconds < 1.5:  # a hand never plays twice alike; in a chord that is held nobody would hear it
                velocity = float(np.clip(velocity + random.choice([-1, 0, 0, 1]) / 12, 0.1, 1.0))
            self.put(beat, self.song.note(instrument, midi, seconds, velocity), level, late)
        return self

    def through(self, effect, *arguments, **options):
        self.sound = effect(self.sound, *arguments, **options)
        return self

    def send(self, effect, level, *arguments, **options):
        """Adds what an effect returns to the dry sound."""
        self.sound = self.sound + np.float32(level) * effect(self.sound, *arguments, **options)
        return self

    def tone(self, double=0.22):
        """What a voice gets in a studio before its effects: an equalizer, a compressor and, unless `double`
        is 0, quiet second takes at the sides."""
        self.sound = filtered(self.sound, master.balance(self.sound, 0.85, 10, 12, master.VOICE))
        self.sound *= gain(-14 - master.integrated_loudness(self.sound))
        self.sound *= master.glue(self.sound, -22, 3.0, 0.04)
        return self.send(doubled, double) if double else self

    def ride(self, points):
        """A gain over (bar, decibels)."""
        self.sound *= curve(self.song.length, [(float(self.song.grid.seconds(b * 4)), gain(d)) for b, d in points])
        return self

    def duck(self, depth=0.7, beats=0.6, shape=1.6):
        """Room for the kick, wherever one was played."""
        length = beats * 60 / self.song.grid.bpm
        self.sound *= ducking(self.song.length, self.song.kicks, depth, length, shape)
        return self

    def to(self, stem, loudness):
        """Adds this to a stem so that its loudest third is this loud (LUFS), which makes the numbers in the
        songs a mix that can be read, whatever the instruments give."""
        blocks = np.sort(master.block_loudness(self.sound, step=0.2))[::-1]
        power = 10 ** (blocks[blocks > blocks[0] - 25] / 10)
        now = 10 * np.log10(np.mean(power[: max(1, len(power) // 3)]))
        if stem == "melody":
            self.ride(wander(self.song, stem, loudness))
        self.song.stems[stem] += self.sound * np.float32(gain(loudness - now))
        return self


class Song:
    def __init__(self, name, title, artist, genre, key, grid, sections, remark="", tail=4.0, year=2026):
        self.name, self.title, self.artist, self.genre = name, title, artist, genre
        self.key, self.grid, self.sections, self.remark, self.year = key, grid, sections, remark, year
        bar = 0
        for section in sections:
            section.bar = bar
            section.name = section.name or section.kind
            bar += section.bars
        self.bars = bar
        self.length = frames(float(grid.seconds(bar * 4)) + tail)
        self.stems = {stem: np.zeros((2, self.length), dtype=np.float32) for stem in STEMS}
        self.kicks, self.snares, self.chords, self.sung = [], [], [], []
        self.cache, self.sung_before = {}, {}
        self.end = self.length

    # Finding places

    def where(self, *names):
        """All bars of the sections with these names, in order."""
        return [b for s in self.sections if s.name in names or s.kind in names for b in range(s.bar, s.bar + s.bars)]

    def starts(self, *names):
        return [s.bar for s in self.sections if s.name in names or s.kind in names]

    def ends(self, *names, every=8):
        """The last bar of every phrase in these sections, where fills go."""
        return [
            b + every - 1
            for s in self.sections
            if s.name in names or s.kind in names
            for b in range(s.bar, s.bar + s.bars - every + 1, every)
        ]

    def sweep(self, points, **options):
        """A filter for Bus.through (moving_filter, ...) that goes through (bar, hertz)."""
        return opening([(float(self.grid.seconds(bar * 4)), corner) for bar, corner in points], **options)

    def section(self, name):
        return next(s for s in self.sections if s.name == name)

    # Harmony

    def harmony(self, text, *names, every=1):
        """Repeats a progression through these sections, or through everything. `every` stretches it."""
        pattern, length = progression(text)
        for s in self.sections:
            if names and s.name not in names and s.kind not in names:
                continue
            self.chords = [c for c in self.chords if not s.bar * 4 <= c[0] < (s.bar + s.bars) * 4]
            beat = 0.0
            while beat < s.bars * 4:
                for at, beats, chord in pattern:
                    if beat + at * every < s.bars * 4:
                        self.chords.append((s.bar * 4 + beat + at * every, beats * every, chord))
                beat += length * every
        self.chords.sort(key=lambda c: c[0])

    def chord_at(self, beat):
        found = self.chords[0][2]
        for at, _, chord in self.chords:
            if at > beat + 1e-6:
                break
            found = chord
        return found

    def voicings(self, bars, center=62, notes=4):
        """[(beat, beats, [midi])] for the chords in these bars, led smoothly."""
        inside, previous, out = set(bars), None, []
        for beat, beats, chord in self.chords:
            if int(beat // 4) in inside:
                previous = voicing(chord, center, previous, notes)
                out.append((beat, beats, previous))
        return out

    # Playing

    def bus(self):
        return Bus(self)

    def note(self, instrument, midi, seconds, velocity):
        seconds = round(seconds, 3 if seconds < 1 else 2)
        velocity = round(velocity * 12) / 12
        key = (instrument, midi, seconds, velocity)
        if key not in self.cache:
            if isinstance(instrument, synth.Patch):
                made = synth.play(instrument, midi, seconds, velocity)
            elif isinstance(instrument, synth.Struck):
                made = synth.strike(instrument, midi, seconds, velocity)
            else:
                made = instrument(midi, seconds, velocity)
            self.cache[key] = made
        return self.cache[key]

    def drums(self, bus, kit, lines, bars, level=1.0, swing=0.5, human=0.0012, steps=16):
        """lines is {drum: pattern}, or {'drum decibels': pattern}. A pattern has a character for every step
        of a bar, and as many bars as it likes: a digit is how hard, a dot is nothing. swing is where the
        off-beat step lies between its neighbors, 0.5 being straight."""
        random = random_for(self.name, "drums", str(sorted(lines)), len(bars))
        for label, pattern in lines.items():
            name, _, trim = label.partition(" ")
            trim = gain(float(trim)) * level if trim else level
            pattern = pattern.replace(" ", "").replace("|", "")
            for index, bar in enumerate(bars):
                for step in range(steps):
                    hard = pattern[(index * steps + step) % len(pattern)]
                    if name not in ("kick", "snare", "clap", "crash"):
                        hard = varied(random, hard, step)
                    if hard == ".":
                        continue
                    place = step + (2 * swing - 1 if step % 2 else 0)
                    beat = bar * 4 + place * 4 / steps
                    force = (int(hard) + 1) / 10
                    solid = name == "kick"
                    late = 0.0 if solid else random.normal(0, human)
                    if not solid:
                        force *= random.uniform(0.82, 1.0)
                    bus.put(beat, kit.next(name), trim * force**1.4, late)
                    if solid and force > 0.45:
                        self.kicks.append(float(self.grid.seconds(beat)))
                    if name in ("snare", "clap") and force > 0.65:
                        self.snares.append(float(self.grid.seconds(beat)) + late)

    def beat(self, bus, kit, bars, ends=(), four="9...9...9...9...", fills=("9...9...9..9....",)):
        """A kick in every bar, and one of the fills in turn at the end of each phrase."""
        ends = set(ends)
        self.drums(bus, kit, {"kick": four}, [b for b in bars if b not in ends])
        for index, bar in enumerate(sorted(ends & set(bars))):
            self.drums(bus, kit, {"kick": fills[index % len(fills)]}, [bar])

    def crashes(self, bus, kit, *names, level=0.2):
        for bar in self.starts(*names):
            bus.put(bar * 4, kit.next("crash"), level)

    def melody(self, text, bars, transpose=0, velocity=0.8, shape=(1.0, 0.86, 0.93, 0.84)):
        """'a4:1.5 c5:.5 -:2' at each of these bars, as notes. The beat of a note gives its accent."""
        out = []
        for bar in bars:
            beat = 0.0
            for word in text.split():
                name, beats = word.split(":")
                if name != "-":
                    accent = shape[int(beat * 2) % len(shape)]
                    for one in name.split("+"):
                        out.append((bar * 4 + beat, midi_of(one) + transpose, float(beats), velocity * accent))
                beat += float(beats)
        return out

    def line(self, text, bars, lowest=33, velocity=0.85, swing=0.5, gate=0.9):
        """A bass line in sixteenths that follows the chords: a number is semitones above the bass of the
        chord, '-' holds the note before, '.' is a rest, and '!' after a number is an accent."""
        tokens, out = text.replace("|", " ").split(), []
        random = random_for(self.name, "line", text)
        steps = [token for token in tokens if token not in ".-"]
        for index, bar in enumerate(bars):
            for step in range(16):
                at = (index * 16 + step) % len(tokens)
                token = tokens[at]
                if token in ".-":
                    continue
                held = 1
                while step + held < 16 and tokens[(at + held) % len(tokens)] == "-":
                    held += 1
                beat = bar * 4 + (step + (2 * swing - 1 if step % 2 else 0)) / 4
                loud = min(1.0, velocity + 0.15) if token.endswith("!") else velocity
                if len(steps) > 4 and step % 4 and "!" not in token:
                    # Most bars are as written. At the end of a phrase the player has ideas.
                    idea = random.random() / (4 if index % 8 == 7 and step > 7 else 1)
                    if idea < 0.05:
                        continue
                    if idea < 0.12:
                        token = steps[random.integers(len(steps))]
                note = self.chord_at(bar * 4 + step / 4).bass_note(lowest) + int(token.rstrip("!"))
                out.append((beat, note, held / 4 * gate, loud))
        return out

    def stabs(self, pattern, bars, center=62, notes=4, velocity=0.75, swing=0.5, length=0.25):
        """Chords in a rhythm of sixteenths. In the pattern a digit is how hard and '-' holds."""
        pattern, out = pattern.replace(" ", "").replace("|", ""), []
        random = random_for(self.name, "stabs", pattern, len(bars))
        # Another inversion now and then, as somebody at a keyboard would do for the second phrase.
        voicings = {turn: self.voicings(bars, center + turn, notes) for turn in (-3, 0, 3)}
        turns = [0, *random.choice([0, 0, 3, -3], self.bars // 8 + 1).tolist()]
        for index, bar in enumerate(bars):
            for step in range(16):
                at = (index * 16 + step) % len(pattern)
                hard = pattern[at] if pattern[at] == "-" else varied(random, pattern[at], step, 0.03)
                if not hard.isdigit():
                    continue
                held = 1
                while step + held < 16 and pattern[(at + held) % len(pattern)] == "-":
                    held += 1
                # A stab just before a change of chord already belongs to the next one.
                beat = bar * 4 + (step + (2 * swing - 1 if step % 2 else 0)) / 4
                near = voicings[turns[index // 8 % len(turns)]]
                chord = next((p for b, n, p in near if b - 0.3 <= beat < b + n - 0.3), None)
                short = length * random.uniform(0.8, 1.2)
                for i, pitch in enumerate(chord or ()):
                    force = velocity * (int(hard) + 1) / 10
                    out.append((beat + 0.004 * i, pitch, max(length, (held - 0.15) / 4) if held > 1 else short, force))
        return out

    def sing(self, bus, bar, text, singer=ALTO, level=1.0, pan=0.0, transpose=0, seed=0, truth=True):
        """The same words come in up to three takes, unless they are cut from a sample."""
        beat = bar * 4
        length = self.grid.beat_length(beat + 4)
        if singer is not CHOPPED:
            words = (text, singer, transpose, seed)
            self.sung_before[words] = self.sung_before.get(words, -1) + 1
            seed = f"{seed}/{self.sung_before[words] % 3}"
        key = ("voice", text, singer, round(length, 3), transpose, seed)
        if key not in self.cache:
            self.cache[key] = sing(text, length, singer, seed, transpose)
        sound, lead, spans = self.cache[key]
        bus.put(beat, stereo(sound, pan), level, lead=lead)
        if truth:
            self.sung.append([(beat + at, beats, syllable) for at, beats, syllable in spans])

    # The end

    def finish(self, loud="drop", loudness=-8.5, amount=0.75, air=-30.0):
        """`air` is how loud the bed below the drums is, wherever there are kicks."""
        kicked = np.floor(
            np.interp(self.kicks, self.grid.seconds(np.arange(self.bars) * 4), np.arange(self.bars)) + 0.01
        )
        between = self.bus()
        between.sound = bed(self, sorted(set(kicked.astype(int).tolist())))
        between.to("drums", air)
        s = max((s for s in self.sections if s.name == loud or s.kind == loud), key=lambda s: s.energy)
        part = slice(*(frames(float(self.grid.seconds(b * 4))) for b in (s.bar, s.bar + s.bars)))
        tail = curve(self.length, [(0, 1), (self.length / RATE - 1.5, 1), (self.length / RATE - 0.05, 0)])
        for stem in self.stems.values():
            stem *= tail
        self.cache.clear()
        self.mastering = master.finish(self.stems, part, loudness, amount)
        self.loud_part = part
        return self

    def camelot(self):
        return camelot(self.key)
