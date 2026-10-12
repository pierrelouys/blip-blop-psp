#!/usr/bin/env python3
"""Prepare audio for the PSP's 22,050 Hz mixer without modifying source files.

Converted/copied game assets are written only to the project's data/ output
folder (or --output). The source folder is read-only from this tool's point of
view. FFmpeg is required for standalone compressed audio and embedded WAV
samples inside .sfx banks.
"""
from __future__ import annotations

import argparse
from pathlib import Path
from typing import Optional
import shutil
import struct
import subprocess
import sys
import tempfile
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

PROJECT_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = PROJECT_ROOT / "data"
I32 = struct.Struct("<i")
SFX_ENTRY = struct.Struct("<ii")


def run_ffmpeg(ffmpeg: str, source: Path, destination: Path, *, codec_args: list[str]) -> None:
    cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", str(source),
           "-vn", *codec_args, str(destination)]
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or f"ffmpeg failed for {source.name}")


def audio_signature(path: Path) -> str:
    with path.open("rb") as f:
        head = f.read(32)
    if head.startswith(b"OggS"):
        return "ogg"
    if head.startswith(b"RIFF") and head[8:12] == b"WAVE":
        return "wav"
    if head.startswith(b"ID3") or (len(head) >= 2 and head[0] == 0xFF and head[1] & 0xE0 == 0xE0):
        return "mp3"
    if head.startswith((b"MThd", b"Extended Module: ", b"IMPM", b"M.K.", b"M!K!", b"SCRM")):
        return "module"
    return "unknown"


def _mp3_frame_length(data: bytes, offset: int) -> int:
    if offset < 0 or offset + 4 > len(data):
        return 0
    h = int.from_bytes(data[offset:offset + 4], "big")
    if (h & 0xFFE00000) != 0xFFE00000:
        return 0
    version = (h >> 19) & 0x3
    layer = (h >> 17) & 0x3
    bitrate_index = (h >> 12) & 0xF
    sample_index = (h >> 10) & 0x3
    padding = (h >> 9) & 1
    if version == 1 or layer != 1 or bitrate_index in (0, 15) or sample_index == 3:
        return 0
    mpeg1_l3 = (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0)
    mpeg2_l3 = (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 0, 0)
    rates = (44100, 48000, 32000)
    rate = rates[sample_index]
    if version == 2:
        rate //= 2
    elif version == 0:
        rate //= 4
    bitrate = (mpeg1_l3 if version == 3 else mpeg2_l3)[bitrate_index] * 1000
    length = (144 if version == 3 else 72) * bitrate // rate + padding
    return length if length >= 4 else 0


def find_mp3_frame_offset(path: Path) -> Optional[int]:
    # Some shipped .zik files are MP3 with a zero-padded prefix. Require a
    # second valid frame before accepting a sync candidate to avoid false hits.
    data = path.read_bytes()[:8192]
    for offset in range(max(0, len(data) - 4)):
        frame_length = _mp3_frame_length(data, offset)
        if frame_length and offset + frame_length + 4 <= len(data):
            if _mp3_frame_length(data, offset + frame_length):
                return offset
    return None


def _encoded_format(path: Path) -> str:
    sig = audio_signature(path)
    if sig == "module":
        return "module"
    if path.suffix.lower() == ".mp3" or sig == "mp3":
        return "mp3"
    if sig == "ogg":
        return "ogg"
    if sig == "wav":
        return "wav"
    if path.suffix.lower() == ".zik" and find_mp3_frame_offset(path) is not None:
        return "mp3"
    return "unknown"


def convert_standalone(source: Path, destination: Path, ffmpeg: str) -> str:
    fmt = _encoded_format(source)
    if fmt == "module":
        shutil.copy2(source, destination)
        return "copied unchanged (tracker module; mixer resamples playback)"
    if fmt == "unknown":
        # Preserve unfamiliar .zik variants rather than corrupting them. A
        # user can still see from the log that the format was not converted.
        shutil.copy2(source, destination)
        return "copied unchanged (unrecognized signature; source preserved)"

    codec_args = ["-ar", "22050"]
    if fmt == "mp3":
        codec_args += ["-codec:a", "libmp3lame", "-b:a", "64k", "-f", "mp3"]
    elif fmt == "ogg":
        codec_args += ["-codec:a", "libvorbis", "-q:a", "3", "-f", "ogg"]
    elif fmt == "wav":
        codec_args += ["-codec:a", "pcm_s16le", "-f", "wav"]

    with tempfile.TemporaryDirectory(prefix="bb_audio_") as td:
        temp_dir = Path(td)
        temp = temp_dir / ("converted." + fmt)
        ffmpeg_source = source
        original_sig = audio_signature(source)
        if fmt == "mp3" and original_sig != "mp3":
            offset = find_mp3_frame_offset(source)
            if offset is not None and offset > 0:
                ffmpeg_source = temp_dir / "source.mp3"
                with source.open("rb") as input_file:
                    input_file.seek(offset)
                    ffmpeg_source.write_bytes(input_file.read())
        run_ffmpeg(ffmpeg, ffmpeg_source, temp, codec_args=codec_args)
        if audio_signature(temp) != fmt:
            raise RuntimeError(f"converted output signature validation failed: {source.name}")
        shutil.copy2(temp, destination)
    return f"converted to 22050 Hz {fmt}; wrote {destination}"


def convert_sfx(source: Path, destination: Path, ffmpeg: str) -> str:
    raw = source.read_bytes()
    if len(raw) < 4:
        raise RuntimeError("truncated SFX bank")
    count = I32.unpack_from(raw, 0)[0]
    if not 1 <= count <= 4096:
        raise RuntimeError(f"invalid SFX sample count {count}")

    pos = 4
    output = bytearray(I32.pack(count))
    changed = 0
    with tempfile.TemporaryDirectory(prefix="bb_sfx_") as td:
        temp_dir = Path(td)
        for index in range(count):
            if pos + SFX_ENTRY.size > len(raw):
                raise RuntimeError(f"sample {index}: truncated header")
            n_buff, size = SFX_ENTRY.unpack_from(raw, pos)
            pos += SFX_ENTRY.size
            if size < 0 or pos + size > len(raw):
                raise RuntimeError(f"sample {index}: invalid payload size {size}")
            blob = raw[pos:pos + size]
            pos += size

            src_wav = temp_dir / f"sample_{index:04d}.wav"
            dst_wav = temp_dir / f"converted_{index:04d}.wav"
            src_wav.write_bytes(blob)
            if audio_signature(src_wav) == "wav":
                run_ffmpeg(ffmpeg, src_wav, dst_wav,
                           codec_args=["-ar", "22050", "-acodec", "pcm_s16le", "-f", "wav"])
                if audio_signature(dst_wav) != "wav":
                    raise RuntimeError(f"sample {index}: converted payload is not WAV")
                blob = dst_wav.read_bytes()
                changed += 1
            output.extend(SFX_ENTRY.pack(n_buff, len(blob)))
            output.extend(blob)

        if pos != len(raw):
            raise RuntimeError(f"unexpected {len(raw) - pos} trailing bytes in SFX bank")
        if changed == 0:
            shutil.copy2(source, destination)
            return "copied unchanged (no embedded WAV samples found)"
        destination.write_bytes(output)
    return f"converted {changed}/{count} embedded WAV samples to 22050 Hz; wrote {destination}"


def convert_folder(source_dir: Path, output_dir: Path, ffmpeg: str, log=print) -> tuple[int, int]:
    source_dir = source_dir.resolve()
    output_dir = output_dir.resolve()
    if not source_dir.is_dir():
        raise ValueError(f"Source is not a folder: {source_dir}")
    if source_dir == output_dir:
        raise ValueError(
            "Source and output are the same folder. The tool never edits originals. "
            f"Choose a separate source folder; output is configured as {output_dir}."
        )
    output_dir.mkdir(parents=True, exist_ok=True)
    converted = skipped = errors = 0
    for source in sorted(source_dir.iterdir()):
        if not source.is_file() or source.suffix.lower() not in (".mp3", ".zik", ".sfx"):
            continue
        destination = output_dir / source.name
        try:
            if source.suffix.lower() == ".sfx":
                result = convert_sfx(source, destination, ffmpeg)
            else:
                result = convert_standalone(source, destination, ffmpeg)
            log(f"{source.name}: {result}")
            if result.startswith("converted"):
                converted += 1
            else:
                skipped += 1
        except Exception as exc:
            errors += 1
            log(f"ERROR {source.name}: {exc}")
    log(f"Finished. Converted: {converted}; copied unchanged: {skipped}; errors: {errors}.")
    log(f"Output folder: {output_dir}")
    return converted, skipped


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", nargs="?", help="source/original audio folder (never modified)")
    parser.add_argument("--output", default=str(DEFAULT_OUTPUT),
                        help=f"destination folder (default: {DEFAULT_OUTPUT})")
    parser.add_argument("--ffmpeg", default="ffmpeg", help="ffmpeg executable (default: ffmpeg on PATH)")
    args = parser.parse_args()
    if shutil.which(args.ffmpeg) is None and not Path(args.ffmpeg).is_file():
        message = "ffmpeg was not found. Install ffmpeg and add it to PATH, or pass --ffmpeg."
        if args.source:
            print(message, file=sys.stderr)
        else:
            root = tk.Tk(); root.withdraw(); messagebox.showerror("Audio conversion", message); root.destroy()
        return 2

    if args.source:
        try:
            convert_folder(Path(args.source), Path(args.output), args.ffmpeg)
            return 0
        except Exception as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 1

    root = tk.Tk()
    root.title("PSP audio converter — 22050 Hz")
    root.geometry("820x480")
    output = tk.Text(root, wrap="word", height=22, state="disabled")
    output.pack(fill="both", expand=True, padx=8, pady=8)

    def log(message: str) -> None:
        output.configure(state="normal")
        output.insert("end", message + "\n")
        output.see("end")
        output.configure(state="disabled")
        root.update_idletasks()

    def choose_and_convert() -> None:
        selected = filedialog.askdirectory(parent=root, title="Select the ORIGINAL/source audio folder")
        if not selected:
            return
        run_button.configure(state="disabled")
        log(f"Source (read-only): {Path(selected).resolve()}")
        log(f"Output: {Path(args.output).resolve()}")
        try:
            converted, skipped = convert_folder(Path(selected), Path(args.output), args.ffmpeg, log=log)
            messagebox.showinfo("Audio conversion",
                                f"Finished.\nConverted: {converted}\nCopied unchanged: {skipped}\n\n"
                                f"Original files were not modified.\nOutput: {Path(args.output).resolve()}",
                                parent=root)
        except Exception as exc:
            log(f"ERROR: {exc}")
            messagebox.showerror("Audio conversion", str(exc), parent=root)
        finally:
            run_button.configure(state="normal")

    run_button = ttk.Button(root, text="Choose source folder and convert into data/", command=choose_and_convert)
    run_button.pack(padx=8, pady=(0, 8))
    root.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
