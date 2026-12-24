"""Techno, from peak time to a slower and stranger one that changes its tempo."""

from basics import filtered, high_pass, low_pass, random_for
from drums import Kit, clap, cymbal, hat, kick, rim, skin
from effects import delayed, driven, moving_filter, opening, reverb, widened
from grid import Grid
from song import Section, Song
from synth import Patch
from tracks.house import phrase_ends
from transitions import landing, lead_in, roll

STAB = Patch("saw", voices=4, detune=16, width=0.7, cutoff=700, sweep=2.6, sweep_time=0.09, resonance=1.8,
             decay=0.12, sustain=0.15, release=0.1, drive=0.8)
ACID = Patch("saw", cutoff=420, sweep=3.2, sweep_time=0.11, resonance=5.5, tracking=0.25, decay=0.2, sustain=0.5,
             release=0.03, drive=2.2)
DRONE = Patch("square", voices=5, detune=22, width=0.9, cutoff=420, resonance=1.4, attack=1.5, decay=3, sustain=0.9,
              release=2.0)


def techno_kit(name, tune=46.0, drive=3.5):
    return Kit(name, kick=(kick, dict(tune=tune, length=0.25, punch=260, click=0.55, drive=drive, knock=0.15)),
               clap=(clap, dict(tone=1500, length=0.1, spread=0.8)), hat=(hat, dict(length=0.022, bright=1.05, air=0.35)),
               open=(hat, dict(length=0.09, bright=0.9, air=0.35)), ride=(cymbal, dict(length=0.35, low=4200, ping=0.5)),
               crash=(cymbal, dict(length=1.8)), rim=(rim, dict(tune=1450)), tom=(skin, dict(tune=98, length=0.22, slap=0.1)))


def rumble(song, level, bars=None):
    """The kick through a dark room, held away from the kick itself: most of the bass line of peak-time techno."""
    source = song.bus()
    thud = kick(random_for(song.name, "rumble"), tune=46.0, length=0.2, punch=180, click=0.0, drive=2)
    inside = set(bars)
    for bar in inside:
        for step, force in ((0, 1.0), (4, 1.0), (8, 1.0), (12, 1.0), (2, 0.5), (10, 0.5), (15, 0.4)):
            source.put(bar * 4 + step / 4, thud, force)
    room = reverb(source.sound, 1.1, 0.0, low_cut=30, seed="tunnel")
    source.sound = driven(filtered(room, lambda f: low_pass(f, 150, 3) * high_pass(f, 36, 2)) * 3, 2.5)
    middle = source.sound.mean(axis=0)
    source.sound[:] = middle                    # lows in mono
    source.duck(0.92, 0.75, 1.2).to("bass", level)


def concrete_weather():
    song = Song("techno_fm_134", "Concrete Weather", "Null Meridian", "Techno", "Fm", Grid.steady(134, 0.05), [
        Section("intro", 16, 5), Section("intro", 16, 6, "intro b"), Section("drop", 32, 8), Section("breakdown", 16, 3),
        Section("build", 8, 6), Section("drop", 32, 10, "peak"), Section("drop", 16, 9, "ride out"), Section("outro", 16, 5)],
        remark="No vocals. A semitone from trance_fsharpm_138: a pair that must not be blended for long.")
    song.harmony("Fm")
    song.harmony("Fm | Fm | Fm | Gb", "peak", "ride out")
    kit = techno_kit(song.name)
    beats = song.where("intro", "drop", "outro")
    ends = phrase_ends(song, "intro b", "drop")

    drums = song.bus()
    song.drums(drums, kit, {"kick": "9...9...9...9..."}, [b for b in beats if b not in ends])
    song.drums(drums, kit, {"kick": "9...9...9......."}, ends[::2])
    song.drums(drums, kit, {"kick": "9...9...9.9.9..9"}, ends[1::2])
    song.drums(drums, kit, {"open -15": "..8...8...8...8."}, beats[8:-8])
    song.drums(drums, kit, {"hat -19": "7575757575757576"}, song.where("intro b", "drop") + song.where("outro")[:8])
    song.drums(drums, kit, {"clap -11": "....8.......8..."}, song.where("drop"))
    song.drums(drums, kit, {"ride -19": "8.6.8.6.8.6.8.6."}, song.where("ride out") + song.where("peak")[16:])
    song.drums(drums, kit, {"rim -18": "...7..6....7.6..|...7..6..7....5."}, song.where("intro b", "drop"))
    song.drums(drums, kit, {"tom -13": "..........7..6.5|................"}, song.where("intro", "drop", "outro"))
    build = song.section("build")
    song.drums(drums, kit, {"kick": "9...9...9...9..."}, range(build.bar, build.bar + 6))
    roll(song, drums, kit, "clap", build.bar, 8, 0.45)
    for bar in song.starts("drop", "breakdown", "outro"):
        drums.put(bar * 4, kit.next("crash"), 0.25)
    drums.send(reverb, 0.13, 1.3, seed="hangar").through(driven, 2.0).to("drums", -12)
    rumble(song, -16.5, song.where("intro b", "drop") + song.where("outro")[:8])

    at = lambda bar: float(song.grid.seconds(bar * 4))
    stabs = song.bus()
    places = song.where("intro b", "drop", "breakdown", "build")
    stabs.notes(STAB, song.stabs("...8..7....8....|...8..7....8..6.", places, 58, 3, 0.8, length=0.12))
    stabs.through(moving_filter, opening([(0, 500), (at(16), 500), (at(32), 1400), (at(56), 2800), (at(64), 1200),
                                          (at(80), 900), (at(88), 6500), (at(120), 3500), (at(136), 1200)], resonance=1.5))
    stabs.send(delayed, 0.55, 0.75 * 60 / 134, 0.6, 8).send(reverb, 0.35, 2.8, seed="hangar").duck(0.6).to("melody", -21)

    acid = song.bus()
    acid.notes(ACID, song.line("0 0 12! 0 . 3 0 . 0 12 . 0! 10 . 0 1 | 0 . 12! 0 0 . 15 . 0 12 0 . 7! . 3 1",
                               song.where("peak", "ride out") + song.where("drop")[16:32], lowest=41))
    acid.through(moving_filter, opening([(at(48), 500), (at(64), 3500), (at(88), 1500), (at(112), 7000), (at(136), 1800)]))
    acid.send(delayed, 0.2, 0.5 * 60 / 134).duck(0.5).to("melody", -21)

    drone = song.bus()
    for bar in range(0, song.bars - 8, 4):
        drone.notes(DRONE, [(bar * 4, p, 15.5, 0.6) for p in (53, 60, 66 if bar % 16 == 12 else 65)])
    drone.through(moving_filter, opening([(0, 300), (at(32), 900), (at(64), 700), (at(88), 4000), (at(90), 700),
                                          (at(152), 300)])).through(widened)
    drone.send(reverb, 0.5, 4.0, seed="hangar").duck(0.7).to("melody", -27)

    fx = song.bus()
    for bar, length in ((32, 4), (88, 8), (120, 4)):
        lead_in(fx, bar, length, 0.5, seed=bar)
        landing(fx, bar, 0.6, bar)
    landing(fx, 64, 0.6, 3)
    fx.to("melody", -23)
    return song.finish("peak", -8.0)
