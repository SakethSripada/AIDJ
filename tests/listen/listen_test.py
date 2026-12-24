"""Puts known faults into sound and asks tools/listen to find them, and nothing else."""

import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from scipy.io import wavfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "listen"))

import faults
import measure
from sound import Bars, Sound, read

RATE = 44100


def music(seconds=12, rate=RATE, level=0.2):
    """A kick, a bass, a chord and a noisy hat at 120 BPM, in stereo."""
    random = np.random.default_rng(3)
    t = np.arange(int(seconds * rate)) / rate
    since = t % 0.5
    kick = (
        np.sin(2 * np.pi * (50 * since + 5 * (1 - np.exp(-since * 35))))
        * np.exp(-since * 9)
        * np.minimum(1, since / 0.001)
    )
    chord = sum(np.sin(2 * np.pi * f * t) for f in (220.0, 277.2, 329.6)) / 6
    late = (t + 0.25) % 0.5
    hats = random.standard_normal((2, t.size)) * np.exp(-late * 40) * np.minimum(1, late / 0.0005) * 0.2
    return Sound(((kick + chord + hats) * level).astype(np.float32), rate)


def kinds(sound):
    found = faults.find(sound, measure.loudness(sound), measure.lows(sound), measure.width(sound))
    return [(fault.kind, round(fault.seconds, 2)) for fault in found]


class Listening(unittest.TestCase):
    def test_a_sine_has_the_loudness_of_the_standard(self):
        # EBU Tech 3341: a stereo sine at 1 kHz and -23 dBFS is -23 LUFS.
        for rate in (44100, 48000, 96000):
            wave = np.sin(2 * np.pi * 1000 * np.arange(rate * 10) / rate) * 10 ** (-23 / 20)
            heard = measure.loudness(Sound(np.stack([wave, wave]).astype(np.float32), rate))
            self.assertAlmostEqual(heard.integrated, -23.0, delta=0.1)
            self.assertAlmostEqual(heard.range, 0.0, delta=0.1)
            self.assertAlmostEqual(heard.peak, -23.0, delta=0.1)

    def test_peaks_between_the_samples_count(self):
        wave = np.sin(np.pi / 2 * np.arange(RATE) + np.pi / 4) * 0.7
        peak = measure.true_peak(Sound(np.stack([wave, wave]).astype(np.float32), RATE))
        self.assertAlmostEqual(peak, 20 * np.log10(0.7), delta=0.2)

    def test_good_music_has_no_faults(self):
        for rate in (44100, 48000, 96000):
            self.assertEqual(kinds(music(rate=rate)), [])

    def test_a_step_in_level_is_found(self):
        sound = music()
        sound.samples *= np.interp(np.arange(12 * RATE), [6 * RATE, 6.01 * RATE], [1, 0.4])  # at once, it would click
        found = kinds(sound)
        self.assertEqual([kind for kind, _ in found], ["level jump"])
        self.assertAlmostEqual(found[0][1], 6.0, delta=0.25)

    def test_a_slow_fade_is_no_jump(self):
        sound = music(24)
        sound.samples *= np.geomspace(1, 0.2, sound.samples.shape[1])
        self.assertNotIn("level jump", [kind for kind, _ in kinds(sound)])

    def test_a_cut_in_a_sine_clicks(self):
        t = np.arange(4 * RATE) / RATE
        wave = 0.3 * np.sin(2 * np.pi * 110 * t)
        cut = int(2.0023 * RATE)
        wave[cut:] = 0.3 * np.sin(2 * np.pi * 110 * t[cut:] + 1.5)
        self.assertEqual(kinds(Sound(np.stack([wave, wave]).astype(np.float32), RATE)), [("click", 2.0)])

    def test_a_click_under_music_is_found(self):
        sound = music()
        sound.samples[0, int(3.1 * RATE)] += 0.1
        self.assertEqual(kinds(sound), [("click", 3.1)])

    def test_a_saw_wave_is_a_tone_and_not_clicks(self):
        wave = 0.3 * (2 * ((np.arange(4 * RATE) * 55 / RATE) % 1) - 1)
        self.assertNotIn("click", [kind for kind, _ in kinds(Sound(np.stack([wave, wave]).astype(np.float32), RATE))])

    def test_a_gap_of_a_few_milliseconds_is_found(self):
        sound = music()
        sound.samples[:, int(5.05 * RATE) : int(5.06 * RATE)] = 0
        self.assertIn(("silence", 5.05), kinds(sound))

    def test_silence_around_the_music_is_no_fault(self):
        sound = music()
        fade = np.linspace(1, 0, RATE // 10)
        sound.samples[:, -RATE // 10 :] *= fade
        padded = np.pad(sound.samples, ((0, 0), (RATE, 2 * RATE)))
        self.assertNotIn("silence", [kind for kind, _ in kinds(Sound(padded, RATE))])
        before, after = faults.edges(Sound(padded, RATE))
        self.assertAlmostEqual(before, 1.0, delta=0.01)
        self.assertAlmostEqual(after, 2.0, delta=0.05)

    def test_flat_tops_are_clipping(self):
        sound = music(level=1.6)
        sound.samples[:] = np.clip(sound.samples, -0.9, 0.9)
        self.assertIn("clipping", [kind for kind, _ in kinds(sound)])

    def test_opposite_lows_are_found(self):
        sound = music()
        t = np.arange(sound.samples.shape[1]) / RATE
        bass = 0.3 * np.sin(2 * np.pi * 60 * t).astype(np.float32)
        sound.samples[0] += bass
        sound.samples[1] -= bass
        self.assertIn("lows not in mono", [kind for kind, _ in kinds(sound)])

    def test_missing_bass_is_found(self):
        sound = music(24)
        t = np.arange(sound.samples.shape[1]) / RATE
        chord = 0.35 * np.sin(2 * np.pi * 440 * t).astype(np.float32)
        a, b = 10 * RATE, 16 * RATE
        sound.samples[:, a:b] = chord[a:b]
        self.assertIn("thin lows", [kind for kind, _ in kinds(sound)])

    def test_bars_are_told_from_one(self):
        bars = Bars.steady(120, 0.5, 20)
        self.assertEqual(bars.name(0.2), "before bar 1")
        self.assertEqual(bars.name(0.5), "bar 1.1")
        self.assertEqual(bars.name(2.5 + 1.0), "bar 2.3")

    def test_every_kind_of_wav_reads_the_same(self):
        folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        sound = music(1)
        wavfile.write(folder / "float.wav", RATE, sound.samples.T)
        wavfile.write(folder / "16.wav", RATE, np.round(sound.samples.T * 32767).astype(np.int16))
        a, b = read(folder / "float.wav"), read(folder / "16.wav")
        self.assertLess(np.abs(a.samples - b.samples).max(), 1e-4)


if __name__ == "__main__":
    unittest.main()
