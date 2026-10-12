#!/usr/bin/env python3
"""Convert PSP audio assets to 22,050 Hz while preserving game bank formats.

Requires ffmpeg on PATH. Select data_psp (or pass it as an argument).
Standalone .mp3 and audio .zik files are re-encoded at 22.05 kHz. Embedded
WAV samples inside .sfx banks are re-encoded as 16-bit PCM WAV and the bank
container is rebuilt. Original files are backed up with a .bak suffix.
Tracker-module .zik files are left untouched because ffmpeg cannot reliably
convert them without changing their playback model.
"""
from __future__ import annotations

import argparse
import os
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
    with path.open("rb") as f:
        head = f.read(16)
    if head.startswith(b"OggS"):
        return "ogg"
    if head.startswith(b"RIFF") and head[8:12] == b"WAVE":
        return "wav"
    if head.startswith(b"ID3") or (len(head) >= 2 and head[0] == 0xFF and head[1] & 0xE0 == 0xE0):
        return "mp3"
    if head.startswith(b"MThd") or head.startswith(b"Extended Module: ") or head.startswith(b"IMPM"):
        return "module"
    return "unknown"


def convert_standalone(path: Path, ffmpeg: str) -> str:
    sig = audio_signature(path)
    if sig == "module":
        return "left unchanged (tracker module; not sample-rate converted)"
    if path.suffix.lower() == ".mp3":
        fmt = "mp3"
    elif sig == "ogg":
        fmt = "ogg"
    elif sig == "mp3":
        fmt = "mp3"
    elif sig == "wav":
        fmt = "wav"
    else:
        raise RuntimeError(f"unrecognized audio signature: {path.name}")
    codec_args = ["-ar", "22050"]
    if fmt == "mp3":
        codec_args += ["-codec:a", "libmp3lame", "-b:a", "64k"]
    elif fmt == "ogg":
        codec_args += ["-codec:a", "libvorbis", "-q:a", "3"]
    elif fmt == "wav":
        codec_args += ["-codec:a", "pcm_s16le"]
    with tempfile.TemporaryDirectory(prefix="bb_audio_") as td:
        temp = Path(td) / ("converted." + fmt)
        run_ffmpeg(ffmpeg, path, temp, codec_args=codec_args)
        if audio_signature(temp) not in (fmt,):
            raise RuntimeError(f"converted file signature validation failed: {path.name}")
        backup = path.with_suffix(path.suffix + ".bak")
        if not backup.exists():
            shutil.copy2(path, backup)
        shutil.copy2(temp, path)
    return f"converted to 22050 Hz {fmt}"


def convert_sfx(path: Path, ffmpeg: str) -> str:
    raw = path.read_bytes()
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
            if pos + 8 > len(raw):
                raise RuntimeError(f"sample {index}: truncated header")
            n_buff, size = SFX_ENTRY.unpack_from(raw, pos)
            pos += 8
            if size < 0 or pos + size > len(raw):
                raise RuntimeError(f"sample {index}: invalid payload size {size}")
            blob = raw[pos:pos + size]
            pos += size
            src = tdpath / f"sample_{index:04d}.wav"
            dst = tdpath / f"converted_{index:04d}.wav"
            src.write_bytes(blob)
            if audio_signature(src) == "wav":
                run_ffmpeg(ffmpeg, src, dst, codec_args=[
                    "-ar", "22050", "-acodec", "pcm_s16le"
                ])
                converted = dst.read_bytes()
                if audio_signature(dst) != "wav":
                    raise RuntimeError(f"sample {index}: converted output is not WAV")
                blob = converted
                changed += 1
            # Preserve the original buffer-count field; runtime reads sample bytes.
            output.extend(SFX_ENTRY.pack(n_buff, len(blob)))
            output.extend(blob)
        if pos != len(raw):
            raise RuntimeError(f"unexpected {len(raw) - pos} trailing bytes in SFX bank")
        if changed == 0:
            return "left unchanged (no embedded WAV samples found)"
        backup = path.with_suffix(path.suffix + ".bak")
        if not backup.exists():
            shutil.copy2(path, backup)
        path.write_bytes(output)
    return f"converted {changed}/{count} embedded WAV samples to 22050 Hz"


def convert_folder(folder: Path, ffmpeg: str, log=print) -> tuple[int, int]:
    folder = folder.resolve()
    if not folder.is_dir():
        raise ValueError(f"Not a folder: {folder}")
    if folder.name.lower() != "data_psp":
        log("Warning: selected folder is not named data_psp; proceeding because it may be a custom output folder.")
    converted = skipped = 0
    for path in sorted(folder.iterdir()):
        if not path.is_file():
            continue
        suffix = path.suffix.lower()
        if suffix == ".sfx":
            try:
                result = convert_sfx(path, ffmpeg)
                log(f"{path.name}: {result}")
                converted += int(result.startswith("converted"))
                skipped += int(not result.startswith("converted"))
            except Exception as exc:
                log(f"ERROR {path.name}: {exc}")
        elif suffix in (".mp3", ".zik"):
            try:
                result = convert_standalone(path, ffmpeg)
                log(f"{path.name}: {result}")
                converted += int(result.startswith("converted"))
                skipped += int(not result.startswith("converted"))
            except Exception as exc:
                log(f"ERROR {path.name}: {exc}")
    return converted, skipped


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", nargs="?", help="data_psp folder")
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
            convert_folder(Path(args.folder), args.ffmpeg)
            return 0
        except Exception as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 1

    # A .pyw launched by double-click has no console, so show conversion output
    # in a small GUI rather than silently printing it to a hidden stdout.
    root = tk.Tk()
    root.title("PSP audio converter — 22050 Hz")
    root.geometry("760x460")
    output = tk.Text(root, wrap="word", height=20, state="disabled")
    output.pack(fill="both", expand=True, padx=8, pady=8)

    def log(message: str) -> None:
        output.configure(state="normal")
        output.insert("end", message + "\n")
        output.see("end")
        output.configure(state="disabled")
        root.update_idletasks()

    def choose_and_convert() -> None:
        selected = filedialog.askdirectory(parent=root, title="Select the data_psp folder")
        if not selected:
            return
        run_button.configure(state="disabled")
        log(f"Folder: {selected}")
        try:
            converted, skipped = convert_folder(Path(selected), args.ffmpeg, log=log)
            log(f"Finished. Converted: {converted}; unchanged/skipped: {skipped}.")
            messagebox.showinfo("Audio conversion", f"Finished.\nConverted: {converted}\nUnchanged/skipped: {skipped}\n\nOriginals are backed up as .bak files.", parent=root)
        except Exception as exc:
            log(f"ERROR: {exc}")
            messagebox.showerror("Audio conversion", str(exc), parent=root)
        finally:
            run_button.configure(state="normal")

    run_button = ttk.Button(root, text="Choose data_psp and convert audio", command=choose_and_convert)
    run_button.pack(padx=8, pady=(0, 8))
    root.mainloop()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
