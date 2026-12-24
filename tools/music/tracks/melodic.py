"""Melodic house and trance: arpeggios, long basses, supersaws and wide rooms."""

from drums import Kit, clap, cymbal, hat, kick, rim, shaker, skin, snare
from effects import delayed, driven, moving_filter, reverb, widened
from grid import Grid
from song import Section, Song
from synth import PIANO, Patch
from transitions import landing, lead_in, reversed_cymbal, roll
from voice import SOPRANO, WHISPERY

ARP = Patch(
    "saw",
    voices=2,
    detune=7,
    width=0.6,
    cutoff=900,
    sweep=2.4,
    sweep_time=0.1,
    resonance=1.6,
    decay=0.16,
    sustain=0.2,
    release=0.12,
)
REESE = Patch(
    "saw",
    voices=3,
    detune=13,
    width=0.25,
    cutoff=260,
    sweep=1.2,
    sweep_time=0.3,
    resonance=1.2,
    tracking=0.3,
    attack=0.01,
    decay=0.5,
    sustain=0.75,
    release=0.08,
    sub=0.8,
    drive=0.8,
)
PAD = Patch(
    "saw", voices=7, detune=14, width=1.0, cutoff=1500, tracking=0.5, attack=0.6, decay=2.0, sustain=0.9, release=1.2
)
LEAD = Patch(
    "hollow",
    voices=3,
    detune=8,
    width=0.5,
    cutoff=2600,
    sweep=1.0,
    sweep_time=0.3,
    resonance=1.3,
    attack=0.01,
    decay=0.5,
    sustain=0.6,
    release=0.25,
    vibrato=9,
)
SUPERSAW = Patch(
    "saw",
    voices=9,
    detune=24,
    width=0.95,
    cutoff=5200,
    sweep=0.8,
    sweep_time=0.4,
    tracking=0.6,
    attack=0.005,
    decay=0.6,
    sustain=0.8,
    release=0.2,
)
TRANCE_BASS = Patch(
    "saw",
    voices=2,
    detune=6,
    width=0.1,
    cutoff=380,
    sweep=2.6,
    sweep_time=0.05,
    resonance=1.5,
    tracking=0.3,
    decay=0.11,
    sustain=0.3,
    release=0.03,
    sub=0.6,
    drive=1.0,
)


def deep_kit(name, tune=47.0):
    return Kit(
        name,
        kick=(kick, dict(tune=tune, length=0.3, punch=210, click=0.25)),
        clap=(clap, dict(tone=1050, length=0.17)),
        snare=(snare, dict(tune=196, length=0.2, bright=8500)),
        hat=(hat, dict(length=0.028, air=0.7)),
        open=(hat, dict(length=0.16, bright=0.92, air=0.7)),
        shaker=(shaker, dict(length=0.05)),
        rim=(rim, {}),
        ride=(cymbal, dict(length=0.5, low=4800, ping=0.3)),
        crash=(cymbal, dict(length=2.0)),
        tom=(skin, dict(tune=120, length=0.25, slap=0.08, pan=0.2)),
    )


def arpeggio(song, bars, steps, center=62, velocity=0.75):
    """steps picks a note of the chord for each sixteenth, counting on into higher octaves; '.' is a rest."""
    out, steps = [], steps.replace("|", " ").split()
    for beat, beats, pitches in song.voicings(bars, center, 4):
        for i in range(int(round(beats * 4))):
            step = steps[int(round(beat * 4) + i) % len(steps)]
            if step == ".":
                continue
            n = int(step)
            accent = (1.0, 0.7, 0.85, 0.75)[i % 4]
            out.append((beat + i / 4, pitches[n % len(pitches)] + 12 * (n // len(pitches)), 0.22, velocity * accent))
    return out


def far_shore():
    song = Song(
        "melodic_cm_122",
        "Far Shore",
        "Lena Aster",
        "Melodic House",
        "Cm",
        Grid.steady(122, 0.31),
        [
            Section("intro", 16, 3),
            Section("intro", 16, 5, "intro b"),
            Section("verse", 16, 6),
            Section("breakdown", 16, 3),
            Section("build", 8, 5),
            Section("drop", 32, 8),
            Section("breakdown", 16, 2, "still"),
            Section("build", 8, 6, "rise"),
            Section("drop", 16, 9, "last"),
            Section("outro", 16, 4),
        ],
        remark="Mixes well with melodic_gm_123.",
    )
    song.harmony("Cm9 | Cm9 | Abmaj7 | Abmaj7 | Ebadd9 | Ebadd9 | Bb | Bb6")
    kit = deep_kit(song.name)
    beats, ends = song.where("intro", "verse", "drop", "outro"), song.ends("verse", "drop")
    drums = song.bus()
    song.beat(drums, kit, beats, ends, fills=("9...9...9.......", "9...9...9...9.7."))
    song.drums(drums, kit, {"clap -11": "....8.......8..."}, song.where("verse", "drop") + song.where("outro")[:8])
    song.drums(drums, kit, {"open -17": "..8...8...8...8."}, song.where("drop"))
    song.drums(
        drums,
        kit,
        {"hat -20": "..73..73..73.473", "shaker -22": "3575357535753575"},
        song.where("intro b", "verse", "drop", "outro"),
        swing=0.52,
    )
    song.drums(drums, kit, {"rim -19": "...6..6...6...5.|......6...6..5.."}, song.where("intro b", "verse", "last"))
    song.drums(drums, kit, {"tom -15": "..............7.|..........7..65."}, song.where("drop"))
    for name in ("build", "rise"):
        s = song.section(name)
        roll(song, drums, kit, "snare", s.bar + 4, 4, 0.3, 16)
    for bar in song.starts("drop", "breakdown", "verse", "outro"):
        drums.put(bar * 4, kit.next("crash"), 0.18)
        drums.put(bar * 4 - 4, reversed_cymbal(kit.next("crash"), 240 / 122), 0.12)
    drums.send(reverb, 0.12, 1.2, seed="studio").through(driven, 1.3).to("drums", -13.5)

    bass = song.bus()
    bass.notes(
        REESE,
        song.line(
            "0 - - . 0 . 0 - . 0 - . 0 . 12 . | 0 - - . 0 . 0 - . 0 - . 7 - 10 .",
            song.where("verse", "drop"),
            lowest=32,
        ),
    )
    bass.notes(
        REESE,
        song.line("0 - - - - - - - - - - - - - - -", song.where("breakdown", "build")[8:], lowest=32, velocity=0.4),
    )
    bass.duck(0.7, 0.6).to("bass", -17.5)

    arp = song.bus()
    arp.notes(
        ARP,
        arpeggio(
            song,
            song.where("intro b", "verse", "breakdown", "build", "drop") + song.where("outro")[:12],
            "0 2 1 3 4 2 3 1 0 2 5 3 4 2 6 3",
            60,
        ),
    )
    arp.through(
        moving_filter,
        song.sweep(
            [
                (16, 500),
                (48, 1600),
                (64, 900),
                (72, 7000),
                (104, 2500),
                (106, 600),
                (128, 8000),
                (144, 3000),
                (160, 500),
            ]
        ),
    )
    arp.send(delayed, 0.45, 0.75 * 60 / 122, 0.55, 7).send(reverb, 0.3, 3.0, seed="wide").duck(0.4).to("melody", -21)
    pad = song.bus()
    for beat, length, pitches in song.voicings(song.where("intro", "breakdown", "build", "drop"), 63, 4):
        pad.notes(PAD, [(beat, p, length, 0.7) for p in pitches])
    pad.through(
        moving_filter,
        song.sweep([(0, 350), (32, 900), (48, 1200), (72, 4500), (104, 1800), (112, 600), (128, 6000), (144, 2500)]),
    )
    pad.send(reverb, 0.5, 4.0, seed="wide").duck(0.65).to("melody", -23)
    lead = song.bus()
    tune = (
        "g5:1.5 f5:.5 eb5:2 -:1 d5:.5 eb5:.5 f5:1 g5:3 -:2 c5:.5 d5:.5 eb5:1 -:3 bb4:1.5 c5:.5 g4:4 -:2 d5:1 "
        "eb5:.5 f5:.5 d5:4 -:4"
    )
    lead.notes(
        LEAD,
        song.melody(
            tune,
            song.starts("drop") + [song.section("drop").bar + b for b in (8, 16, 24)] + [song.section("last").bar + 8],
        ),
    )
    lead.send(delayed, 0.4, 0.75 * 60 / 122).send(reverb, 0.45, 3.5, seed="wide").duck(0.25).to("melody", -22)
    fx = song.bus()
    for bar in (72, 128):
        lead_in(fx, bar, 8, 0.5, seed=bar)
        landing(fx, bar, 0.5, bar)
    fx.to("melody", -26)

    voice = song.bus()
    first = (
        "s-ey-l:g4:1.5 m-iy:f4:.5 h-ow-m:eb4:3 -:3 ow:c5:.75 v-er:c5:.75 dh-ah:bb4:.5 l-ay-n:g4:3 -:3 "
        "w-eh-r:eb4:1 dh-ah:f4:.5 w-ao:g4:1 t-er:f4:1.5 -:.5 k-iy-p-s:eb4:1 dh-ah:d4:.5 t-ay-m:d4:4 -:6"
    )
    second = (
        "f-aa-r:g4:3 sh-ao-r:eb4:4 -:1 f-aa-r:c5:3 sh-ao-r:g4:4 -:1 "
        "ay:bb4:.5 k-ae-n:g4:.5 h-ih-r:f4:1 y-uw:g4:2 -:.5 k-ao:f4:1 l-ih-ng:d4:4.5 -:6"
    )
    for name in ("breakdown", "still"):
        song.sing(voice, song.section(name).bar, first, SOPRANO)
        song.sing(voice, song.section(name).bar + 8, second, SOPRANO)
    song.sing(voice, 40, first, WHISPERY, 0.6)
    for bar in (88, 128):
        song.sing(voice, bar, second, SOPRANO)
        for pan, shift in ((-0.8, 0), (0.8, 12)):
            song.sing(voice, bar, second, WHISPERY, 0.3, pan, shift, 5 + shift, truth=False)
    voice.tone().send(delayed, 0.25, 1.5 * 60 / 122, 0.4, 4).send(reverb, 0.45, 3.0, seed="plate").to("vocals", -17.5)
    return song.finish("last", -9.0)


def tidal_clock():
    song = Song(
        "melodic_gm_123",
        "Tidal Clock",
        "Lena Aster",
        "Melodic House",
        "Gm",
        Grid.steady(123, 0.0),
        [
            Section("intro", 32, 4),
            Section("verse", 16, 6),
            Section("build", 8, 6),
            Section("drop", 32, 8),
            Section("breakdown", 24, 3),
            Section("build", 8, 6, "rise"),
            Section("drop", 32, 9, "last"),
            Section("outro", 16, 4),
        ],
        remark="No singer. The first beat is the first sample. The second breakdown is 24 bars.",
    )
    song.harmony("Gm7 | Gm7 | Ebmaj7 | F")
    song.harmony("Gm9 | Dm7 | Ebmaj9 | Cm7", "breakdown", "rise", "last")
    kit = deep_kit(song.name, 49.0)
    beats, ends = song.where("intro", "verse", "drop", "outro"), song.ends("verse", "drop")
    drums = song.bus()
    song.beat(drums, kit, beats, ends, fills=("9...9...9..9..9.", "9...9..........."))
    song.drums(drums, kit, {"clap -10": "....8.......8..."}, beats[16:])
    song.drums(drums, kit, {"open -16": "..8...8...8...8."}, song.where("drop", "verse"))
    song.drums(
        drums, kit, {"hat -20": "6374637463746375"}, song.where("intro")[8:] + song.where("drop", "outro"), swing=0.51
    )
    song.drums(drums, kit, {"tom -13": "...7..7..7..7...|...7..7..7..7.5."}, song.where("verse", "drop"))
    song.drums(drums, kit, {"ride -20": "7.5.7.5.7.5.7.5."}, song.where("last"))
    for name in ("build", "rise"):
        roll(song, drums, kit, "clap", song.section(name).bar, 8, 0.35, 16)
    song.crashes(drums, kit, "drop", "breakdown", "outro")
    drums.send(reverb, 0.1, 1.0, seed="studio").through(driven, 1.5).to("drums", -13)
    bass = song.bus()
    bass.notes(
        REESE.but(cutoff=340, sweep_time=0.12, sustain=0.5),
        song.line(
            ". . 0 0 . . 0 12 . . 0 0 . 7 0 . | . . 0 0 . . 0 12 . . 0 0 . 10 12 .",
            song.where("intro")[16:] + song.where("verse", "drop"),
            lowest=31,
        ),
    )
    bass.duck(0.6, 0.45).to("bass", -17)
    pluck = song.bus()
    pluck.notes(
        ARP.but(shape="hollow", cutoff=1300),
        arpeggio(
            song,
            song.where("verse", "drop", "breakdown", "build") + song.where("intro")[24:] + song.where("outro")[:8],
            "4 . . 3 . . 5 . 2 . . 4 . 3 . 6 | 4 . . 3 . . 5 . 2 . 1 . 0 . 3 .",
            64,
        ),
    )
    pluck.through(
        moving_filter,
        song.sweep(
            [
                (24, 700),
                (48, 2500),
                (56, 6000),
                (60, 3000),
                (88, 1000),
                (112, 1500),
                (120, 9000),
                (152, 2500),
                (164, 700),
            ]
        ),
    )
    pluck.send(delayed, 0.5, 0.75 * 60 / 123, 0.6, 8).send(reverb, 0.35, 2.5, seed="wide").duck(0.3).to("melody", -20)
    pad = song.bus()
    for beat, length, pitches in song.voicings(song.where("breakdown", "build", "drop"), 60, 4):
        pad.notes(PAD.but(cutoff=2400), [(beat, p, length, 0.7) for p in pitches])
    pad.through(moving_filter, song.sweep([(48, 400), (56, 3000), (64, 1200), (88, 500), (120, 7000), (128, 3500)]))
    pad.send(reverb, 0.4, 3.5, seed="wide").duck(0.75, 0.8).to("melody", -22)
    piano = song.bus()
    tune = "d5:1.5 bb4:.5 g4:1 a4:1 -:.5 f4:.5 a4:1 c5:1 d5:1 -:1 bb4:1.5 g4:.5 f4:1 g4:1 -:4"
    piano.notes(PIANO, song.melody(tune, range(88, 120, 4)) + song.melody(tune, range(136, 152, 4), 12), humanize=0.004)
    piano.send(delayed, 0.3, 0.75 * 60 / 123).send(reverb, 0.5, 3.2, seed="hall").to("melody", -22)
    fx = song.bus()
    for bar in (56, 120):
        lead_in(fx, bar, 8, 0.5, seed=bar, tone=98.0)
        landing(fx, bar, 0.5, bar)
    fx.through(widened).to("melody", -26)
    return song.finish("last", -8.8)


def halcyon_drive():
    song = Song(
        "trance_fsharpm_138",
        "Halcyon Drive",
        "Mira Volt",
        "Trance",
        "F#m",
        Grid.steady(138, 0.12),
        [
            Section("intro", 16, 5),
            Section("intro", 16, 6, "intro b"),
            Section("verse", 16, 7),
            Section("breakdown", 24, 3),
            Section("build", 8, 6),
            Section("drop", 32, 10),
            Section("drop", 16, 8, "after"),
            Section("outro", 16, 5),
        ],
        remark="A semitone from techno_fm_134, and relative to nothing else here.",
    )
    song.harmony("F#m | F#m | D | E")
    song.harmony("F#m | D | A | E | F#m | D | Bm7 | C#m7", "breakdown", "build", "drop", "after")
    kit = deep_kit(song.name, 52.0)
    beats, ends = song.where("intro", "verse", "drop", "outro"), song.ends("intro", "verse", "drop")
    drums = song.bus()
    song.beat(drums, kit, beats, ends, fills=("9...9...9...9..9", "9...9...9......."))
    song.drums(drums, kit, {"clap -9": "....9.......9..."}, beats[8:-8])
    song.drums(drums, kit, {"open -13": "..9...9...9...9."}, beats[8:])
    song.drums(drums, kit, {"hat -19": "7575757575757575"}, song.where("intro b", "verse", "drop"))
    song.drums(drums, kit, {"ride -18": "8.6.8.6.8.6.8.6."}, song.where("drop"))
    song.drums(drums, kit, {"snare -12": "............7787"}, ends[1::2])
    roll(song, drums, kit, "snare", 72, 8, 0.5)
    song.crashes(drums, kit, "intro", "verse", "breakdown", "drop", "outro", level=0.28)
    drums.send(reverb, 0.1, 1.0, seed="arena").through(driven, 1.7).to("drums", -12.5)
    bass = song.bus()
    bass.notes(
        TRANCE_BASS,
        song.line(
            ". 0 0 0! . 0 0 12 . 0 0 0! . 0 12 0",
            song.where("intro b", "verse", "drop") + song.where("outro")[:8],
            lowest=30,
        ),
    )
    bass.notes(
        REESE.but(cutoff=200),
        song.line("0 - - - - - - - - - - - - - - -", song.where("breakdown")[8:], lowest=30, velocity=0.4),
    )
    bass.duck(0.45, 0.3).to("bass", -16.5)

    theme = (
        "c#5:.75 c#5:.75 b4:.5 a4:1 c#5:1 d5:.75 d5:.75 c#5:.5 a4:2 e5:.75 e5:.75 d5:.5 c#5:1 a4:1 b4:1.5 "
        "g#4:.5 e4:1 g#4:1 "
        "a4:.75 a4:.75 b4:.5 c#5:1 f#5:1 e5:.75 d5:.75 c#5:.5 d5:2 b4:.75 b4:.75 c#5:.5 d5:1 f#5:1 e5:1.5 d5:.5 c#5:2"
    )
    lead = song.bus()
    places = [56, 64, 80, 88, 96, 104, 112, 120]
    lead.notes(SUPERSAW, song.melody(theme, places) + song.melody(theme, places[2:6], 12, 0.5))
    lead.through(moving_filter, song.sweep([(56, 500), (72, 1500), (80, 12000), (112, 12000), (128, 2500)]))
    lead.send(delayed, 0.35, 0.75 * 60 / 138, 0.5).send(reverb, 0.3, 2.8, seed="arena").duck(0.35, 0.5).to(
        "melody", -17.5
    )
    chords = song.bus()
    chords.notes(
        SUPERSAW.but(voices=7, cutoff=3200), song.stabs("8--8--8--8--8-8-", song.where("drop", "after"), 61, 4, 0.7)
    )
    chords.send(reverb, 0.3, 2.4, seed="arena").duck(0.6, 0.6).to("melody", -20)
    pad = song.bus()
    for beat, length, pitches in song.voicings(song.where("breakdown", "build", "drop"), 61, 4):
        pad.notes(PAD, [(beat, p, length, 0.7) for p in pitches])
    pad.send(reverb, 0.5, 4.0, seed="arena").duck(0.6).to("melody", -23)
    piano = song.bus()
    piano.notes(PIANO, arpeggio(song, range(48, 72), "0 . 2 . 4 . 3 . 5 . 3 . 4 . 2 .", 61, 0.7), humanize=0.004)
    piano.send(reverb, 0.45, 3.0, seed="hall").to("melody", -22)
    acid = song.bus()
    acid.notes(
        ARP.but(voices=1, resonance=4.0, cutoff=600),
        song.line("0 12 0 7 0 12 3 0 12 0 7 0 15 0 12 7", song.where("intro b", "verse", "outro"), lowest=54),
    )
    acid.through(moving_filter, song.sweep([(16, 600), (32, 3500), (40, 1500), (48, 6000), (128, 3000), (144, 500)]))
    acid.send(delayed, 0.4, 0.75 * 60 / 138).send(reverb, 0.2, 2.0, seed="arena").duck(0.4).to("melody", -22)
    fx = song.bus()
    for bar, length in ((32, 4), (80, 8), (112, 2)):
        lead_in(fx, bar, length, 0.5, seed=bar, tone=92.5 if length == 8 else 0)
        landing(fx, bar, 0.6, bar)
    fx.to("melody", -24)
    voice = song.bus()
    for bar in (48, 64):
        song.sing(voice, bar, "ow:c#5:7 -:1 ow:e5:3 ah:c#5:4 -:1 ow:c#5:3 ah:b4:4 -:1 ah:a4:4 ah:g#4:3 -:1", SOPRANO)
    voice.tone().send(delayed, 0.3, 1.5 * 60 / 138, 0.5, 4).send(reverb, 0.7, 4.0, seed="plate").to("vocals", -19)
    return song.finish("drop", -8.0)
