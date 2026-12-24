"""Pop: a short intro with a pickup, and a dance-pop one."""

from drums import Kit, clap, cymbal, hat, kick, rim, shaker, skin, snare, tambourine
from effects import delayed, driven, moving_filter, reverb, widened
from grid import Grid
from song import Section, Song
from synth import FINGER_BASS, MARIMBA, MUTED, PIANO, PLUCK, Patch
from tracks.melodic import PAD, SUPERSAW, arpeggio
from transitions import landing, lead_in, roll
from voice import ALTO, SOPRANO, TENOR, WHISPERY

SYNTH_BASS = Patch(
    "saw",
    voices=2,
    detune=5,
    width=0.05,
    cutoff=480,
    sweep=1.8,
    sweep_time=0.09,
    decay=0.2,
    sustain=0.6,
    release=0.04,
    sub=0.7,
    drive=1.0,
)


def pop_kit(name, tune=55.0):
    return Kit(
        name,
        kick=(kick, dict(tune=tune, length=0.2, punch=210, click=0.5, drive=1.8)),
        snare=(snare, dict(tune=192, length=0.18, snap=0.85, bright=8500, crack=0.7)),
        clap=(clap, dict(tone=1250, length=0.14)),
        ghost=(snare, dict(tune=205, length=0.06, snap=0.5, bright=6000, crack=0.1)),
        hat=(hat, dict(length=0.03, air=0.6)),
        open=(hat, dict(length=0.14, bright=0.92)),
        crash=(cymbal, dict(length=1.8)),
        shaker=(shaker, {}),
        tamb=(tambourine, {}),
        rim=(rim, {}),
        tom=(skin, dict(tune=135, length=0.25, slap=0.15)),
        low=(skin, dict(tune=92, length=0.3, slap=0.15, pan=0.2)),
    )


def say_it_twice():
    # The singer starts a beat and a half before the first downbeat.
    song = Song(
        "pop_c_104",
        "Say It Twice",
        "June Parade",
        "Pop",
        "C",
        Grid.steady(104, 1.25),
        [
            Section("intro", 4, 4),
            Section("verse", 16, 5),
            Section("build", 4, 6, "pre"),
            Section("drop", 16, 8, "chorus"),
            Section("verse", 8, 5, "second"),
            Section("build", 4, 6, "pre two"),
            Section("drop", 16, 8, "chorus two"),
            Section("breakdown", 8, 4, "bridge"),
            Section("drop", 16, 9, "last"),
            Section("outro", 4, 4),
        ],
        remark="A vocal pickup of 1.5 beats before the first downbeat, 4 bars of intro, a last chorus of 16 and a short end.",
    )
    song.harmony("C | G/B | Am7 | Fmaj7")
    song.harmony("F | G | Am | G", "pre", "pre two")
    song.harmony("Am7 | F | C/E | G", "bridge")
    kit, drums = pop_kit(song.name), song.bus()
    chorus, verse = song.where("chorus", "chorus two", "last"), song.where("verse", "second")
    song.drums(drums, kit, {"kick": "9.....7.9.7....."}, verse)
    song.drums(drums, kit, {"kick": "9...9...9...9.7."}, chorus)
    song.drums(drums, kit, {"snare -4": "....8.......8...", "ghost -18": ".......4.5......"}, verse, swing=0.53)
    song.drums(drums, kit, {"snare -2": "....9.......9...", "clap -9": "....9.......9..."}, chorus)
    song.drums(drums, kit, {"hat -17": "7.5.7.5.7.5.7.54"}, verse + song.where("intro")[2:], swing=0.53)
    song.drums(
        drums,
        kit,
        {"open -17": "..7...7...7...7.", "shaker -19": "6474647464746474", "tamb -18": "....8.......8..."},
        chorus,
        swing=0.53,
    )
    for name in ("pre", "pre two"):
        roll(song, drums, kit, "tom", song.section(name).bar, 4, 0.4, 16)
        song.drums(drums, kit, {"kick": "9...9...9...9..."}, range(song.section(name).bar, song.section(name).bar + 3))
    song.drums(
        drums,
        kit,
        {"tom -8": "........9.8.....", "low -7": "............9.8."},
        song.ends("chorus", "chorus two", "last"),
    )
    song.crashes(drums, kit, "chorus", "chorus two", "last", "verse", level=0.25)
    drums.send(reverb, 0.1, 0.9, seed="room").through(driven, 1.6).to("drums", -13.5)
    bass = song.bus()
    bass.notes(SYNTH_BASS, song.line("0! - . 0 - . 0 . 0 - . 0 12 . 7 .", chorus, lowest=31))
    bass.notes(
        FINGER_BASS,
        song.line("0! - - - - . 0 . 0 - - . . . 7 .", verse + song.where("bridge", "pre", "pre two"), lowest=31),
        humanize=0.004,
    )
    bass.duck(0.35, 0.35).to("bass", -17.5)
    keys = song.bus()
    keys.notes(PIANO, song.stabs("8---7---7---7-6-", chorus + song.where("pre", "pre two"), 64, 4, 0.8), humanize=0.004)
    keys.notes(
        PIANO, song.stabs("7-------........", song.where("bridge", "intro", "outro"), 62, 4, 0.7), humanize=0.006
    )
    keys.send(reverb, 0.2, 1.6, seed="hall").to("melody", -20)
    guitar = song.bus()
    guitar.notes(MUTED, song.stabs("7.5.6.4.7.5.6.5.", verse + chorus, 60, 3, 0.75, 0.53, 0.2), humanize=0.004)
    guitar.notes(
        PLUCK,
        arpeggio(song, song.where("intro", "verse", "bridge"), "0 . 2 . 3 . 2 . 4 . 3 . 2 . 1 .", 64, 0.7),
        humanize=0.005,
    )
    guitar.through(widened, 0.016, 0.5).send(reverb, 0.2, 1.4, seed="room").to("melody", -21)
    pad = song.bus()
    for beat, length, pitches in song.voicings(chorus + song.where("bridge", "pre", "pre two"), 67, 4):
        pad.notes(PAD, [(beat, p, length, 0.6) for p in pitches])
    pad.send(reverb, 0.4, 2.5, seed="wide").duck(0.3).to("melody", -24)
    mallet = song.bus()
    mallet.notes(
        MARIMBA, song.melody("g5:.5 e5:.5 c5:.5 e5:.5 g5:1 a5:.5 g5:.5 -:1 d5:.5 g5:.5 b5:.5 a5:.5 g5:1", chorus[::2])
    )
    mallet.send(delayed, 0.3, 60 / 104 * 0.75).to("melody", -24)
    fx = song.bus()
    for name in ("chorus", "chorus two", "last"):
        lead_in(fx, song.section(name).bar, 2, 0.5)
    fx.to("melody", -28)

    voice, choir = song.bus(), song.bus()
    # Eight bars less the pickup that belongs to the next phrase.
    first = (
        "ay:g4:.5 n-ow:a4:.5 y-uw:g4:.5 s-eh-d:c5:1 ih-t:b4:.5 l-aa-s-t:g4:1 n-ay-t:a4:1 -:.5 "
        "w-ih-dh:g4:.5 y-ao-r:a4:.5 h-ae-n-d:b4:1 aa-n:a4:.5 dh-ah:g4:.5 d-ao-r:d4:1.5 -:.5 "
        "b-ah-t:e4:.5 ay:g4:.5 w-aa-z:a4:.5 h-ae-f:c5:1 ah:b4:.5 s-l-iy-p:a4:1.5 -:.5 "
        "s-ow:a4:.5 s-ey:g4:.5 ih-t:f4:.5 w-ah-n-s:g4:1 m-ao-r:e4:2 -:.5"
    )
    pre = (
        "ae-n-d:f4:.5 ih-f:g4:.5 dh-ah:a4:.5 l-ay-n:c5:1 g-ow-z:b4:.5 d-eh-d:g4:1 -:.5 ay-l:a4:.5 d-r-ay-v:c5:.5 "
        "t-uw:b4:.5 y-uw:c5:1 ih-n:b4:.5 s-t-eh-d:d5:3 -:4"
    )
    hook = (
        "s-ey:e5:1 ih-t:d5:.5 t-w-ay-s:c5:1.5 -:1 s-ey:d5:1 ih-t:b4:.5 l-aw-d:g4:1.5 -:.5 s-ow:g4:.5 "
        "dh-ah:a4:.5 h-ow-l:c5:.5 s-t-r-iy-t:e5:1 n-ow-z:d5:1 -:1 "
        "w-ah-t:c5:.5 w-iy:c5:.5 f-aw-n-d:d5:1 aw-t:c5:2 -:.5"
    )
    for start, seed in ((4, 1), (12, 2), (40, 3)):
        for i in range(0, 8, 4):
            song.sing(voice, start + i, first, ALTO, seed=seed + i)
    song.sing(voice, -0.375, "s-ey:e4:.5 ih-t:g4:.5 t-w-ay-s:c5:2.5 -:1 ow:e5:.75 ow:d5:.75 ow:c5:2 -:4", ALTO)
    for name in ("pre", "pre two"):
        song.sing(voice, song.section(name).bar, pre, ALTO)
    for name in ("chorus", "chorus two", "last"):
        start = song.section(name).bar
        for i in range(0, 16, 4):
            song.sing(voice, start + i, hook, ALTO, seed=i % 8)
            song.sing(choir, start + i, hook, TENOR, 0.8, -0.6, -12, 9, truth=False)
            song.sing(choir, start + i, hook, WHISPERY, 0.7, 0.6, 0, 10, truth=False)
    for i in (0, 4):
        song.sing(
            voice,
            song.section("bridge").bar + i,
            "k-iy-p:c5:1 dh-ah:b4:.5 l-ay-t:a4:2.5 -:1 k-iy-p:c5:1 dh-ah:d5:.5 l-ay-t:e5:3.5 -:.5 ao-n:d5:4 -:1.5",
            SOPRANO,
            seed=i,
        )
    voice.tone().send(delayed, 0.12, 60 / 104 * 0.5).send(reverb, 0.16, 1.5, seed="plate").to("vocals", -14.5)
    choir.tone(0).send(reverb, 0.35, 1.8, seed="plate").to("vocals", -22)
    return song.finish("last", -8.8)


def open_window():
    song = Song(
        "dancepop_g_128",
        "Open Window",
        "June Parade",
        "Dance Pop",
        "G",
        Grid.steady(128, 0.02),
        [
            Section("intro", 8, 4),
            Section("verse", 16, 5),
            Section("build", 8, 6),
            Section("drop", 16, 8),
            Section("verse", 16, 5, "second"),
            Section("build", 8, 6, "rise"),
            Section("drop", 16, 9, "again"),
            Section("breakdown", 12, 3),
            Section("drop", 16, 9, "last"),
            Section("outro", 8, 5),
        ],
        remark="The breakdown is 12 bars, so phrases after it don't start at multiples of 8 from the top.",
    )
    song.harmony("G | D | Em7 | Cadd9")
    song.harmony("Cadd9 | D | Em7 | G/B", "verse", "second", "breakdown")
    kit, drums = pop_kit(song.name, 51.0), song.bus()
    drops = song.where("drop")
    song.beat(
        drums,
        kit,
        song.where("intro", "drop", "outro") + song.where("second"),
        song.ends("drop", "second"),
        fills=("9...9...9.......",),
    )
    song.drums(drums, kit, {"kick": "9...............", "rim -15": "....7.......7..."}, range(8, 24))
    song.drums(drums, kit, {"clap -6": "....9.......9..."}, drops + song.where("second", "outro"))
    song.drums(drums, kit, {"open -15": "..8...8...8...8.", "hat -18": "7474747474747475"}, drops + song.where("outro"))
    song.drums(drums, kit, {"shaker -20": "5374537453745374"}, song.where("verse", "second", "build"), swing=0.52)
    for name in ("build", "rise"):
        roll(song, drums, kit, "snare", song.section(name).bar, 8, 0.45)
        song.drums(drums, kit, {"kick": "9...9...9...9..."}, range(song.section(name).bar, song.section(name).bar + 6))
    song.crashes(drums, kit, "drop", "second", "outro", "breakdown", level=0.25)
    drums.send(reverb, 0.09, 0.9, seed="room").through(driven, 1.7).to("drums", -12.5)
    bass = song.bus()
    bass.notes(SYNTH_BASS, song.line(". . 0! . . . 0! . . . 0! . . 0 12 .", drops, lowest=31))
    bass.notes(
        SYNTH_BASS,
        song.line("0 - - - - - - - - - - - - . 7 .", song.where("verse", "second", "build"), lowest=31, velocity=0.6),
    )
    bass.duck(0.5, 0.45).to("bass", -16.5)
    chords = song.bus()
    chords.notes(
        SUPERSAW.but(voices=7, cutoff=4200),
        song.stabs("8..8..8...8..8..|8..8..8...8.8.8.", drops, 65, 4, 0.8, 0.5, 0.2),
    )
    chords.send(reverb, 0.25, 1.8, seed="arena").duck(0.5, 0.4).to("melody", -18)
    pluck = song.bus()
    pluck.notes(
        PLUCK,
        arpeggio(
            song,
            song.where("intro", "verse", "build", "second", "breakdown", "outro"),
            "0 . 2 3 . 2 4 . 3 . 5 4 . 3 2 .",
            64,
            0.75,
        ),
    )
    pluck.through(
        moving_filter,
        song.sweep(
            [(0, 1200), (8, 5000), (24, 4000), (32, 12000), (72, 12000), (90, 2500), (100, 9000)], resonance=1.2
        ),
    )
    pluck.send(delayed, 0.35, 0.75 * 60 / 128).send(reverb, 0.25, 2.0, seed="hall").to("melody", -20)
    lead = song.bus()
    lead.notes(
        SUPERSAW.but(voices=5, cutoff=6000, glide_from=-1.0),
        song.melody(
            "d5:.75 d5:.25 b4:.5 d5:.5 g5:1 f#5:1 e5:.75 e5:.25 d5:.5 b4:.5 a4:2 g5:.75 g5:.25 f#5:.5 g5:.5 "
            "b5:1 a5:1 g5:.75 e5:.25 d5:.5 b4:.5 d5:2",
            drops[::4],
        ),
    )
    lead.send(delayed, 0.3, 0.75 * 60 / 128).send(reverb, 0.25, 2.0, seed="arena").duck(0.3).to("melody", -19)
    pad = song.bus()
    for beat, length, pitches in song.voicings(song.where("build", "drop", "breakdown"), 66, 4):
        pad.notes(PAD, [(beat, p, length, 0.6) for p in pitches])
    pad.send(reverb, 0.4, 3.0, seed="wide").duck(0.5).to("melody", -24)
    fx = song.bus()
    for name in ("drop", "again", "last"):
        bar = song.section(name).bar
        lead_in(fx, bar, 4, 0.5, seed=bar, tone=196.0)
        landing(fx, bar, 0.6, bar)
    fx.to("melody", -24)
    voice, choir = song.bus(), song.bus()
    verse = (
        "l-iy-v:b4:1 dh-ah:a4:.5 w-ih-n:g4:.5 d-ow:a4:1 ow-p:b4:.5 ah-n:a4:1.5 -:1 l-eh-t:g4:.5 dh-ah:a4:.5 "
        "s-ih:b4:.5 t-iy:d5:1 ih-n:b4:2 -:1.5 "
        "ay:e4:.5 h-er-d:g4:1 y-ao-r:f#4:.5 r-ey:g4:.5 d-iy:a4:.5 ow:b4:1.5 -:1 th-r-uw:a4:.5 dh-ah:g4:.5 "
        "w-ao-l:a4:1 ah:b4:.5 g-eh-n:g4:2.5 -:1.5"
    )
    rise = "h-ay:b4:1 er:a4:.5 -:.5 h-ay:b4:1 er:d5:.5 -:.5 g-eh-t:e5:1 m-iy:d5:1 h-ay:b4:1.5 er:a4:.5 -:8"
    drop = (
        "ow-p:d5:.5 ah-n:e5:.5 w-ih-n:d5:.75 d-ow:b4:1.25 -:1 k-ah-m:d5:.5 ih-n:e5:.5 k-ah-m:g5:1 ih-n:d5:1.5 "
        "-:.5 ow-p:d5:.5 ah-n:e5:.5 w-ih-n:d5:.75 d-ow:b4:1.25 -:1 ae-n-d:a4:.5 s-t-ey:b4:1 -:2.5"
    )
    for name in ("verse", "second"):
        for i in (0, 4, 8, 12):
            song.sing(voice, song.section(name).bar + i, verse, SOPRANO, seed=i % 8 + len(name))
    for name in ("build", "rise"):
        for i in (0, 4):
            song.sing(voice, song.section(name).bar + i, rise, SOPRANO, seed=i)
    for i in (0, 4, 8):
        song.sing(
            voice, song.section("breakdown").bar + i, verse if i < 8 else rise, WHISPERY if i == 0 else SOPRANO, seed=i
        )
    for name in ("again", "last"):
        for i in range(0, 16, 4):
            song.sing(voice, song.section(name).bar + i, drop, SOPRANO, seed=i % 8)
            song.sing(choir, song.section(name).bar + i, drop, ALTO, 0.7, 0.6, -12, 11, truth=False)
            song.sing(choir, song.section(name).bar + i, drop, WHISPERY, 0.7, -0.6, 0, 12, truth=False)
    voice.tone().send(delayed, 0.18, 0.75 * 60 / 128).send(reverb, 0.22, 1.8, seed="plate").to("vocals", -15.5)
    choir.tone(0).send(reverb, 0.35, 2.0, seed="plate").to("vocals", -23)
    return song.finish("last", -8.2)
