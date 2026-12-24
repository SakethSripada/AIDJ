#!/usr/bin/env python3
"""Makes the files in data/, which other programs encode so that decoders are tested against them and not against
ourselves. The sound is that of sweep() in Sounds.h. Needs ffmpeg with LAME, and mutagen."""

import math
import struct
import subprocess
from pathlib import Path

from mutagen.id3 import APIC, COMM, ID3, TBPM, TCON, TDRC, TIT2, TKEY, TPE1, TPUB
from mutagen.mp4 import MP4, MP4FreeForm

FRAMES, RATE = 30000, 44100
DATA = Path(__file__).parent / "data"


def sweep(t, channel):
    start, speed = (200.0, 6000.0) if channel == 0 else (5000.0, -4000.0)
    return 0.4 * math.sin(2 * math.pi * (start + speed * t) * t)


def encode(name, arguments, channels=2):
    order = [0, 1] if channels == 2 else [0, 1, 0, 1, 0, 1][:channels]
    frames = b"".join(struct.pack("<h", round(32767 * sweep(i / RATE, c))) for i in range(FRAMES) for c in order)
    command = ["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", str(channels), "-i", "-"]
    subprocess.run([*command, *arguments.split(), "-fflags", "+bitexact", str(DATA / name)], input=frames, check=True)


def tag(name):
    tags = ID3()
    texts = ((TIT2, "Schön"), (TPE1, "Someone"), (TCON, "House"), (TBPM, "124"), (TKEY, "8A"), (TPUB, "A Label"), (TDRC, "1999-12-31"))
    for frame, text in texts:
        tags.add(frame(encoding=3, text=text))
    tags.add(COMM(encoding=3, lang="eng", desc="", text="first drop"))
    tags.add(APIC(encoding=3, mime="image/png", type=4, desc="back", data=b"\x89PNG back"))
    tags.add(APIC(encoding=3, mime="image/png", type=3, desc="front", data=b"\x89PNG front"))
    tags.save(DATA / name)


def say_delay_as_itunes(name):
    """iTunes and its successors don't use an edit list, but this comment, for where the sound starts and ends."""
    delay, padding = 1024, -(FRAMES + 1024) % 1024
    text = f" 00000000 {delay:08X} {padding:08X} {FRAMES:016X}" + " 00000000" * 8
    file = MP4(DATA / name)
    file["----:com.apple.iTunes:iTunSMPB"] = [MP4FreeForm(text.encode())]
    file.save()


DATA.mkdir(exist_ok=True)
encode("lame_cbr.mp3", "-c:a libmp3lame -b:a 160k")
encode("lame_vbr.mp3", "-c:a libmp3lame -q:a 2")
encode("no_header.mp3", "-c:a libmp3lame -b:a 160k -write_xing 0 -id3v2_version 0")
encode("mono_22k.mp3", "-c:a libmp3lame -b:a 64k -ac 1 -ar 22050")
encode("vorbis.ogg", "-c:a libvorbis -q:a 6 -page_duration 100000")
encode("six_channels.ogg", "-c:a libvorbis -q:a 5", 6)
encode("opus.opus", "-c:a libopus -b:a 160k -page_duration 100000")
encode("sixteen.flac", "-c:a flac")
encode("edit_list.m4a", "-c:a aac -b:a 192k")
encode("itunes.m4a", "-c:a aac -b:a 192k -use_editlist 0")
encode("lossless.m4a", "-c:a alac")
encode("plain.aac", "-c:a aac -b:a 192k")
tag("lame_vbr.mp3")
say_delay_as_itunes("itunes.m4a")
