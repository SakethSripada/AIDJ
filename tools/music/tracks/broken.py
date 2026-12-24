"""Broken beats: drum and bass, and future bass."""

from drums import Kit, clap, cymbal, hat, kick, rim, shaker, snare
from effects import curve, delayed, driven, moving_filter, reverb, widened
from grid import Grid
from song import Section, Song
from synth import GLASS, PIANO, Patch, tine
from tracks.melodic import PAD, SUPERSAW, arpeggio
from transitions import landing, lead_in, reversed_cymbal, roll
from voice import ALTO, CHOPPED, SOPRANO, WHISPERY

NEURO = Patch(
    "saw",
    voices=4,
    detune=26,
    width=0.5,
    cutoff=700,
    sweep=0.8,
    sweep_time=0.25,
    resonance=1.6,
    tracking=0.2,
    attack=0.004,
    decay=0.8,
    sustain=0.85,
    release=0.04,
    drive=2.5,
)
SUB = Patch("triangle", cutoff=160, tracking=0.6, attack=0.006, decay=1.0, sustain=0.9, release=0.05, drive=0.4)
STAB = Patch(
    "square",
    voices=4,
    detune=14,
    width=0.8,
    cutoff=1200,
    sweep=2.2,
    sweep_time=0.1,
    decay=0.16,
    sustain=0.2,
    release=0.2,
)


def breaks_kit(name, tune=54.0, pitch=205.0):
    return Kit(
        name,
        kick=(kick, dict(tune=tune, length=0.17, punch=260, click=0.6, drive=2.4)),
        snare=(snare, dict(tune=pitch, length=0.17, snap=0.9, bright=9000, crack=0.8)),
        ghost=(snare, dict(tune=pitch * 1.3, length=0.07, snap=0.6, bright=5500, crack=0.2)),
        hat=(hat, dict(length=0.03, air=0.55)),
        open=(hat, dict(length=0.12, bright=0.9, air=0.5)),
        ride=(cymbal, dict(length=0.4, low=4200, ping=0.4)),
        crash=(cymbal, dict(length=1.6)),
        shaker=(shaker, {}),
        rim=(rim, {}),
    )


def undertow():
    song = Song(
        "dnb_dm_174",
        "Undertow",
        "Kelp",
        "Drum and Bass",
        "Dm",
        Grid.steady(174, 0.22),
        [
            Section("intro", 32, 4),
            Section("build", 16, 6),
            Section("drop", 32, 9),
            Section("verse", 16, 7),
            Section("breakdown", 32, 3),
            Section("build", 16, 6, "rise"),
            Section("drop", 48, 10, "last"),
            Section("outro", 16, 5),
        ],
        remark="Two-step at 174; half time in the first build.",
    )
    song.harmony("Dm | Dm | Bb | C | Dm | Dm | Bb | A7")
    song.harmony("Dm9 | Dm9 | Bbmaj7 | Bbmaj7 | Gm9 | Gm9 | A7sus4 | A7", "breakdown", "rise")
    kit = breaks_kit(song.name)
    full, ends = song.where("drop", "verse"), song.ends("drop", "verse")
    drums = song.bus()
    step = "9.........9.....|9..5......9....."
    song.drums(drums, kit, {"kick": step}, [b for b in full if b not in ends])
    song.drums(drums, kit, {"kick": "9.....9...9....."}, ends + song.where("outro"))
    song.drums(drums, kit, {"snare -1": "....9.......9..."}, full + song.where("outro"))
    song.drums(drums, kit, {"ghost -15": ".......5.6.....4|..4....5.6...4.6"}, full, swing=0.53)
    song.drums(drums, kit, {"snare -7": "..........6.7788"}, ends[1::2])
    song.drums(
        drums, kit, {"hat -14": "8.6.7.6.8.6.7.64"}, full + song.where("intro")[8:] + song.where("outro"), swing=0.53
    )
    song.drums(drums, kit, {"ride -14": "8...8...8...8..."}, song.where("last") + song.where("drop")[16:32])
    song.drums(drums, kit, {"shaker -20": "4676467646764676"}, song.where("intro")[16:] + full, swing=0.53)
    song.drums(drums, kit, {"kick": "9...............", "snare -3": "........9......."}, song.where("build")[:14])
    song.drums(drums, kit, {"rim -13": "....7.......7..."}, song.where("intro")[16:])
    roll(song, drums, kit, "ghost", song.section("rise").bar + 8, 8, 0.6)
    song.crashes(drums, kit, "drop", "verse", "build", "outro", "breakdown", level=0.3)
    drums.send(reverb, 0.09, 0.8, seed="drums").through(driven, 2.0).to("drums", -11.5)

    low, growl = song.bus(), song.bus()
    line = "0! - - - . . 0 - - . . 0 - - 3 - | 0 - - - . . 7 - - . . 5 - 3 - ."
    notes = song.line(line, song.where("drop", "verse"), lowest=26)
    low.notes(SUB, [(b, m + 12 if m < 28 else m, n, v) for b, m, n, v in notes])
    low.notes(
        SUB,
        song.line(
            "0 - - - - - - - - - - - - - - -",
            song.where("breakdown")[16:] + song.where("rise"),
            lowest=26,
            velocity=0.5,
        ),
    )
    growl.notes(NEURO, [(b, m + 12, n, v) for b, m, n, v in song.line(line, song.where("drop"), lowest=26)])
    wobble = [
        (bar + i / 8, (420, 1900, 700, 2600, 500, 3400, 900, 1500)[(i + bar) % 8])
        for bar in range(0, song.bars)
        for i in range(8)
    ]
    growl.through(moving_filter, song.sweep(wobble, resonance=2.2)).through(widened, 0.009, 0.4)
    low.duck(0.75, 0.55).to("bass", -18)
    growl.duck(0.7, 0.55).to("bass", -18)

    pads = song.bus()
    for beat, length, pitches in song.voicings(song.where("intro", "breakdown", "build", "verse"), 62, 4):
        pads.notes(PAD, [(beat, p, length, 0.7) for p in pitches])
    pads.through(
        moving_filter,
        song.sweep([(0, 400), (32, 2500), (48, 5000), (80, 1500), (96, 900), (128, 3500), (144, 9000), (192, 700)]),
    )
    pads.send(reverb, 0.5, 3.5, seed="wide").duck(0.5).to("melody", -21)
    keys = song.bus()
    keys.notes(
        GLASS,
        arpeggio(
            song, song.where("intro") + song.where("breakdown", "rise"), "0 . . 2 . . 5 . 3 . . 6 . 4 . .", 69, 0.6
        ),
    )
    keys.send(delayed, 0.5, 0.75 * 60 / 174, 0.6, 8).send(reverb, 0.4, 3.0, seed="wide").to("melody", -23)
    stab = song.bus()
    stab.notes(
        STAB,
        song.stabs(
            "8..........7....|................|......8....7....|................",
            song.where("drop", "verse"),
            65,
            3,
            0.8,
            length=0.18,
        ),
    )
    stab.send(delayed, 0.4, 0.75 * 60 / 174, 0.55).send(reverb, 0.4, 2.2, seed="hall").duck(0.3).to("melody", -21)
    fx = song.bus()
    for bar, length in ((48, 8), (144, 16)):
        lead_in(fx, bar, length, 0.5, seed=bar, tone=73.4)
        landing(fx, bar, 0.6, bar)
    fx.to("melody", -23)
    voice = song.bus()
    phrase = (
        "p-uh-l:d5:3 m-iy:c5:1 ah-n:a4:2 d-er:f4:6 -:4 p-uh-l:d5:3 m-iy:e5:1 d-aw-n:f5:4 -:1 t-uw:d5:1 y-uw:e5:5 -:1"
    )
    for bar in (96, 104, 112, 120):
        song.sing(voice, bar, phrase, ALTO, seed=bar % 16)
    for bar in range(144, 192, 16):
        song.sing(voice, bar + 8, phrase, WHISPERY, 0.6, seed=2)
    voice.tone().send(delayed, 0.35, 1.5 * 60 / 174, 0.5, 5).send(reverb, 0.5, 3.0, seed="plate").to("vocals", -17)
    return song.finish("last", -7.8, air=-27.0)


def low_cloud():
    song = Song(
        "dnb_bb_172",
        "Low Cloud",
        "Kelp",
        "Liquid Drum and Bass",
        "Bb",
        Grid.steady(172, 4.65),
        [
            Section("intro", 16, 3),
            Section("intro", 16, 5, "intro b"),
            Section("drop", 32, 7),
            Section("breakdown", 16, 3),
            Section("build", 8, 5),
            Section("drop", 48, 8, "last"),
            Section("outro", 16, 4),
        ],
        remark="The file starts with 4.65 seconds of digital silence.",
    )
    song.harmony("Bbmaj9 | Gm9 | Ebmaj9 | F7sus4", every=2)
    kit = breaks_kit(song.name, 50.0, 188.0)
    full, ends = song.where("intro b", "drop", "outro"), song.ends("drop")
    drums = song.bus()
    song.drums(drums, kit, {"kick": "9.........8.....|9.8.......8....."}, full)
    song.drums(drums, kit, {"snare -3": "....9.......9..."}, [b for b in full if b not in ends])
    song.drums(drums, kit, {"snare -4": "....9..7..7.9..8"}, ends)
    song.drums(drums, kit, {"ghost -16": ".......5.5....4.|.4.....5.6......"}, full, swing=0.55, human=0.003)
    song.drums(drums, kit, {"hat -16": "7.547.647.547.65"}, full + song.where("intro")[8:], swing=0.55, human=0.002)
    song.drums(drums, kit, {"ride -17": "7...6...7...6.4."}, song.where("last"), human=0.002)
    song.drums(drums, kit, {"shaker -20": "4666466646664666"}, song.where("drop", "breakdown", "build"), swing=0.55)
    roll(song, drums, kit, "ghost", song.section("build").bar + 4, 4, 0.4, 16)
    song.crashes(drums, kit, "drop", "intro b", "outro", "breakdown", level=0.2)
    drums.send(reverb, 0.12, 1.0, seed="room").through(driven, 1.4).to("drums", -12.5)
    low = song.bus()
    low.notes(
        SUB,
        song.line("0 - - - - . 0 - - - 7 - . 5 - - | 0 - - - - - . 0 - - 12 - 7 - - .", song.where("drop"), lowest=31),
    )
    low.duck(0.6, 0.5).to("bass", -17)
    keys = song.bus()
    keys.notes(
        tine,
        song.stabs(
            "8-----..6---..5-|..7---....6--...",
            song.where("intro", "drop", "breakdown", "build") + song.where("outro")[:8],
            64,
            5,
            0.75,
        ),
        humanize=0.004,
    )
    keys.send(reverb, 0.3, 2.0, seed="hall").duck(0.2).to("melody", -19)
    pad = song.bus()
    for beat, length, pitches in song.voicings(song.where("drop", "breakdown", "build"), 67, 4):
        pad.notes(PAD.but(cutoff=2200), [(beat, p, length, 0.6) for p in pitches])
    pad.send(reverb, 0.5, 3.5, seed="wide").duck(0.4).to("melody", -24)
    piano = song.bus()
    riff = "d5:1 f5:.5 d5:.5 c5:1.5 bb4:.5 a4:1 bb4:1 -:2 g5:1 f5:.5 d5:.5 f5:1.5 d5:.5 c5:1 d5:.5 c5:.5 a4:1 -:1"
    piano.notes(PIANO, song.melody(riff, list(range(48, 64, 4)) + list(range(104, 136, 4))), humanize=0.005)
    piano.send(delayed, 0.3, 0.75 * 60 / 172).send(reverb, 0.35, 2.6, seed="hall").to("melody", -21)
    voice, behind = song.bus(), song.bus()
    lines = (
        "l-ow:d5:2 k-l-aw-d:f5:4 -:1 k-ah-m:g5:1 d-aw-n:f5:2 t-uw:d5:1 m-iy:c5:4 -:1 "
        "ay:bb4:1 k-ae-n:c5:1 s-iy:d5:2 dh-ah:c5:1 s-iy:bb4:4.5 -:7.5"
    )
    for bar in list(range(64, 88, 8)) + list(range(32, 64, 16)) + list(range(88, 136, 8)):
        song.sing(voice, bar, lines, ALTO, seed=bar % 3)
        if bar >= 104:
            song.sing(behind, bar, lines, SOPRANO, 0.5, -0.6, -5, 7, truth=False)
            song.sing(behind, bar, lines, WHISPERY, 0.5, 0.6, 0, 8, truth=False)
    voice.tone().send(delayed, 0.2, 1.5 * 60 / 172).send(reverb, 0.35, 2.4, seed="plate").to("vocals", -16.5)
    behind.tone(0).send(reverb, 0.5, 2.4, seed="plate").to("vocals", -24)
    return song.finish("last", -8.8, air=-28.0)


def sugar_glass():
    song = Song(
        "futurebass_ab_150",
        "Sugar Glass",
        "Popsicle Riot",
        "Future Bass",
        "Ab",
        Grid.steady(150, 0.4),
        [
            Section("intro", 8, 3),
            Section("verse", 16, 4),
            Section("build", 8, 6),
            Section("drop", 16, 9),
            Section("verse", 16, 4, "second"),
            Section("build", 8, 6, "rise"),
            Section("drop", 16, 10, "last"),
            Section("breakdown", 8, 3),
            Section("drop", 16, 9, "again"),
            Section("outro", 8, 3),
        ],
        remark="Half-time drums: many programs will say 75. The breakdown leads straight into a drop.",
    )
    song.harmony("Dbmaj9 | Eb6 | Fm7 | Ab/C")
    song.harmony("Dbmaj9 | Eb | Ab | Fm7", "verse", "second")
    kit = Kit(
        song.name,
        kick=(kick, dict(tune=46, length=0.3, punch=240, click=0.5, drive=2.2)),
        snare=(snare, dict(tune=210, length=0.24, snap=1.0, bright=10000, crack=0.9)),
        clap=(clap, dict(tone=1350, length=0.2, spread=0.9)),
        hat=(hat, dict(length=0.025)),
        open=(hat, dict(length=0.15, bright=0.9)),
        crash=(cymbal, dict(length=2.2)),
        rim=(rim, {}),
    )
    drums, drops = song.bus(), song.where("drop")
    song.drums(drums, kit, {"kick": "9.....8...8.....|9.....8......8.."}, drops)
    song.drums(drums, kit, {"snare -1": "........9.......", "clap -7": "........9......."}, drops)
    song.drums(drums, kit, {"hat -15": "8.6.7.6.8.6.7776|8.6.7.6.8.676.66"}, drops)
    song.drums(drums, kit, {"open -15": "......7.......7."}, drops)
    song.drums(
        drums,
        kit,
        {
            "kick -3": "9.........7.....",
            "clap -10": "........8.......",
            "hat -20": "7.5.7.5.7.5.7.56",
            "rim -18": "...5..5......5..",
        },
        song.where("verse", "second"),
    )
    for name in ("build", "rise"):
        roll(song, drums, kit, "snare", song.section(name).bar, 8, 0.45)
        song.drums(
            drums, kit, {"kick -3": "9...9...9...9..."}, range(song.section(name).bar, song.section(name).bar + 7)
        )
    song.crashes(drums, kit, "drop", "verse", "second", "outro", level=0.3)
    drums.send(reverb, 0.14, 1.4, seed="arena").through(driven, 1.6).to("drums", -12)
    bass = song.bus()
    bass.notes(SUB.but(cutoff=260, drive=1.5), song.line("0! - - - - - 0 - - - 0 - 12 - 0 -", drops, lowest=29))
    bass.notes(
        SUB,
        song.line("0 - - - - - - - . . 0 - - - . .", song.where("verse", "second", "build"), lowest=29, velocity=0.6),
    )
    bass.duck(0.8, 0.8).to("bass", -16.5)

    chords = song.bus()
    big = SUPERSAW.but(cutoff=4200, voices=9)
    for beat, length, pitches in song.voicings(drops, 65, 4):
        for octave, force in ((0, 0.85), (12, 0.6)):
            chords.notes(big, [(beat, p + octave, length * 0.98, force) for p in pitches])
    # The tremolo that makes the style: eighths, then triplets, then sixteenths in the last bar of four.
    points = []
    for bar in drops:
        rate = (8, 8, 12, 16)[bar % 4]
        for i in range(rate):
            points += [
                (float(song.grid.seconds(bar * 4 + (i + part) * 4 / rate)), value)
                for part, value in ((0.02, 1.0), (0.45, 0.8), (0.9, 0.12))
            ]
    chords.sound *= curve(song.length, points)
    chords.duck(0.85, 0.7).send(reverb, 0.18, 1.8, seed="arena").to("melody", -15.5)
    keys = song.bus()
    keys.notes(
        tine,
        song.stabs(
            "8---..6-..7---..|6-..7---....6---",
            song.where("intro", "verse", "second", "breakdown", "build", "outro"),
            63,
            4,
            0.7,
        ),
        humanize=0.004,
    )
    keys.send(reverb, 0.3, 2.2, seed="hall").to("melody", -20)
    bells = song.bus()
    bells.notes(
        GLASS,
        arpeggio(song, song.where("second", "build", "drop", "intro"), "4 . 6 5 . 7 . 5 4 . 3 . 6 . 5 .", 68, 0.6),
    )
    bells.send(delayed, 0.4, 0.75 * 60 / 150).send(reverb, 0.3, 2.5, seed="wide").duck(0.4).to("melody", -24)
    fx = song.bus()
    for name in ("drop", "last", "again"):
        bar = song.section(name).bar
        lead_in(fx, bar, 8 if name != "again" else 4, 0.5, seed=bar, tone=103.8)
        landing(fx, bar, 0.7, bar)
        fx.put(bar * 4 - 4, reversed_cymbal(kit.next("crash"), 240 / 150), 0.3)
    fx.to("melody", -22)

    voice, chop = song.bus(), song.bus()
    verse = (
        "y-uw:eb5:.5 m-ey-d:eb5:.5 ah:c5:.5 k-ae:db5:.5 s-ah-l:c5:1 -:.5 aw-t:bb4:.5 ah-v:ab4:.5 "
        "sh-uh:bb4:.5 g-er:c5:1.5 -:1.5 "
        "ae-n-d:ab4:.5 n-aw:bb4:.5 ih-t-s:c5:.5 s-t-aa-r:eb5:.5 t-ih-ng:c5:.5 t-uw:bb4:.5 r-ey-n:ab4:2 -:3"
    )
    rise = "k-ah-m:ab4:1 ah:bb4:.5 l-ay-v:c5:1.5 -:1 k-ah-m:bb4:1 ah:c5:.5 l-ay-v:eb5:1.5 -:1"
    for bar in list(song.where("verse", "second"))[::4]:
        song.sing(voice, bar, verse, SOPRANO, seed=bar % 8)
    for name in ("build", "rise"):
        for i in range(0, 8, 2):
            song.sing(voice, song.section(name).bar + i, rise, SOPRANO, seed=i % 4)
    song.sing(voice, song.section("breakdown").bar, verse, WHISPERY)
    cut = (
        "ah:c5:.5 iy:eb5:.25 -:.25 ah:c5:.25 -:.25 ow:ab5:.5 -:.5 iy:g5:.25 iy:eb5:.25 ah:c5:.5 -:.5 ah:eb5:.5 "
        "iy:f5:.25 -:.25 ah:eb5:.25 -:.25 ow:c5:.5 -:.5 iy:bb4:.5 ah:c5:.5 -:.5"
    )
    for bar in drops[::2]:
        song.sing(chop, bar, cut, CHOPPED, 1.0, seed=bar % 4)
    voice.tone().send(delayed, 0.2, 0.75 * 60 / 150).send(reverb, 0.3, 2.2, seed="plate").to("vocals", -16)
    chop.tone(0).duck(0.5).send(delayed, 0.35, 0.75 * 60 / 150, 0.5).send(reverb, 0.3, 2.0, seed="plate").to(
        "vocals", -17
    )
    return song.finish("last", -7.8, air=-27.0)
