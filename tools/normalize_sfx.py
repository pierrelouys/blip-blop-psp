#!/usr/bin/env python3
"""Normalise the WAVs inside .sfx banks to the mixer's native format.

The runtime mixer is 22050 Hz / 16-bit / stereo. Samples that are already
16-bit PCM at 22050 Hz (mono or stereo) load with a straight copy (mono is
duplicated to stereo, exactly what SDL_mixer would do); anything else goes
through SDL's audio converter on the PSP, which is slow. This tool does that
conversion once, offline, with ffmpeg's resampler. Channel count is preserved,
samples that already match are copied byte-for-byte, and the input is never
modified.

Usage:
  python normalize_sfx.py --report  <in.sfx | folder>        # list formats only
  python normalize_sfx.py <in.sfx | folder> <out.sfx | folder>
Requires ffmpeg (only for samples that need converting).

Bank layout (see SoundBank::loadSFX): int32 count, then per sample
int32 n_buff, int32 size, <size bytes of a RIFF/WAVE file>.
"""
from __future__ import annotations
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

RATE = 22050
I32 = struct.Struct("<i")


def wav_info(blob: bytes):
    """Return (tag, channels, rate, bits) or None if not a plain RIFF/WAVE."""
    if len(blob) < 12 or blob[:4] != b"RIFF" or blob[8:12] != b"WAVE":
        return None
    pos = 12
    while pos + 8 <= len(blob):
        cid = blob[pos:pos + 4]
        size = struct.unpack_from("<I", blob, pos + 4)[0]
        if cid == b"fmt " and size >= 16 and pos + 8 + 16 <= len(blob):
            tag, ch, rate, _, _, bits = struct.unpack_from("<HHIIHH", blob, pos + 8)
            return tag, ch, rate, bits
        pos += 8 + size + (size & 1)
    return None


def is_native(info) -> bool:
    return bool(info) and info[0] == 1 and info[3] == 16 and info[1] in (1, 2) and info[2] == RATE


def convert_wav(blob: bytes, ffmpeg: str) -> bytes:
    with tempfile.TemporaryDirectory(prefix="bb_sfx_") as td:
        src, dst = Path(td) / "in.wav", Path(td) / "out.wav"
        src.write_bytes(blob)
        # No -ac: keep the channel count. pcm_s16le + -ar => native layout.
        cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", str(src),
               "-vn", "-map_metadata", "-1", "-c:a", "pcm_s16le", "-ar", str(RATE), str(dst)]
        r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        if r.returncode or not dst.is_file() or dst.stat().st_size < 45:
            raise RuntimeError(r.stderr.strip() or "ffmpeg failed")
        return dst.read_bytes()


def process_bank(src: Path, dst: Path | None, ffmpeg: str) -> None:
    raw = src.read_bytes()
    (count,) = I32.unpack_from(raw, 0)
    pos = 4
    out = bytearray(I32.pack(count))
    kept = converted = 0
    for i in range(count):
        n_buff, size = struct.unpack_from("<ii", raw, pos)
        pos += 8
        blob = raw[pos:pos + size]
        pos += size
        info = wav_info(blob)
        status = "native" if is_native(info) else "convert"
        desc = f"tag={info[0]} ch={info[1]} {info[2]} Hz {info[3]}-bit" if info else "unrecognised"
        print(f"  {src.name}#{i}: {desc} -> {status}")
        if dst is not None and status == "convert":
            if not info:
                raise ValueError(f"{src.name}#{i}: not a RIFF/WAVE sample; refusing to guess")
            blob = convert_wav(blob, ffmpeg)
            converted += 1
        else:
            kept += 1
        out += struct.pack("<ii", n_buff, len(blob)) + blob
    if pos != len(raw):
        out += raw[pos:]  # keep any trailing bytes untouched
    if dst is not None:
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(bytes(out))
        print(f"{src.name}: {converted} converted, {kept} kept ({len(raw):,} -> {len(out):,} bytes)")


def main(argv):
    report = "--report" in argv
    args = [a for a in argv if a != "--report"]
    if (report and len(args) != 1) or (not report and len(args) != 2):
        print(__doc__)
        return 2
    ffmpeg = "ffmpeg"
    if not report and shutil.which(ffmpeg) is None:
        print("ffmpeg not found on PATH (needed to convert non-native samples)")
        return 1
    src = Path(args[0])
    banks = sorted(src.rglob("*.sfx")) if src.is_dir() else [src]
    for bank in banks:
        if report:
            process_bank(bank, None, ffmpeg)
        else:
            out = Path(args[1])
            dst = out / bank.relative_to(src) if src.is_dir() else out
            process_bank(bank, dst, ffmpeg)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
