#!/usr/bin/env python3
"""Convert audio for the PSP build and write results to a separate data/ folder.

Requires FFmpeg on PATH. Select the source asset folder (for example data_psp).
Converted .mp3, sampled-audio .zik, and embedded WAV samples in .sfx banks are
written into a sibling folder named data/. Source files are never modified.
Tracker-module .zik files are copied unchanged because resampling them as audio
would change their format/playback model. Zero-padded legacy MP3 .zik tracks are
recognized by scanning for valid MPEG frames before conversion.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

I32 = struct.Struct("<i")
SFX_ENTRY = struct.Struct("<ii")


def run_ffmpeg(ffmpeg: str, source: Path, destination: Path, *, codec_args: list[str]) -> None:
    cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", str(source),
           "-vn", *codec_args, str(destination)]
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or f"ffmpeg failed for {source.name}")


def audio_signature(path: Path) -> str:
    # Read enough to recognize the game's legacy .zik MP3 files, which may
    # contain 417 bytes of zero padding before their first MPEG audio frame.
    with path.open("rb") as f:
        head = f.read(4096)
    if head.startswith(b"OggS"):
        return "ogg"
    if head.startswith(b"RIFF") and head[8:12] == b"WAVE":
        return "wav"
    if head.startswith(b"ID3") or find_mp3_frame(head) >= 0:
        return "mp3"
    if (head.startswith((b"MThd", b"Extended Module: ", b"IMPM")) or
            (len(head) >= 48 and head[44:48] == b"SCRM") or
            (len(head) >= 1084 and head[1080:1084] in
             (b"M.K.", b"M!K!", b"4CHN", b"6CHN", b"8CHN", b"FLT4", b"FLT8"))):
        return "module"
    return "unknown"


def find_mp3_frame(data: bytes) -> int:
    """Find a plausible MPEG Layer III frame, tolerating legacy zero padding."""
    sample_rates = (44100, 48000, 32000)
    for offset in range(max(0, len(data) - 3)):
        header = int.from_bytes(data[offset:offset + 4], "big")
        if (header & 0xFFE00000) != 0xFFE00000:
            continue
        version = (header >> 19) & 3
        layer = (header >> 17) & 3
        bitrate_index = (header >> 12) & 15
        sample_index = (header >> 10) & 3
        padding = (header >> 9) & 1
        if version == 1 or layer != 1 or bitrate_index in (0, 15) or sample_index == 3:
            continue
        mpeg1_rates = (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0)
        mpeg2_rates = (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0)
        rate = sample_rates[sample_index]
        if version == 2:
            rate //= 2
        elif version == 0:
            rate //= 4
        kbps = (mpeg1_rates if version == 3 else mpeg2_rates)[bitrate_index]
        frame_length = ((144 if version == 3 else 72) * kbps * 1000 // rate) + padding
        next_frame = offset + frame_length
        if frame_length >= 4 and next_frame + 4 <= len(data):
            next_header = int.from_bytes(data[next_frame:next_frame + 4], "big")
            if (next_header & 0xFFE00000) == 0xFFE00000:
                return offset
    return -1


def convert_standalone(source: Path, destination: Path, ffmpeg: str) -> str:
    sig = audio_signature(source)
    destination.parent.mkdir(parents=True, exist_ok=True)
    if sig == "module":
        shutil.copy2(source, destination)
        return "copied unchanged (tracker module)"

    if sig in ("mp3", "ogg", "wav"):
        fmt = sig
    elif source.suffix.lower() in (".mp3", ".zik"):
        # Some .zik tracks have a zero-filled legacy prefix, so the stream
        # signature may be unknown even though FFmpeg can decode the MP3.
        # Try transcode-to-MP3 rather than silently skipping that track.
        fmt = "mp3"
    else:
        raise RuntimeError(f"unrecognized audio signature: {source.name}")

    codec_args = ["-ar", "22050"]
    if fmt == "mp3":
        codec_args += ["-codec:a", "libmp3lame", "-b:a", "64k"]
    elif fmt == "ogg":
        codec_args += ["-codec:a", "libvorbis", "-q:a", "3"]
    else:
        codec_args += ["-codec:a", "pcm_s16le"]

    with tempfile.TemporaryDirectory(prefix="bb_audio_") as td:
        temp = Path(td) / ("converted." + fmt)
        run_ffmpeg(ffmpeg, source, temp, codec_args=codec_args)
        if audio_signature(temp) != fmt:
            raise RuntimeError(f"converted file signature validation failed: {source.name}")
        shutil.copy2(temp, destination)
    return f"converted to 22050 Hz {fmt} -> {destination}"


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
        tdpath = Path(td)
        for index in range(count):
            if pos + SFX_ENTRY.size > len(raw):
                raise RuntimeError(f"sample {index}: truncated header")
            n_buff, size = SFX_ENTRY.unpack_from(raw, pos)
            pos += SFX_ENTRY.size
            if size < 0 or pos + size > len(raw):
                raise RuntimeError(f"sample {index}: invalid payload size {size}")
            blob = raw[pos:pos + size]
            pos += size

            sample_src = tdpath / f"sample_{index:04d}.wav"
            sample_dst = tdpath / f"converted_{index:04d}.wav"
            sample_src.write_bytes(blob)
            if audio_signature(sample_src) == "wav":
                run_ffmpeg(ffmpeg, sample_src, sample_dst, codec_args=[
                    "-ar", "22050", "-acodec", "pcm_s16le"
                ])
                if audio_signature(sample_dst) != "wav":
                    raise RuntimeError(f"sample {index}: converted output is not WAV")
                blob = sample_dst.read_bytes()
                changed += 1

            # Preserve the original buffer-count field and bank container layout.
            output.extend(SFX_ENTRY.pack(n_buff, len(blob)))
            output.extend(blob)

        if pos != len(raw):
            raise RuntimeError(f"unexpected {len(raw) - pos} trailing bytes in SFX bank")

    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(output if changed else raw)
    if changed:
        return f"converted {changed}/{count} embedded WAV samples to 22050 Hz -> {destination}"
    return f"copied unchanged (no embedded WAV samples) -> {destination}"


def convert_folder(source_dir: Path, ffmpeg: str, log=print) -> tuple[int, int, Path]:
    source_dir = source_dir.resolve()
    if not source_dir.is_dir():
        raise ValueError(f"Not a folder: {source_dir}")
    if source_dir.name.lower() == "data":
        raise ValueError(
            "The source folder is already named 'data', so it would be the runtime output too. "
            "Select a separate source folder (for example data_psp or data_original)."
        )

    output_dir = source_dir.parent / "data"
    if output_dir.resolve() == source_dir:
        raise ValueError("Source and output folders must be different")

    # Snapshot inputs before writing. Never scan converted outputs recursively.
    inputs = sorted(p for p in source_dir.rglob("*")
                    if p.is_file() and p.suffix.lower() in (".mp3", ".sfx", ".zik"))
    if not inputs:
        raise ValueError(f"No .mp3, .sfx, or .zik files found in {source_dir}")

    converted = skipped = 0
    for source in inputs:
        relative = source.relative_to(source_dir)
        destination = output_dir / relative
        try:
            if source.suffix.lower() == ".sfx":
                result = convert_sfx(source, destination, ffmpeg)
            else:
                result = convert_standalone(source, destination, ffmpeg)
            log(f"{relative}: {result}")
            converted += int(result.startswith("converted"))
            skipped += int(not result.startswith("converted"))
        except Exception as exc:
            # Keep the runtime data tree complete even if FFmpeg cannot decode
            # an unusual legacy track. The source stays untouched; the log makes
            # it clear that this particular file was not resampled.
            try:
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, destination)
                log(f"WARNING {relative}: copied unchanged after conversion failed ({exc}) -> {destination}")
            except Exception as copy_exc:
                log(f"ERROR {relative}: conversion failed ({exc}); copy failed ({copy_exc})")
            skipped += 1

    return converted, skipped, output_dir


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", nargs="?", help="source asset folder; output goes to sibling data/")
    parser.add_argument("--ffmpeg", default="ffmpeg", help="ffmpeg executable (default: ffmpeg on PATH)")
    args = parser.parse_args()
    if shutil.which(args.ffmpeg) is None and not Path(args.ffmpeg).is_file():
        message = "ffmpeg was not found. Install ffmpeg and add it to PATH, or pass --ffmpeg."
        if args.folder:
            print(message, file=sys.stderr)
        else:
            root = tk.Tk(); root.withdraw(); messagebox.showerror("Audio conversion", message); root.destroy()
        return 2

    if args.folder:
        try:
            converted, skipped, output = convert_folder(Path(args.folder), args.ffmpeg)
            print(f"Finished. Converted: {converted}; unchanged/skipped: {skipped}. Output: {output}")
            return 0 if converted or skipped else 1
        except Exception as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 1

    root = tk.Tk()
    root.title("PSP audio converter — 22050 Hz")
    root.geometry("780x470")
    output = tk.Text(root, wrap="word", height=20, state="disabled")
    output.pack(fill="both", expand=True, padx=8, pady=8)

    def log(message: str) -> None:
        output.configure(state="normal")
        output.insert("end", message + "\n")
        output.see("end")
        output.configure(state="disabled")
        root.update_idletasks()

    def choose_and_convert() -> None:
        selected = filedialog.askdirectory(parent=root, title="Select the SOURCE asset folder")
        if not selected:
            return
        run_button.configure(state="disabled")
        log(f"Source: {selected}")
        try:
            converted, skipped, destination = convert_folder(Path(selected), args.ffmpeg, log=log)
            log(f"Finished. Converted: {converted}; unchanged/skipped: {skipped}.")
            log(f"Output folder: {destination}")
            messagebox.showinfo("Audio conversion",
                f"Finished.\nConverted: {converted}\nUnchanged/skipped: {skipped}\n\n"
                f"Output: {destination}\nSource files were not modified.", parent=root)
        except Exception as exc:
            log(f"ERROR: {exc}")
            messagebox.showerror("Audio conversion", str(exc), parent=root)
        finally:
            run_button.configure(state="normal")

    ttk.Label(root, text="Select the original/source asset folder. Converted audio is written to its sibling data/ folder.").pack(anchor="w", padx=8, pady=(0, 6))
    run_button = ttk.Button(root, text="Choose source folder and convert", command=choose_and_convert)
    run_button.pack(padx=8, pady=(0, 8))
    root.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
