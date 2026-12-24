"""24-bit stereo WAV files."""

import struct

import numpy as np

from basics import RATE

FULL = 1 << 23


def write_wav(path, x):
    """Writes (2, frames) and returns what was written, after rounding."""
    whole = np.clip(np.round(x.astype(np.float64) * FULL), -FULL, FULL - 1).astype("<i4")
    data = whole.T.copy().view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    header = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, 2, RATE, RATE * 6, 6,
                         24, b"data", len(data))
    path.write_bytes(header + data)
    return (whole / FULL).astype(np.float32)
