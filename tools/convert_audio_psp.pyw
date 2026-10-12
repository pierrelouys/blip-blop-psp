#!/usr/bin/env python3
"""Convert supported PSP audio assets into a separate data_audio_psp/data tree.

Requires ffmpeg on PATH. Select the original data folder (or pass it as an
argument). The source tree is never modified. .sfx banks are copied byte-for-byte
and never parsed or converted. Standalone MP3/Ogg/WAV audio in .mp3/.zik files
is re-encoded to 22,050 Hz; tracker modules and unrecognized files are copied
unchanged. All other files are mirrored unchanged to preserve relative paths.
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


def convert_standalone(path: Path, destination: Path, ffmpeg: str) -> str:
    sig = audio_signature(path)
    destination.parent.mkdir(parents=True, exist_ok=True)
    if sig == "module":
        shutil.copy2(path, destination)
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
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(temp, destination)
    return f"converted to 22050 Hz {fmt}"


def convert_folder(folder: Path, ffmpeg: str, log=print) -> tuple[int, int]:
    """Create a clean mirrored output tree; never write under the source tree."""
    folder = folder.resolve()
    if not folder.is_dir():
        raise ValueError(f"Not a folder: {folder}")
    output = folder.parent / "data_audio_psp" / "data"
    if output == folder or folder in output.parents:
        raise ValueError("Input and output folders must differ")
    if output.exists():
        shutil.rmtree(output)
    output.mkdir(parents=True, exist_ok=True)
    converted = skipped = 0
    files = sorted(path for path in folder.rglob("*") if path.is_file())
    for path in files:
        relative = path.relative_to(folder)
        destination = output / relative
        suffix = path.suffix.lower()
        destination.parent.mkdir(parents=True, exist_ok=True)
        if suffix == ".sfx":
            # Do not inspect the bank internals: byte-copy only.
            shutil.copy2(path, destination)
            log(f"{relative}: copied unchanged (.sfx conversion disabled)")
            skipped += 1
        elif suffix in (".mp3", ".zik"):
            try:
                result = convert_standalone(path, destination, ffmpeg)
                log(f"{relative}: {result} -> {destination}")
                converted += int(result.startswith("converted"))
                skipped += int(not result.startswith("converted"))
            except Exception as exc:
                # Preserve the file in the output tree even if ffmpeg cannot
                # decode it; never fall back to changing the source file.
                shutil.copy2(path, destination)
                log(f"ERROR {relative}: {exc}; copied unchanged to output")
                skipped += 1
        else:
            shutil.copy2(path, destination)
    log(f"Output data folder: {output}")
    return converted, skipped


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", nargs="?", help="data folder")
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
        selected = filedialog.askdirectory(parent=root, title="Select the data folder")
        if not selected:
            return
        run_button.configure(state="disabled")
        log(f"Folder: {selected}")
        try:
            converted, skipped = convert_folder(Path(selected), args.ffmpeg, log=log)
            log(f"Finished. Converted: {converted}; unchanged/skipped: {skipped}.")
            messagebox.showinfo("Audio conversion", f"Finished.\nConverted: {converted}\nUnchanged/skipped: {skipped}\n\nSource files are not modified. Output is written to data_audio_psp\\data; .sfx files are copied unchanged.", parent=root)
        except Exception as exc:
            log(f"ERROR: {exc}")
            messagebox.showerror("Audio conversion", str(exc), parent=root)
        finally:
            run_button.configure(state="normal")

    run_button = ttk.Button(root, text="Choose data and convert audio", command=choose_and_convert)
    run_button.pack(padx=8, pady=(0, 8))
    root.mainloop()
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
