"""Reading a mix, and where its bars are. Sound is float32, shaped (channels, frames)."""

import json
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from scipy.io import wavfile

SCALE = {"i2": 1 << 15, "i4": 1 << 31}  # scipy puts 24-bit samples in the upper bytes of 32


@dataclass
class Sound:
    samples: np.ndarray
    rate: int

    @property
    def seconds(self):
        return self.samples.shape[1] / self.rate

    def mono(self):
        return self.samples.mean(axis=0)

    def part(self, start, end):
        return Sound(self.samples[:, round(start * self.rate) : round(end * self.rate)], self.rate)


def read(path):
    """WAV with nothing but scipy, anything else through ffmpeg. One channel is read as two equal ones."""
    try:
        rate, data = wavfile.read(path)
    except ValueError:
        if not shutil.which("ffmpeg"):
            raise SystemExit(f"{path} isn't a WAV file that scipy can read, and ffmpeg isn't installed") from None
        data, rate = decode(path)
    data = data.reshape(len(data), -1).T
    kind = data.dtype.str[1:]
    samples = data.astype(np.float32) if kind.startswith("f") else (data / SCALE[kind]).astype(np.float32)
    if samples.shape[1] == 0:
        raise SystemExit(f"{path} is empty")
    return Sound(np.repeat(samples, 2, axis=0) if len(samples) == 1 else samples[:2], rate)


def decode(path):
    ask = ["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=sample_rate", "-of", "csv=p=0"]
    found = subprocess.run([*ask, str(path)], check=False, capture_output=True, text=True)
    if not found.stdout.strip():
        raise SystemExit(f"{path} can't be read: {found.stderr.strip() or 'no sound in it'}")
    rate = int(found.stdout.split()[0].strip(","))
    command = ["ffmpeg", "-v", "error", "-i", str(path), "-map", "a:0", "-ac", "2", "-f", "f32le", "-"]
    raw = subprocess.run(command, check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype="<f4").reshape(-1, 2), rate


class Bars:
    """The seconds at which bars begin. Bars are told to people from 1, as everywhere in Spritz DJ."""

    def __init__(self, starts):
        self.starts = np.asarray(starts, dtype=np.float64)

    @staticmethod
    def steady(bpm, first, seconds, beats=4):
        length = beats * 60 / bpm
        return Bars(np.arange(first, seconds + length, length))

    @staticmethod
    def from_file(path, seconds):
        """JSON with "beats", the seconds of every beat, and optionally "beatsPerBar" and "firstBeat", the number
        of the first of them if it isn't a downbeat. truth.json of the test music is such a file."""
        facts = json.loads(Path(path).read_text())
        beats = facts["beats"] if isinstance(facts, dict) else facts
        per_bar = facts.get("beatsPerBar", 4) if isinstance(facts, dict) else 4
        first = facts.get("firstBeat", 0) if isinstance(facts, dict) else 0
        starts = beats[-first % per_bar :: per_bar]
        return Bars([start for start in starts if start <= seconds])

    def name(self, seconds):
        """'bar 12.3', the third beat of the twelfth bar."""
        index = int(np.searchsorted(self.starts, seconds + 0.005, side="right")) - 1
        if index < 0:
            return "before bar 1"
        last = len(self.starts) - 1
        length = self.starts[min(index + 1, last)] - self.starts[max(min(index, last - 1), 0)]
        beat = int((seconds + 0.005 - self.starts[index]) / length * 4) if length > 0 else 0
        return f"bar {index + 1}.{min(beat, 3) + 1}"
