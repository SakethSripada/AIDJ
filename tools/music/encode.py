#!/usr/bin/env python3
"""Encodes generated tracks in the formats that a decoder must read. Usage: encode.py GENERATED_FOLDER OUT_FOLDER
Needs ffmpeg with LAME. index.json says for each file which track it is, where it starts and ends in it, and what a
decoder should find."""

import json
import subprocess
import sys
from pathlib import Path

LONG, SHORT = None, 60  # seconds from the start of the track
TAGS = ("title", "artist", "genre")

# file ending, track, seconds, arguments for ffmpeg, what it is
RECIPES = [
    ("cbr320.mp3", "house_am_124", LONG, "-c:a libmp3lame -b:a 320k -id3v2_version 3", "LAME, 320 kbit/s"),
    ("v0.mp3", "techno_fm_134", LONG, "-c:a libmp3lame -q:a 0 -id3v2_version 4", "LAME, variable rate V0, ID3v2.4"),
    (
        "v2.mp3",
        "dnb_dm_174",
        LONG,
        "-c:a libmp3lame -q:a 2 -id3v2_version 3 -write_id3v1 1",
        "LAME, variable rate V2, also ID3v1",
    ),
    ("cbr128.mp3", "hiphop_csharpm_90", LONG, "-c:a libmp3lame -b:a 128k", "LAME, 128 kbit/s"),
    (
        "noheader.mp3",
        "house_am_124",
        SHORT,
        "-c:a libmp3lame -b:a 192k -write_xing 0 -id3v2_version 0 -map_metadata -1",
        "no LAME header and no tags, so the delay of the encoder (1105 samples and more) can't be read",
    ),
    ("mono22.mp3", "pop_c_104", SHORT, "-c:a libmp3lame -b:a 64k -ac 1 -ar 22050", "mono, MPEG-2 at 22.05 kHz"),
    ("48k.mp3", "disco_cm_118", LONG, "-c:a libmp3lame -b:a 256k -ar 48000", "LAME, 256 kbit/s, 48 kHz"),
    ("flac", "melodic_cm_122", LONG, "-c:a flac -sample_fmt s16", "16-bit"),
    ("24.flac", "house_am_124", SHORT, "-c:a flac -sample_fmt s32 -bits_per_raw_sample 24", "24-bit"),
    (
        "96k.flac",
        "trance_fsharpm_138",
        SHORT,
        "-c:a flac -sample_fmt s32 -bits_per_raw_sample 24 -ar 96000",
        "24-bit, 96 kHz",
    ),
    ("mono.flac", "techhouse_bbm_126", SHORT, "-c:a flac -sample_fmt s16 -ac 1", "16-bit, mono"),
    ("aac256.m4a", "house_em_126", LONG, "-c:a aac -b:a 256k", "AAC, 256 kbit/s"),
    ("aac128_48k.m4a", "dancepop_g_128", SHORT, "-c:a aac -b:a 128k -ar 48000", "AAC, 128 kbit/s, 48 kHz"),
    ("alac.m4a", "house_am_124", SHORT, "-c:a alac -sample_fmt s16p", "Apple Lossless, 16-bit"),
    ("16.aiff", "melodic_gm_123", LONG, "-c:a pcm_s16be -write_id3v2 1", "16-bit, tags in ID3"),
    ("24.aiff", "house_am_124", SHORT, "-c:a pcm_s24be", "24-bit"),
    ("16.wav", "house_am_124", SHORT, "-c:a pcm_s16le", "16-bit"),
    ("float.wav", "house_am_124", SHORT, "-c:a pcm_f32le", "32-bit float"),
    ("48k24.wav", "techno_fm_134", SHORT, "-c:a pcm_s24le -ar 48000", "24-bit, 48 kHz, WAVE_FORMAT_EXTENSIBLE"),
    ("mono.wav", "house_am_124", SHORT, "-c:a pcm_s16le -ac 1", "16-bit, mono"),
    ("q6.ogg", "futurebass_ab_150", LONG, "-c:a libvorbis -q:a 6", "Ogg Vorbis, quality 6"),
    ("opus", "house_am_124", SHORT, "-c:a libopus -b:a 160k", "Opus, always 48 kHz"),
]


def encode(source, out):
    index = []
    for ending, track, seconds, arguments, what in RECIPES:
        facts = json.loads((source / track / "truth.json").read_text())
        name = f"{track}.{ending}"
        command = ["ffmpeg", "-v", "error", "-y", "-i", str(source / track / "mix.wav")]
        for tag in TAGS:
            command += ["-metadata", f"{tag}={facts[tag]}"]
        command += ["-metadata", f"TBPM={facts['bpm']:.0f}", "-metadata", f"TKEY={facts['key']}"]
        if seconds:
            command += ["-t", str(seconds)]
        subprocess.run([*command, *arguments.split(), str(out / name)], check=True)
        probe = json.loads(
            subprocess.run(
                [
                    "ffprobe",
                    "-v",
                    "error",
                    "-show_entries",
                    "stream=codec_name,sample_rate,channels",
                    "-of",
                    "json",
                    str(out / name),
                ],
                check=True,
                capture_output=True,
                text=True,
            ).stdout
        )["streams"][0]
        index.append(
            {
                "file": name,
                "track": track,
                "what": what,
                "seconds": seconds or facts["seconds"],
                "codec": probe["codec_name"],
                "sampleRate": int(probe["sample_rate"]),
                "channels": probe["channels"],
                "lossless": probe["codec_name"].startswith(("pcm", "flac", "alac")),
            }
        )
        print(name, flush=True)
    (out / "index.json").write_text(json.dumps(index, indent=1) + "\n")


def damage(out):
    """Files that a decoder must refuse, or read as far as they go."""
    broken = out / "broken"
    broken.mkdir(exist_ok=True)
    wav = (out / "house_am_124.16.wav").read_bytes()
    mp3 = (out / "hiphop_csharpm_90.cbr128.mp3").read_bytes()
    flac = (out / "house_am_124.24.flac").read_bytes()
    files = {
        "empty.wav": b"",
        "text.mp3": b"This is not music.\n" * 200,
        "header_only.wav": wav[:44],
        "cut_off.wav": wav[:500_001],  # the header promises more, and the last frame isn't whole
        "cut_off.flac": flac[:400_000],
        "cut_off.mp3": mp3[:300_000],
        "junk_first.mp3": bytes(range(256)) * 20 + mp3[:600_000],
        "hole.mp3": mp3[:300_000] + bytes(8_000) + mp3[300_000:600_000],
        "wrong_name.wav": mp3[:600_000],
    }
    for name, content in files.items():
        (broken / name).write_bytes(content)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    Path(sys.argv[2]).mkdir(parents=True, exist_ok=True)
    encode(Path(sys.argv[1]), Path(sys.argv[2]))
    damage(Path(sys.argv[2]))
