"""Hip-hop: a dusty one with rapping, a trap one, and one that turns into house halfway."""

import numpy as np

from basics import filtered, frames, hertz, high_pass, low_pass, noise, random_for, times
from drums import Kit, clap, cymbal, hat, kick, rim, snare
from effects import delayed, driven, moving_filter, reverb
from grid import Grid
from song import Section, Song
from synth import FINGER_BASS, GLASS, PLUCK, Patch, tine
from tracks.house import ORGAN_BASS, STRINGS, house_kit
from transitions import landing, lead_in, roll
from voice import ALTO, RAPPER, TENOR, WHISPERY

HORN = Patch(
    "reed",
    voices=2,
    detune=6,
    width=0.3,
    cutoff=1500,
    sweep=0.9,
    sweep_time=0.12,
    attack=0.03,
    decay=0.3,
    sustain=0.7,
    release=0.1,
    breath=0.03,
)
FLUTE = Patch("triangle", cutoff=3000, attack=0.05, decay=0.5, sustain=0.8, release=0.12, breath=0.09, vibrato=22)


def crackle(song, level):
    """Hiss and clicks of an old record."""
    random = random_for(song.name, "crackle")
    bus = song.bus()
    hiss = noise(random, song.length, lambda f: high_pass(f, 500) * low_pass(f, 6000)) * 0.02
    clicks = np.zeros(song.length, dtype=np.float32)
    places = random.integers(0, song.length, int(song.length / 44100 * 9))
    clicks[places] = random.exponential(0.25, places.size) * random.choice([-1, 1], places.size)
    bus.sound += hiss + filtered(clicks, lambda f: high_pass(f, 700) * low_pass(f, 5000))
    bus.to("melody", level)


def back_row():
    song = Song(
        "hiphop_csharpm_90",
        "Back Row",
        "Second Shift",
        "Hip-Hop",
        "C#m",
        Grid.steady(90, 0.07),
        [
            Section("intro", 4, 3),
            Section("verse", 16, 6),
            Section("drop", 8, 8, "hook"),
            Section("verse", 16, 6, "second"),
            Section("drop", 8, 8, "hook two"),
            Section("breakdown", 8, 3),
            Section("drop", 16, 9, "last"),
            Section("outro", 4, 4),
        ],
        remark="16th swing 60 %, snares late by 12 ms. Four bars of intro.",
    )
    song.harmony("C#m9 | F#m9 | Amaj7 | G#7b9")
    swing = 0.6
    kit = Kit(
        song.name,
        kick=(kick, dict(tune=56, length=0.2, punch=170, click=0.5, drive=2.8, knock=0.2)),
        snare=(snare, dict(tune=172, length=0.17, snap=0.8, bright=6000, crack=0.9)),
        rim=(rim, {}),
        ghost=(snare, dict(tune=180, length=0.07, snap=0.5, bright=4500, crack=0.1)),
        hat=(hat, dict(length=0.035, bright=0.85, air=0.5)),
        open=(hat, dict(length=0.14, bright=0.8)),
        crash=(cymbal, dict(length=1.3)),
    )
    drums = song.bus()
    full, ends = song.where("verse", "drop", "outro"), song.ends("verse", "drop", every=4)
    song.drums(
        drums, kit, {"kick": "9......7..9.....|9..6......98...."}, [b for b in full if b not in ends], swing=swing
    )
    song.drums(drums, kit, {"kick": "9......7..9..8.."}, ends, swing=swing)
    late = song.bus()
    song.drums(
        late,
        kit,
        {"snare -1": "....9.......9...", "ghost -15": ".......4.5.....5|.......4........"},
        full,
        swing=swing,
        human=0.003,
    )
    shift = frames(0.012)
    drums.sound[:, shift:] += late.sound[:, :-shift]
    song.snares = [t + 0.012 for t in song.snares]
    song.drums(
        drums,
        kit,
        {"hat -15": "8.6.8.68.86.8.6.|8.6.8.6.8.678.5."},
        full + song.where("breakdown")[4:],
        swing=swing,
        human=0.004,
    )
    song.drums(drums, kit, {"open -16": "..............7."}, ends, swing=swing)
    song.drums(drums, kit, {"rim -13": "....8.......8..."}, song.where("breakdown"), swing=swing)
    song.crashes(drums, kit, "drop", level=0.2)
    drums.send(reverb, 0.08, 0.5, seed="room").through(driven, 2.4).to("drums", -12)
    bass = song.bus()
    bass.notes(
        FINGER_BASS,
        song.line(
            "0! - - . . . 0 7 - . 12 - . 10 7 . | 0! - - . . . 0 . 0 - . 3 - . 5 .", full, lowest=33, swing=swing
        ),
        humanize=0.004,
    )
    bass.notes(
        FINGER_BASS, song.line("0 - - - - - - - . . 7 - - - 12 -", song.where("breakdown"), lowest=33, velocity=0.6)
    )
    bass.duck(0.35, 0.3).to("bass", -16)
    keys = song.bus()
    keys.notes(
        tine, song.stabs("8-----..5..6--..|7-----....6---..", range(song.bars), 62, 4, 0.75, swing), humanize=0.008
    )
    keys.through(
        moving_filter, song.sweep([(0, 700), (4, 2500), (43, 5000), (52, 900), (59, 6000), (76, 800)], resonance=1.2)
    )
    keys.through(driven, 1.6).to("melody", -19)
    horn = song.bus()
    riff = "g#4:.75 b4:.25 c#5:1.5 -:.5 b4:.5 g#4:.5 a4:.75 c#5:.25 e5:1 d#5:.5 c#5:1.5 -:4 c5:.5 c#5:.5 d#5:.5 c5:2.5"
    horn.notes(
        HORN,
        song.melody(
            riff,
            [
                b
                for s in ("hook", "hook two", "last")
                for b in range(song.section(s).bar, song.section(s).bar + song.section(s).bars, 4)
            ],
        ),
        humanize=0.008,
    )
    horn.send(reverb, 0.25, 1.2, seed="room").to("melody", -20)
    flute = song.bus()
    flute.notes(
        FLUTE,
        song.melody("c#5:1 e5:.5 g#5:2 -:.5 f#5:1 e5:.5 c#5:2.5 -:.5 b4:.5 c#5:2 -:5", [0, 12, 36, 52, 56]),
        humanize=0.01,
    )
    flute.send(delayed, 0.3, 60 / 90 * 0.75).send(reverb, 0.35, 1.8, seed="hall").to("melody", -22)
    crackle(song, -38)

    voice, doubles = song.bus(), song.bus()
    bars = (
        "k-ao-t:c#3:.25 dh-ah:c#3:.25 l-ae-s-t:e3:.5 b-ah-s:c#3:.5 h-ow-m:b2:.5 s-ae-t:c#3:.25 ih-n:c#3:.25 "
        "dh-ah:c#3:.25 b-ae-k:e3:.5 r-ow:c#3:.75 "
        "r-ey-n:c#3:.25 aa-n:c#3:.25 dh-ah:c#3:.25 g-l-ae-s:e3:.5 l-ay-k:c#3:.25 ah:c#3:.25 r-ey:d#3:.25 "
        "d-iy:c#3:.25 ow:b2:.5 -:1.25 "
        "n-ow-b:c#3:.25 ah-d:c#3:.25 iy:c#3:.25 ae-s-k-t:e3:.5 w-eh-r:c#3:.25 ay:c#3:.25 g-ow:f#3:.5 -:.25 "
        "n-ow-b:c#3:.25 ah-d:c#3:.25 iy:c#3:.25 n-ow-z:e3:.75 "
        "t-uw:c#3:.25 m-ah-ch:c#3:.25 t-uw:c#3:.25 s-ey:e3:.5 ah-n-d:c#3:.25 n-ow:c#3:.25 w-eh-r:b2:.25 "
        "t-uw:c#3:.25 g-ow:g#2:1 -:.75"
    )
    other = (
        "w-er-k:c#3:.25 ih-ng:c#3:.25 dh-ah:c#3:.25 l-ey-t:e3:.5 sh-ih-f-t:c#3:.5 -:.25 k-aw-n-t:c#3:.25 "
        "ih-ng:c#3:.25 dh-ah:c#3:.25 t-ay-l-z:e3:.75 -:.5 "
        "s-ey-v:c#3:.25 ih-ng:c#3:.25 ah-p:c#3:.5 m-ay:c#3:.25 w-er-d-z:f#3:.5 f-ao-r:c#3:.25 ah:c#3:.25 "
        "l-ih:c#3:.25 t-ah-l:c#3:.25 w-ay-l:b2:.75 -:.5 "
        "b-eh:c#3:.25 t-er:c#3:.25 dh-ae-n:c#3:.25 ah:c#3:.25 r-ao-ng:e3:.5 w-ah-n:c#3:.5 -:.25 "
        "s-eh-d:c#3:.25 ih-t:c#3:.25 w-ih-dh:c#3:.25 ah:c#3:.25 s-m-ay-l:e3:.75 -:.25 "
        "h-ow-l-d:c#3:.25 ih-t:c#3:.25 d-aw-n:g#3:.5 h-ow-l-d:c#3:.25 ih-t:c#3:.25 d-aw-n:b2:.75 -:1.75"
    )
    for name in ("verse", "second"):
        start = song.section(name).bar
        for i, text in enumerate((bars, other, bars, other)):
            song.sing(voice, start + 4 * i, text, RAPPER, seed=i + len(name))
            song.sing(doubles, start + 4 * i, text, RAPPER, 0.7, (-0.6, 0.6)[i % 2], 0, 20 + i, truth=False)
    hook = (
        "h-ow-l-d:c#4:1 ih-t:e4:.5 d-aw-n:g#4:2 -:.5 f-ao-r:f#4:.5 m-iy:e4:2.5 -:1 h-ow-l-d:e4:1 ih-t:f#4:.5 "
        "d-aw-n:g#4:2 -:.5 b-ae-k:f#4:.5 r-ow:d#4:2.5 -:1"
    )
    for name in ("hook", "hook two", "last"):
        s = song.section(name)
        for bar in range(s.bar, s.bar + s.bars, 4):
            song.sing(voice, bar, hook, TENOR, 1.0)
            song.sing(doubles, bar, hook, ALTO, 0.9, 0.5, 12 if name == "last" else 0, 9, truth=False)
    voice.tone().send(delayed, 0.1, 60 / 90 * 0.5, 0.3, 3).send(reverb, 0.08, 0.8, seed="plate").through(
        driven, 1.5
    ).to("vocals", -14.5)
    doubles.tone(0).send(reverb, 0.2, 1.0, seed="plate").to("vocals", -23)
    return song.finish("last", -9.0)


def long_808(midi, seconds, velocity=0.8):
    """The long, distorted kick drum of a TR-808, played as a bass."""
    t = times(frames(seconds + 0.06))
    pitch = hertz(midi) * (1 + 1.6 * np.exp(-t / 0.016))
    phase = 2 * np.pi * np.cumsum(pitch) / 44100
    x = np.tanh(2.6 * np.sin(phase) * np.exp(-t / 0.9)) * velocity
    x *= np.minimum(1, t / 0.002) * np.clip((seconds + 0.05 - t) / 0.05, 0, 1)
    return np.stack([x, x]).astype(np.float32)


def night_ledger():
    song = Song(
        "trap_ebm_140",
        "Night Ledger",
        "Second Shift",
        "Trap",
        "Ebm",
        Grid.steady(140, 0.15),
        [
            Section("intro", 8, 3),
            Section("drop", 16, 8, "hook"),
            Section("verse", 16, 6),
            Section("drop", 16, 9, "hook two"),
            Section("breakdown", 8, 3),
            Section("verse", 16, 6, "second"),
            Section("drop", 16, 9, "last"),
            Section("outro", 8, 4),
        ],
        remark="Half-time: felt at 70, written at 140. The bass is an 808 that doubles as the kick.",
    )
    song.harmony("Ebm | Ebm | Bmaj7 | Bb7")
    kit = Kit(
        song.name,
        kick=(kick, dict(tune=50, length=0.14, punch=250, click=0.6, drive=2.5)),
        clap=(clap, dict(tone=1400, length=0.15)),
        snare=(snare, dict(tune=230, length=0.12, snap=0.7, bright=9000)),
        hat=(hat, dict(length=0.018, bright=1.05, air=0.4)),
        open=(hat, dict(length=0.13, bright=0.95)),
        rim=(rim, dict(tune=1900)),
        crash=(cymbal, dict(length=1.8)),
    )
    drums, full = song.bus(), song.where("drop", "verse")
    song.drums(drums, kit, {"kick": "9.....8...9.....|9..8......8..8.."}, full)
    song.drums(drums, kit, {"clap -4": "........9......."}, full + song.where("outro"))
    song.drums(
        drums,
        kit,
        {"snare -9": "........8.......", "open -15": "..........7.....|................"},
        song.where("drop"),
    )
    song.drums(drums, kit, {"hat -14": "8.6.8.6.8.6.8.6.|8.6.8.6.8.678787"}, full + song.where("outro"))
    song.drums(drums, kit, {"hat -16": "................88888888........"}, full[3::4], steps=32)
    song.drums(drums, kit, {"hat -15": "........................787878787878............"}, full[1::4], steps=48)
    song.drums(drums, kit, {"rim -15": "...7..7......7..|.....7......7.7."}, song.where("hook two", "last", "second"))
    song.crashes(drums, kit, "drop", level=0.25)
    drums.send(reverb, 0.08, 0.9, seed="room").through(driven, 1.9).to("drums", -13)
    bass = song.bus()
    bass.notes(
        long_808,
        song.line("0! - - - - - 0 - - - 0! - - - - - | 0! - - 0 - - - - - - 12 - - 7 - -", full, lowest=30, gate=1.0),
    )
    bass.duck(0.4, 0.2).to("bass", -13.5)
    keys = song.bus()
    figure = (
        "bb4:.5 gb5:.5 f5:.5 eb5:.5 bb4:.5 db5:.5 eb5:1 bb4:.5 gb5:.5 ab5:.5 gb5:.5 f5:.5 eb5:.5 db5:1 b4:.5 "
        "eb5:.5 gb5:.5 bb5:.5 ab5:.5 gb5:.5 f5:1 bb4:.5 d5:.5 f5:.5 ab5:.5 gb5:.5 f5:.5 d5:1"
    )
    keys.notes(GLASS, song.melody(figure, range(0, song.bars - 3, 4), velocity=0.7), humanize=0.003)
    keys.through(
        moving_filter,
        song.sweep(
            [(0, 900), (8, 6000), (24, 3000), (40, 8000), (56, 900), (64, 3500), (80, 8000), (100, 900)], resonance=1.1
        ),
    )
    keys.send(delayed, 0.3, 60 / 140).send(reverb, 0.45, 2.6, seed="hall").to("melody", -18.5)
    pad = song.bus()
    for beat, length, pitches in song.voicings(range(song.bars), 58, 4):
        pad.notes(STRINGS.but(cutoff=1100), [(beat, p, length, 0.6) for p in pitches])
    pad.send(reverb, 0.5, 3.0, seed="wide").duck(0.4).to("melody", -24)
    guitar = song.bus()
    guitar.notes(
        PLUCK,
        song.melody(
            "eb4:1.5 gb4:.5 bb4:1 ab4:1 gb4:1.5 f4:.5 eb4:2 eb4:1.5 gb4:.5 b4:1 bb4:1 ab4:1 f4:1 d4:2", range(24, 40, 4)
        ),
        humanize=0.005,
    )
    guitar.send(delayed, 0.3, 60 / 140 * 1.5).send(reverb, 0.4, 2.2, seed="hall").to("melody", -21)
    fx = song.bus()
    for bar in (8, 80):
        lead_in(fx, bar, 4, 0.5, seed=bar)
        landing(fx, bar, 0.5, bar)
    fx.to("melody", -26)
    voice, extra = song.bus(), song.bus()
    hook = (
        "r-ay-t:eb4:.5 ih-t:eb4:.5 d-aw-n:gb4:1 -:.5 r-ay-t:f4:.5 ih-t:eb4:.5 d-aw-n:db4:1.5 -:1 ow:bb3:.5 "
        "m-iy:db4:.5 s-ah-m:eb4:1 "
        "r-ay-t:eb4:.5 ih-t:eb4:.5 d-aw-n:gb4:1 -:.5 n-ay-t:ab4:.5 l-eh:gb4:.5 jh-er:f4:2 -:3"
    )
    verse = (
        "t-eh-n:eb3:.5 t-uw:eb3:.25 f-ay-v:eb3:.25 ah-p:gb3:.5 b-ay:eb3:.25 s-ih-k-s:eb3:.75 -:.5 "
        "k-ow-l-d:eb3:.5 t-r-eh-n:gb3:.5 ae-n-d:eb3:.25 ah:eb3:.25 k-ao:eb3:.25 f-iy:db3:.75 -:.5 "
        "ae-d:eb3:.25 d-ih-t:eb3:.25 ah-p:gb3:.75 -:.25 ae-d:eb3:.25 d-ih-t:eb3:.25 ah-p:bb3:.75 -:.25 "
        "n-ah-m:ab3:.25 b-er-z:gb3:.5 d-ow-n-t:f3:.5 l-ay:eb3:1 -:2.25"
    )
    for name in ("hook", "hook two", "last"):
        for i in range(0, 16, 4):
            song.sing(voice, song.section(name).bar + i, hook, TENOR, seed=i % 8)
            song.sing(
                extra, song.section(name).bar + i, hook, WHISPERY, 0.6, (-0.7, 0.7)[i // 4 % 2], 12, 30, truth=False
            )
    for name in ("verse", "second"):
        for i in range(0, 16, 4):
            song.sing(voice, song.section(name).bar + i, verse, RAPPER, seed=i)
    song.sing(voice, song.section("breakdown").bar, hook, WHISPERY)
    voice.tone().send(delayed, 0.15, 60 / 140, 0.4, 4).send(reverb, 0.15, 1.6, seed="plate").to("vocals", -15.5)
    extra.tone(0).send(reverb, 0.4, 2.0, seed="plate").to("vocals", -24)
    return song.finish("last", -8.0)


def gear_change():
    song = Song(
        "change_dm_100_128",
        "Gear Change",
        "Odd Harbor",
        "Electronic",
        "Dm",
        Grid.changing([(0, 100), (40 * 4, 128)], 0.25),
        [
            Section("intro", 8, 4),
            Section("verse", 16, 6),
            Section("breakdown", 8, 4),
            Section("build", 8, 6),
            Section("drop", 32, 9),
            Section("breakdown", 8, 4, "pause"),
            Section("drop", 16, 9, "last"),
            Section("outro", 16, 4),
        ],
        remark="100 BPM for 40 bars, then 128 from one downbeat to the next.",
    )
    song.harmony("Dm7 | Gm7 | Bbmaj7 | A7sus4")
    kit = house_kit(song.name, 52.0)
    kit.takes["snare"] = [snare(random_for(song.name, i), 190, 0.8, 0.18) for i in range(4)]
    kit.turn["snare"] = 0
    slow, fast = song.where("intro", "verse"), song.where("drop", "outro")
    drums = song.bus()
    song.drums(drums, kit, {"kick": "9.....8.9.......|9..8....9.8....."}, slow)
    song.drums(drums, kit, {"snare -3": "....9.......9..."}, slow)
    song.drums(drums, kit, {"hat -15": "8.6.8.678.6.8.6."}, song.where("verse"), swing=0.56)
    song.drums(drums, kit, {"conga -15": "7..6..7...6.7.6."}, song.where("verse"), swing=0.56)
    song.beat(drums, kit, fast, song.ends("drop"))
    song.drums(
        drums,
        kit,
        {"clap -7": "....9.......9...", "open -14": "..8...8...8...8."},
        song.where("drop") + song.where("outro")[:8],
    )
    song.drums(
        drums, kit, {"hat -18": "6373637363736374", "shaker -20": "5276527652765276"}, song.where("drop"), swing=0.54
    )
    roll(song, drums, kit, "snare", 32, 8, 0.5)
    roll(song, drums, kit, "clap", 76, 4, 0.4)
    song.crashes(drums, kit, "verse", "drop", "breakdown", "pause", "outro")
    drums.send(reverb, 0.1, 0.8, seed="drums").through(driven, 1.6).to("drums", -12.5)
    bass = song.bus()
    bass.notes(
        ORGAN_BASS, song.line("0! - - . . . 0 . 7 - . 10 . 12 . .", song.where("verse", "intro"), lowest=31, swing=0.56)
    )
    bass.notes(ORGAN_BASS, song.line(". . 0! . . 0 12 . . . 0! . 0 . 12 10", fast[:-8], lowest=31, swing=0.54))
    bass.duck(0.5, 0.4).to("bass", -16.5)
    keys = song.bus()
    keys.notes(
        tine,
        song.stabs("8---..6...7-....", song.where("intro", "verse", "breakdown", "pause"), 63, 4, 0.75, 0.56),
        humanize=0.005,
    )
    keys.notes(
        Patch("saw", voices=5, detune=13, width=0.7, cutoff=2400, sweep=1.4, sweep_time=0.12, decay=0.2, sustain=0.3),
        song.stabs("8..8..8...8..8..", song.where("drop"), 63, 4, 0.8, 0.54, 0.18),
    )
    keys.send(delayed, 0.25, 0.35).send(reverb, 0.25, 1.8, seed="hall").duck(0.3).to("melody", -19)
    strings = song.bus()
    for beat, length, pitches in song.voicings(song.where("breakdown", "build", "drop", "pause"), 70, 4):
        strings.notes(STRINGS, [(beat, p, length, 0.7) for p in pitches])
    strings.through(moving_filter, song.sweep([(24, 600), (40, 7000), (56, 2500), (72, 900), (80, 7000), (96, 2000)]))
    strings.send(reverb, 0.4, 2.8, seed="wide").duck(0.5).to("melody", -22)
    fx = song.bus()
    for bar in (40, 80):
        lead_in(fx, bar, 8 if bar == 40 else 4, 0.5, seed=bar, tone=146.8)
        landing(fx, bar, 0.6, bar)
    fx.to("melody", -24)
    voice = song.bus()
    slowly = (
        "t-ey-k:a4:1 ih-t:g4:.5 s-l-ow:f4:2 -:.5 t-ey-k:g4:1 ih-t:f4:.5 s-l-ow:d4:2 -:.5 dh-ah:d4:.5 r-ow-d:f4:1 "
        "w-ih-l:g4:.5 ow:a4:.5 p-ah-n:c5:1.5 -:4"
    )
    faster = "n-aw:a4:.5 g-ow:c5:1.5 -:1 n-aw:a4:.5 g-ow:d5:1.5 -:1 f-ae:c5:.5 s-t-er:a4:.5 n-aw:g4:2 -:7"
    for bar in (8, 12, 16, 20, 24, 28):
        song.sing(voice, bar, slowly, ALTO, seed=bar % 8)
    for bar in range(48, 96, 8):
        if bar != 72:
            song.sing(voice, bar, faster, ALTO, seed=bar % 16)
            song.sing(voice, bar + 4, faster, ALTO, seed=bar % 16 + 1)
    voice.tone().send(delayed, 0.2, 0.35).send(reverb, 0.25, 1.8, seed="plate").to("vocals", -16)
    return song.finish("drop", -8.6)
