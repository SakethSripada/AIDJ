"""Disco played by hand, and the kind of house that filters such a record."""

from drums import Kit, cowbell, cymbal, hat, kick, skin, snare, tambourine
from effects import delayed, driven, moving_filter, reverb, widened
from grid import Grid
from song import Section, Song
from synth import FINGER_BASS, MUTED, Patch, tine
from tracks.house import STRINGS, house_kit
from tracks.pop import SYNTH_BASS
from transitions import landing, lead_in, roll
from voice import ALTO, CHOPPED, SOPRANO, TENOR

BRASS = Patch(
    "saw",
    voices=4,
    detune=9,
    width=0.5,
    cutoff=1500,
    sweep=1.3,
    sweep_time=0.09,
    attack=0.018,
    decay=0.25,
    sustain=0.7,
    release=0.09,
    glide_from=-0.6,
)
VIOLINS = STRINGS.but(cutoff=3400, attack=0.06, release=0.25, vibrato=14)


def mirrorball_hotel():
    sections = [
        Section("intro", 8, 5),
        Section("verse", 16, 6),
        Section("build", 8, 7, "pre"),
        Section("drop", 16, 8, "chorus"),
        Section("verse", 16, 6, "second"),
        Section("drop", 16, 9, "chorus two"),
        Section("breakdown", 16, 5, "break"),
        Section("drop", 16, 9, "last"),
        Section("outro", 8, 6),
    ]
    # Drummers push into a chorus and settle back in a verse.
    push = (
        (0, 0.992),
        (8, 1.0),
        (30, 1.004),
        (36, 1.014),
        (48, 1.012),
        (54, 1.0),
        (64, 1.006),
        (70, 1.016),
        (80, 1.01),
        (88, 0.996),
        (96, 1.01),
        (104, 1.02),
        (128, 1.012),
    )
    song = Song(
        "disco_cm_118",
        "Mirrorball Hotel",
        "The Velvet Exits",
        "Disco",
        "Cm",
        Grid.played(117.6, 120, "Marlene", 0.62, push=push),
        sections,
        remark="Played without a click: tempo wanders by about 2 %, beats by about 4 ms. Every beat is in 'beats'.",
    )
    song.harmony("Cm9 | Fm9 | Bb13 | Ebmaj9 | Abmaj7 | Dm7b5 | G7 | Cm9")
    song.harmony("Fm9 | Bb13 | Cm9 | Cm9", "break")
    kit = Kit(
        song.name,
        kick=(kick, dict(tune=60, length=0.14, punch=150, click=0.6, drive=1.2, knock=0.25)),
        snare=(snare, dict(tune=178, length=0.16, snap=0.75, bright=6500, crack=0.6)),
        ghost=(snare, dict(tune=180, length=0.06, snap=0.4, bright=4500, crack=0.1)),
        hat=(hat, dict(length=0.035, bright=0.9, air=0.4)),
        open=(hat, dict(length=0.12, bright=0.85, air=0.4)),
        crash=(cymbal, dict(length=1.6)),
        tamb=(tambourine, {}),
        conga=(skin, dict(tune=215, pan=-0.4)),
        low=(skin, dict(tune=160, length=0.2, pan=-0.3)),
        bell=(cowbell, {}),
        tom=(skin, dict(tune=140, length=0.24)),
        floor=(skin, dict(tune=95, length=0.3, pan=0.3)),
    )
    drums, all_bars = song.bus(), range(song.bars)
    ends = song.ends("intro", "verse", "pre", "drop", "break")
    song.beat(drums, kit, all_bars, ends, fills=("9...9...9...9...", "9...9...9.7.9..."))
    song.drums(drums, kit, {"snare -3": "....9.......9..."}, [b for b in all_bars if b not in ends], human=0.003)
    song.drums(
        drums,
        kit,
        {"snare -4": "....9...6.679..8", "tom -8": "..........8.....", "floor -7": "..............9."},
        ends,
        human=0.004,
    )
    song.drums(drums, kit, {"ghost -17": ".......4......4.|.4.....5........"}, song.where("verse", "drop"), human=0.004)
    song.drums(drums, kit, {"hat -16": "8.6.8.6.8.6.8.6.", "open -15": "..8...8...8...8."}, all_bars, human=0.003)
    song.drums(drums, kit, {"tamb -17": "6.5.8.5.6.5.8.5."}, song.where("drop", "pre"), human=0.004)
    song.drums(
        drums,
        kit,
        {"conga -15": "7..6..77..6..6.5|..6..77...6.77.6", "low -14": "...8....8......7"},
        song.where("verse", "drop", "break"),
        human=0.005,
    )
    song.drums(drums, kit, {"bell -19": "7...7.7.7...7.7."}, song.where("break")[8:], human=0.003)
    song.crashes(drums, kit, "verse", "drop", "break", "outro", level=0.25)
    drums.send(reverb, 0.12, 0.7, seed="studio").through(driven, 1.5).to("drums", -13)
    bass = song.bus()
    line = "0! . 0 12 . 0 12 . 0! . 7 12 . 0 10 12 | 0! . 12 . 0 . 12 0 . 0 7 . 10 . 12 11"
    bass.notes(FINGER_BASS, song.line(line, all_bars, lowest=32, gate=0.8), humanize=0.005)
    bass.duck(0.2, 0.2).to("bass", -16)
    guitar = song.bus()
    guitar.notes(
        MUTED,
        song.stabs(
            "7.467.46.647.465|7.46.467.4676.46",
            song.where("verse", "drop", "pre", "outro") + song.where("break")[8:],
            67,
            4,
            0.7,
            0.5,
            0.12,
        ),
        humanize=0.004,
    )
    guitar.through(widened, 0.012, 0.6).send(reverb, 0.12, 0.9, seed="studio").to("melody", -21)
    keys = song.bus()
    keys.notes(tine, song.stabs("8---..7.....6---", all_bars, 61, 4, 0.7), humanize=0.007)
    keys.send(reverb, 0.15, 1.2, seed="studio").to("melody", -21.5)
    strings = song.bus()
    for beat, length, pitches in song.voicings(song.where("pre", "drop", "break"), 72, 3):
        strings.notes(VIOLINS, [(beat, p, length * 0.97, 0.7) for p in pitches])
    run = "g5:.25 ab5:.25 bb5:.25 c6:.25 d6:.5 c6:.5 g5:1 -:1"
    strings.notes(VIOLINS, song.melody(run, [b + 7 for b in range(24, 112, 8) if song.where("drop", "pre").count(b)]))
    strings.send(reverb, 0.35, 2.2, seed="hall").to("melody", -20.5)
    brass = song.bus()
    hits = song.stabs(
        "8.....8.........|........7.7.8---", song.where("drop") + song.where("intro"), 65, 4, 0.85, 0.5, 0.18
    )
    brass.notes(BRASS, hits, humanize=0.006)
    brass.send(reverb, 0.2, 1.3, seed="studio").to("melody", -20.5)
    voice, choir = song.bus(), song.bus()
    verse = (
        "ch-eh-k:g4:.5 m-iy:g4:.5 ih-n:bb4:.5 t-ah:ab4:.5 n-ay-t:g4:1.5 -:1.5 ao-l:f4:.5 dh-ah:g4:.5 "
        "l-ay-t-s:ab4:1 aa-r:g4:.5 l-ow:f4:1.5 -:1 "
        "k-iy:f4:.5 ah-n:f4:.5 dh-ah:g4:.5 t-ey:ab4:.5 b-ah-l:bb4:1 -:1.5 n-ow:g4:.5 b-ah:bb4:.5 d-iy:ab4:.5 "
        "n-iy-d-z:g4:1 t-uw:f4:.5 n-ow:eb4:1.5 -:.5"
    )
    hook = (
        "s-p-ih-n:c5:1 m-iy:d5:.5 r-aw-n-d:eb5:2 -:1 m-ih:c5:.5 r-er:d5:.5 b-ao-l:c5:1.5 -:1 s-p-ih-n:bb4:1 "
        "m-iy:c5:.5 r-aw-n-d:d5:2 -:.5 "
        "t-ih-l:bb4:.5 dh-ah:c5:.5 m-ao-r:bb4:1 n-ih-ng:g4:1.5 -:.5"
    )
    for name in ("verse", "second"):
        for i in (0, 4, 8, 12):
            song.sing(voice, song.section(name).bar + i, verse, ALTO, seed=i + len(name))
    for name in ("chorus", "chorus two", "last"):
        for i in (0, 4, 8, 12):
            song.sing(voice, song.section(name).bar + i, hook, ALTO, seed=i % 8)
            for pan, singer, shift in ((-0.7, SOPRANO, 0), (0.7, TENOR, -12)):
                song.sing(choir, song.section(name).bar + i, hook, singer, 0.7, pan, shift, 15, truth=False)
    voice.tone().send(delayed, 0.12, 0.25).send(reverb, 0.2, 1.6, seed="plate").to("vocals", -15.5)
    choir.tone(0).send(reverb, 0.3, 1.8, seed="plate").to("vocals", -21)
    return song.finish("last", -9.5)


def corner_booth():
    song = Song(
        "house_em_126",
        "Corner Booth",
        "Odd Harbor",
        "Filter House",
        "Em",
        Grid.steady(126, 0.0),
        [
            Section("intro", 16, 4),
            Section("drop", 16, 7, "groove"),
            Section("breakdown", 8, 4),
            Section("build", 8, 6),
            Section("drop", 32, 9, "last"),
            Section("breakdown", 8, 3, "dip"),
            Section("drop", 32, 8, "after"),
            Section("outro", 16, 5),
        ],
        remark="16th swing 55 %. One loop of two chords' worth of disco through a filter. Mixes well with house_am_124.",
    )
    song.harmony("Em9 | Am9 | Em9 | Bm7")
    swing, kit, drums = 0.55, house_kit(song.name, 50.0), song.bus()
    beats, ends = song.where("intro", "drop", "outro"), song.ends("intro", "drop")
    song.beat(drums, kit, beats, ends, fills=("9...9...9....9..", "9...9..........."))
    song.drums(drums, kit, {"clap -7": "....9.......9..."}, beats[8:])
    song.drums(drums, kit, {"open -13": "..9...9...9...9."}, song.where("drop") + song.where("intro")[8:])
    song.drums(
        drums,
        kit,
        {"hat -18": "5274527452745275", "tamb -19": "....7..5....7..."},
        song.where("drop", "outro", "breakdown", "dip"),
        swing=swing,
    )
    song.drums(
        drums,
        kit,
        {"conga -16": "..7..6.7..6.7..6", "low -15": "7.....7...7....."},
        song.where("last", "after"),
        swing=swing,
    )
    roll(song, drums, kit, "clap", 40, 8, 0.4, 16)
    song.crashes(drums, kit, "drop", "breakdown", "dip", "outro")
    drums.send(reverb, 0.07, 0.6, seed="booth").through(driven, 1.8).to("drums", -12.5)
    bass = song.bus()
    bass.notes(
        SYNTH_BASS,
        song.line(
            "0! . 0 . 12 . 0 12 . 0 . 7 . 10 12 . | 0! . 0 . 12 . 0 12 . 7 . 5 . 3 2 .",
            song.where("drop") + song.where("outro")[:8],
            lowest=31,
            swing=swing,
        ),
    )
    bass.duck(0.5, 0.4).to("bass", -16.5)
    sample = song.bus()
    places = song.where("drop", "breakdown", "build", "dip") + song.where("intro")[8:]
    sample.notes(MUTED, song.stabs("7.6.57.67.6.75.6", places, 67, 4, 0.7, swing, 0.12), 1.0)
    sample.notes(tine, song.stabs("8--..8....7--...", places, 62, 4, 0.8, swing), 0.8)
    sample.notes(
        VIOLINS,
        song.melody(
            "b5:1.5 a5:.25 g5:.25 e5:2 c6:1.5 b5:.25 a5:.25 g5:2 b5:1 d6:.5 b5:.5 g5:1 e5:1 f#5:2 a5:1 f#5:1",
            places[::4],
        ),
        0.35,
    )
    sample.notes(BRASS, song.stabs("................|............7.8.", places, 64, 3, 0.8, swing, 0.18), 0.8)
    sample.through(driven, 1.5).through(
        moving_filter,
        song.sweep(
            [
                (8, 350),
                (16, 1400),
                (31, 2200),
                (32, 500),
                (47, 9000),
                (48, 9000),
                (79, 9000),
                (80, 400),
                (87, 5000),
                (88, 9000),
                (112, 9000),
                (120, 1200),
            ],
            resonance=2.4,
        ),
    )
    sample.send(reverb, 0.1, 1.0, seed="studio").duck(0.6, 0.7, 1.3).to("melody", -16.5)
    fx = song.bus()
    lead_in(fx, 48, 8, 0.5)
    for bar in (48, 88):
        landing(fx, bar, 0.5, bar)
    fx.to("melody", -26)
    voice = song.bus()
    chops = "uw:e5:.5 -:.25 uw:g5:.25 -:.5 ah:e5:.5 -:2 uw:d5:.5 -:.25 uw:e5:.25 -:.5 ah:b4:1 -:1.5"
    for bar in song.where("last", "after")[::4]:
        song.sing(voice, bar, chops, CHOPPED, seed=bar % 8)
    line = "g-eh-t:e4:.5 ah-n:g4:.5 d-aw-n:a4:1 -:.5 t-uw:g4:.5 dh-ah:e4:.5 k-ao-r:g4:.5 n-er:e4:1.5 b-uw-th:e4:1.5 -:1"
    for bar in list(range(32, 48, 4)) + [80, 84]:
        song.sing(voice, bar, line, TENOR, seed=bar % 8)
    voice.tone().duck(0.3).send(delayed, 0.3, 0.75 * 60 / 126).send(reverb, 0.2, 1.4, seed="plate").to("vocals", -18.5)
    return song.finish("last", -8.3)
