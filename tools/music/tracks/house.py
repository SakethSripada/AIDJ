"""House: piano and organ with a singer, and a jacking one without."""

from drums import Kit, clap, cymbal, hat, kick, rim, shaker, skin, tambourine
from effects import delayed, driven, moving_filter, reverb, widened
from grid import Grid
from song import Section, Song
from synth import PIANO, Patch
from transitions import landing, lead_in, reversed_cymbal, roll
from voice import TALKER, TENOR

ORGAN_BASS = Patch(
    "organ",
    cutoff=520,
    sweep=2.2,
    sweep_time=0.05,
    tracking=0.3,
    decay=0.16,
    sustain=0.55,
    release=0.05,
    sub=0.5,
    drive=0.6,
)
STRINGS = Patch(
    "saw", voices=6, detune=11, width=0.9, cutoff=1900, tracking=0.5, attack=0.35, decay=1.5, sustain=0.85, release=0.7
)
ORGAN = Patch("organ", voices=2, detune=3, width=0.5, cutoff=2600, attack=0.002, decay=0.12, sustain=0.35, release=0.06)


def house_kit(name, tune=49.0):
    return Kit(
        name,
        kick=(kick, dict(tune=tune, length=0.27, punch=240, click=0.3)),
        clap=(clap, dict(tone=1200, length=0.14)),
        hat=(hat, dict(length=0.03)),
        open=(hat, dict(length=0.13, bright=0.94)),
        ride=(cymbal, dict(length=0.45, low=4500, ping=0.35)),
        crash=(cymbal, dict(length=1.5)),
        shaker=(shaker, {}),
        rim=(rim, {}),
        tamb=(tambourine, {}),
        conga=(skin, dict(tune=205, pan=-0.35)),
        low=(skin, dict(tune=152, length=0.2, pan=-0.2)),
    )


def paper_lantern():
    song = Song(
        "house_am_124",
        "Paper Lantern",
        "Odd Harbor",
        "House",
        "Am",
        Grid.steady(124, 0.18),
        [
            Section("intro", 16, 4),
            Section("verse", 16, 6),
            Section("breakdown", 8, 3, "talk"),
            Section("build", 8, 5),
            Section("drop", 32, 8),
            Section("breakdown", 16, 3),
            Section("build", 8, 6, "rise"),
            Section("drop", 32, 9, "last"),
            Section("outro", 16, 4),
        ],
        remark="16th swing 54 %. Mixes well with house_em_126.",
    )
    song.harmony("Am9 | Fmaj7 | Dm9 | Em7 | Am9 | Fmaj7 | Dm9 | E7b9")
    song.harmony("Fmaj9 | G6 | Am9 | Em7", "breakdown", "rise")
    swing = 0.545
    kit = house_kit(song.name)
    full, all_ends = song.where("drop"), song.ends("intro", "verse", "drop", "outro")
    beat_bars = song.where("intro", "verse", "drop", "outro")

    drums = song.bus()
    song.beat(drums, kit, beat_bars, all_ends)
    song.drums(drums, kit, {"clap -7": "....9.......9..."}, beat_bars[8:-8])
    song.drums(drums, kit, {"clap -12": ".............5.6"}, all_ends[1:], swing=swing)
    song.drums(drums, kit, {"open -14": "..8...8...8...8."}, song.where("verse", "drop") + song.where("outro")[:8])
    song.drums(drums, kit, {"hat -18": "6373637363736374"}, beat_bars, swing=swing)
    song.drums(drums, kit, {"shaker -21": "5276527652765276"}, song.where("verse", "drop", "build"), swing=swing)
    song.drums(
        drums,
        kit,
        {"conga -17": "..6..7....6..5.7|..6..7..5.6..776", "low -16": "7......6.7......|7......6.7......"},
        full + song.where("verse")[8:],
        swing=swing,
    )
    song.drums(drums, kit, {"ride -20": "7.4.8.4.7.4.8.4."}, song.where("last"), swing=swing)
    song.drums(drums, kit, {"tamb -19": "....8.......8..."}, full)
    for bar in song.starts("verse", "drop", "breakdown", "outro", "last"):
        drums.put(bar * 4, kit.next("crash"), 0.2)
        drums.put(bar * 4 - 2, reversed_cymbal(kit.next("crash"), 60 / 124 * 2), 0.12)
    for name in ("build", "rise"):
        s = song.section(name)
        roll(song, drums, kit, "clap", s.bar + 4, 4, 0.4, 16)
        song.drums(drums, kit, {"kick": "9...9...9...9..."}, range(s.bar, s.bar + s.bars - 1))
    drums.send(reverb, 0.09, 0.7, seed="drums").through(driven, 1.5).to("drums", -13)

    bass = song.bus()
    line = "0! . . 0 . . 12 . . 0 . 12 . . 10 . | 0! . . 0 . . 7 . . 12 . 0 . 7 10 12"
    bass.notes(
        ORGAN_BASS,
        song.line(
            line,
            song.where("intro")[8:] + song.where("verse", "drop") + song.where("outro")[:8],
            lowest=33,
            swing=swing,
        ),
    )
    bass.notes(ORGAN_BASS, song.line("0 - - - - - - . . . . . 0 - . .", song.where("breakdown")[8:], velocity=0.5))
    bass.duck(0.55, 0.45).to("bass", -17)

    piano = song.bus()
    stab = "8..7..8...7..6..|..8..7..8..7..5."
    piano.notes(PIANO, song.stabs(stab, song.where("verse")[8:] + full, 65, 4, 0.85, swing, 0.3), humanize=0.003)
    piano.notes(PIANO, song.stabs("6-------........", song.where("breakdown", "build"), 63, 4, 0.7), humanize=0.004)
    piano.send(reverb, 0.22, 1.6, seed="hall").duck(0.3, 0.4).to("melody", -19)

    organ = song.bus()
    organ.notes(ORGAN, song.stabs("..7...7...7..7..", song.where("verse", "last"), 60, 3, 0.8, swing, 0.16))
    organ.send(delayed, 0.35, 0.75 * 60 / 124).to("melody", -25)

    strings = song.bus()
    for beat, beats, pitches in song.voicings(song.where("breakdown", "build", "drop"), 69, 4):
        strings.notes(STRINGS, [(beat, p, beats * 0.98, 0.7) for p in pitches])
    strings.through(
        moving_filter, song.sweep([(24, 500), (40, 5000), (48, 1800), (72, 1500), (80, 700), (104, 6000), (120, 3000)])
    )
    strings.send(reverb, 0.35, 2.6, seed="wide").duck(0.5).to("melody", -24)

    fx = song.bus()
    for bar in (40, 104):
        lead_in(fx, bar, 4, 0.5, seed=bar)
        landing(fx, bar, 0.5, bar)
    fx.to("melody", -24)

    voice, behind = song.bus(), song.bus()
    first = (
        "l-ay-t:e4:1 ah:e4:.5 p-ey:a4:1 p-er:g4:.5 l-ae-n:e4:1 t-er-n:d4:1.5 -:2.5 "
        "h-ow-l-d:e4:1 ih-t:e4:.5 t-uw:g4:.5 dh-ah:a4:.5 w-ih-n-d:b4:2.5 -:3"
    )
    second = (
        "w-ey-t:c5:1 f-ao-r:c5:.5 dh-ah:b4:.5 m-ao-r:a4:.75 n-ih-ng:g4:1.25 -:1 t-uw:e4:.5 b-iy:g4:.5 "
        "g-ih-n:a4:3 -:7"
    )
    hook = (
        "ae-n-d:c5:.5 ay:b4:.5 w-ih-l:a4:.5 k-ah-m:c5:1 b-ae-k:b4:1.5 -:.5 t-uw:g4:.5 y-uw:a4:3 -:.5 "
        "b-ae-k:e5:1 t-uw:d5:.5 y-uw:c5:1.5 -:.5 b-ae-k:d5:.5 t-uw:b4:.5 y-uw:a4:2.5"
    )
    for bar in song.starts("talk") + song.starts("breakdown")[1:]:
        song.sing(voice, bar, first)
        song.sing(voice, bar + 4, second)
    song.sing(voice, song.starts("breakdown")[1] + 8, first)
    song.sing(voice, song.starts("breakdown")[1] + 12, second)
    for s in ("drop", "last"):
        start = song.section(s).bar
        for bar in range(start, start + 32, 8):
            song.sing(voice, bar, hook)
            song.sing(voice, bar + 4, hook, level=0.9, seed=1)
            if bar - start >= 8:
                for pan, seed, shift in ((-0.7, 3, -3), (0.7, 4, -5)):
                    song.sing(behind, bar + 4, hook, TENOR, 0.5, pan, shift if shift == -5 else -12, seed, truth=False)
    voice.tone().send(delayed, 0.16, 0.75 * 60 / 124).send(reverb, 0.2, 1.8, seed="plate").to("vocals", -16)
    behind.tone(0).through(widened).send(reverb, 0.35, 1.8, seed="plate").to("vocals", -25)
    return song.finish("last", -8.8)


ROLLING = Patch(
    "square",
    cutoff=330,
    sweep=2.4,
    sweep_time=0.06,
    resonance=1.6,
    tracking=0.35,
    decay=0.1,
    sustain=0.35,
    release=0.03,
    sub=0.7,
    drive=1.2,
)
MINIMAL = Patch(
    "reed",
    voices=3,
    detune=9,
    width=0.6,
    cutoff=1200,
    sweep=1.5,
    sweep_time=0.05,
    resonance=1.4,
    decay=0.09,
    sustain=0.1,
    release=0.08,
)


def static_cling():
    song = Song(
        "techhouse_bbm_126",
        "Static Cling",
        "Dry Goods",
        "Tech House",
        "Bbm",
        Grid.steady(126, 0.09),
        [
            Section("intro", 16, 5),
            Section("verse", 16, 6),
            Section("breakdown", 8, 4, "short"),
            Section("drop", 32, 8),
            Section("breakdown", 16, 3),
            Section("build", 8, 6),
            Section("drop", 32, 9, "last"),
            Section("outro", 16, 5),
        ],
        remark="16th swing 57 %. A semitone from house_am_124: a pair that clashes.",
    )
    song.harmony("Bbm7 | Bbm7 | Bbm7 | Ab7")
    swing = 0.57
    kit = house_kit(song.name, 51.0)
    beats, ends = song.where("intro", "verse", "drop", "outro"), song.ends("verse", "drop")
    drums = song.bus()
    song.beat(drums, kit, beats, ends, fills=("9...9...9.......", "9...9....9..9..."))
    song.drums(drums, kit, {"clap -8": "....9.......9...", "hat -17": "..8..68...8..6.5"}, beats[8:], swing=swing)
    song.drums(drums, kit, {"open -15": "..8...8...8...8."}, song.where("drop"))
    song.drums(drums, kit, {"shaker -20": "6485648564856485"}, song.where("verse", "drop", "outro"), swing=swing)
    song.drums(
        drums,
        kit,
        {"low -14": "...7..8....7....|...7..8...7..8.6", "conga -15": "7....6..7.5..6..|7....6....58..75"},
        beats[:-8],
        swing=swing,
    )
    song.drums(
        drums, kit, {"rim -17": "..7..7....7..7..|..7..7..7...7.7."}, song.where("last", "verse", "outro"), swing=swing
    )
    song.drums(drums, kit, {"ride -21": "..8...8...8...8."}, song.where("last")[16:])
    build = song.section("build").bar
    roll(song, drums, kit, "low", build, 8, 0.3, 16)
    song.drums(drums, kit, {"kick": "9...9...9...9..."}, range(build, build + 7))
    song.crashes(drums, kit, "verse", "drop", "breakdown", "outro")
    drums.send(reverb, 0.07, 0.5, seed="booth").through(driven, 1.8).to("drums", -12.5)

    bass = song.bus()
    line = ". . 0! . . 0 . 0 . 0! . 3 . 0 . 10 | . . 0! . . 0 . 0 . 0! . 0 12 . 10 7"
    bass.notes(
        ROLLING,
        song.line(
            line,
            song.where("intro")[8:] + song.where("verse", "drop") + song.where("outro")[:8],
            lowest=34,
            swing=swing,
        ),
    )
    bass.duck(0.5, 0.4).to("bass", -16)

    stab = song.bus()
    stab.notes(
        MINIMAL, song.stabs("......8.........|......8..7......", song.where("verse", "drop"), 63, 3, 0.8, swing, 0.12)
    )
    stab.notes(MINIMAL, song.stabs("8..8..8..8..8.8.", song.where("breakdown", "build"), 63, 3, 0.7, swing, 0.12))
    stab.through(moving_filter, song.sweep([(0, 1500), (72, 900), (96, 7000), (98, 2500), (144, 1500)]))
    stab.send(delayed, 0.5, 0.75 * 60 / 126, 0.55).send(reverb, 0.3, 1.8, seed="hall").duck(0.35).to("melody", -22)
    pad = song.bus()
    for beat, length, pitches in song.voicings(song.where("breakdown", "build"), 60, 3):
        pad.notes(STRINGS.but(cutoff=800), [(beat, p, length, 0.6) for p in pitches])
    pad.send(reverb, 0.6, 3.0, seed="wide").to("melody", -25)
    fx = song.bus()
    for bar in (40, 96):
        lead_in(fx, bar, 4, 0.5, seed=bar, tone=233.0)
        landing(fx, bar, 0.5, bar)
    fx.to("melody", -25)

    voice = song.bus()
    question = "w-ah-t:bb3:.5 k-ay-n-d:bb3:.5 ah-v:ab3:.25 n-oy-z:bb3:.75 -:.5 ih-z:ab3:.25 dh-ae-t:bb3:1 -:4.25"
    answer = "s-t-ae-t:bb3:.25 ih-k:ab3:.5 -:1.25 s-t-ae-t:bb3:.25 ih-k:ab3:.5 -:1.25 k-l-ih-ng:f3:1 -:3"
    for bar in song.starts("short", "breakdown")[:2]:
        song.sing(voice, bar, question, TALKER)
        song.sing(voice, bar + 4, answer)
    for s in ("drop", "last"):
        for bar in range(song.section(s).bar + 6, song.section(s).bar + 32, 8):
            song.sing(voice, bar, answer, level=0.8)
    for bar in range(build, build + 8, 2):
        song.sing(voice, bar, "s-t-ae-t:bb3:.25 ih-k:ab3:.5 -:1.25 s-t-ae-t:bb3:.25 ih-k:ab3:.5 -:5.25", seed=2)
    voice.tone().send(delayed, 0.3, 0.75 * 60 / 126, 0.5).send(reverb, 0.12, 0.9, seed="plate").to("vocals", -17)
    return song.finish("last", -8.2)
