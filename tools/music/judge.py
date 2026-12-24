#!/usr/bin/env python3
"""Asks open models and other people's meters about finished tracks, and compares with truth.json.
Usage: judge.py MODELS_FOLDER TRACK_FOLDER ...
A track whose beat or key a good model can't find is written badly, or its truth is wrong.

MODELS_FOLDER holds Beat This! (beat_this_mel.onnx, beat_this_final0.onnx; CPJKU, ISMIR 2024) and a key classifier
(keynet.onnx) that takes a constant-Q spectrum. Needs onnxruntime, librosa, soxr and ffmpeg."""

import json
import re
import subprocess
import sys
from pathlib import Path

import librosa
import numpy as np
import onnxruntime
import soxr

from basics import RATE
from wav import read_wav

STEPS = 50  # answers of the beat model per second
CLOSE = 0.07  # seconds that a beat may be off, as is usual in the literature


class Judge:
    def __init__(self, models):
        options = onnxruntime.SessionOptions()
        options.intra_op_num_threads = 2
        load = lambda name: onnxruntime.InferenceSession(str(Path(models) / name), options)
        self.spectrum, self.beat, self.key = map(load, ("beat_this_mel.onnx", "beat_this_final0.onnx", "keynet.onnx"))

    def beats(self, mono, chunk=1500, border=6):
        """Times of beats and of downbeats. Works in chunks of 30 s, whose borders are thrown away."""
        low = soxr.resample(mono, RATE, 22050).astype(np.float32)
        bands = self.spectrum.run(None, {"audio": low[None]})[0][0]
        padded = np.pad(bands, ((border, chunk), (0, 0)))
        answers = np.full((2, len(bands)), -1000.0)
        for start in range(0, len(bands), chunk - 2 * border):
            count = min(chunk - 2 * border, len(bands) - start)
            made = self.beat.run(None, {"mel": padded[None, start : start + chunk]})
            for answer, one in zip(answers, made):
                answer[start : start + count] = one[0][border : border + count]
        return [peaks(answer) for answer in answers]

    def camelot(self, mono):
        """The key and how sure the model is."""
        bands = np.abs(librosa.cqt(mono, sr=RATE, hop_length=RATE // 5, n_bins=105, bins_per_octave=24, fmin=65))
        answer = self.key.run(None, {"cqt": np.log1p(bands)[None, None, :, :-2].astype(np.float32)})[0][0]
        share = np.exp(answer - answer.max())
        best = int(share.argmax())
        return f"{best % 12 + 1}{'A' if best < 12 else 'B'}", float(share[best] / share.sum())


def peaks(answer):
    around = np.lib.stride_tricks.sliding_window_view(np.pad(answer, 3, constant_values=-1000.0), 7).max(axis=1)
    return np.flatnonzero((answer == around) & (answer > 0)) / STEPS


def agreement(found, true):
    """The F-measure, and how early or late the matching beats are in the middle, in milliseconds."""
    if not len(found) or not len(true):
        return 0.0, 0.0
    nearest = np.abs(found[:, None] - true[None]).argmin(axis=1)
    off = found - true[nearest]
    hits = np.abs(off) <= CLOSE
    met = len(np.unique(nearest[hits]))  # two answers for one beat count once
    return 2 * met / (len(found) + len(true)), 1000 * float(np.median(off[hits])) if met else 0.0


def meter(path):
    """Integrated loudness and true peak by ffmpeg's meter of EBU R 128."""
    command = ["ffmpeg", "-nostats", "-i", str(path), "-af", "ebur128=peak=true", "-f", "null", "-"]
    text = subprocess.run(command, check=True, capture_output=True, text=True).stderr.split("Summary:")[1]
    return [float(re.search(rf"{label}:\s+(-?[\d.]+)", text)[1]) for label in ("I", "Peak")]


def related(a, b):
    """Whether two keys are the same, neighbors on the wheel (or relatives), or neither."""
    number = lambda key: int(key[:-1])
    steps = (number(a) - number(b)) % 12
    if a == b:
        return "same"
    return "close" if (steps == 0) or (steps in (1, 11) and a[-1] == b[-1]) else "WRONG"


def judge(judges, folder):
    facts = json.loads((folder / "truth.json").read_text())
    mono = read_wav(folder / "mix.wav").mean(axis=0)
    found, found_downbeats = judges.beats(mono)
    true = np.array(facts["beats"])
    downbeats = true[-facts["firstBeat"] % 4 :: 4]
    heard = lambda x: x[(x >= facts["audibleStart"] - CLOSE) & (x <= facts["audibleEnd"])]
    # Half and double time are answers that a person may give too, so they are named instead of failed.
    readings = {
        "": true,
        "half": true[-facts["firstBeat"] % 2 :: 2],
        "half, on the other beat": true[(1 - facts["firstBeat"]) % 2 :: 2],
        "double": np.sort(np.concatenate([true, (true[1:] + true[:-1]) / 2])),
    }
    scores = {name: agreement(found, heard(times)) for name, times in readings.items()}
    reading = max(scores, key=lambda name: scores[name][0])
    bars, _ = agreement(found_downbeats, heard(downbeats))
    key, sure = judges.camelot(mono)
    loudness, peak = meter(folder / "mix.wav")
    print(
        f"{facts['name']:20} beats {scores[reading][0]:.3f} ({scores[reading][1]:+.0f} ms{', ' * bool(reading)}{reading}), "
        f"downbeats {bars:.3f}, key {key} for {facts['camelot']}: {related(key, facts['camelot'])} ({sure:.2f}), "
        f"ffmpeg {loudness - facts['loudness']['integrated']:+.2f} LU and {peak - facts['loudness']['truePeak']:+.2f} dB",
        flush=True,
    )


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    judges = Judge(sys.argv[1])
    for name in sys.argv[2:]:
        judge(judges, Path(name))
