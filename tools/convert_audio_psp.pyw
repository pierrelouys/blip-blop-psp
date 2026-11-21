#!/usr/bin/env python3
"""Convert only .zik and .mp3 files to MP3 at a chosen sample rate and bitrate.

Usage: py convert_audio_psp.pyw [path-to-input-folder] [--rate 44100] [--bitrate 64k]
Requires ffmpeg (with libmp3lame) on PATH.

Converted files are written into a sibling folder named data, at the same relative
paths and with the same file names. Nothing else is touched: other files already in
that data folder (converted graphics, fonts, banks) are left as they are, and only
audio files with the same relative path are overwritten. The input is never modified.
"""
from __future__ import annotations
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import traceback
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

RATES = ("22050", "44100", "48000")
BITRATES = ("48k", "64k", "96k", "128k")
DEFAULT_RATE = "44100"
DEFAULT_BITRATE = "64k"
AUDIO_SUFFIXES = (".zik", ".mp3")


def convert_audio(source: Path, destination: Path, ffmpeg: str, rate: str, bitrate: str) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="bb_audio_") as td:
        temp = Path(td) / "converted.mp3"
        cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", str(source),
               "-vn", "-ar", rate, "-codec:a", "libmp3lame", "-b:a", bitrate, str(temp)]
        result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        if result.returncode or not temp.is_file() or temp.stat().st_size == 0:
            raise RuntimeError(result.stderr.strip() or f"ffmpeg failed for {source.name}")
        shutil.copy2(temp, destination)


def convert_folder(input_dir: Path, rate: str = DEFAULT_RATE, bitrate: str = DEFAULT_BITRATE,
                   log=print, ffmpeg: str = "ffmpeg") -> Path:
    input_dir = input_dir.resolve()
    if not input_dir.is_dir():
        raise ValueError(f"Not a folder: {input_dir}")
    output = input_dir.parent / "data"
    if output == input_dir:
        raise ValueError("The input folder is already named 'data'. Select/copy the source assets "
                         "to a differently named folder so output can be written to the sibling 'data' folder.")
    if shutil.which(ffmpeg) is None and not Path(ffmpeg).is_file():
        raise RuntimeError("ffmpeg was not found. Install ffmpeg and add it to PATH.")
    files = sorted(p for p in input_dir.rglob("*") if p.is_file() and p.suffix.lower() in AUDIO_SUFFIXES)
    if not files:
        raise ValueError(f"No .zik or .mp3 files found under {input_dir}")
    for path in files:
        relative = path.relative_to(input_dir)
        try:
            convert_audio(path, output / relative, ffmpeg, rate, bitrate)
            log(f"{relative}: converted to {rate} Hz MP3 at {bitrate}")
        except Exception as exc:
            log(f"ERROR {relative}: {exc}")
            raise
    log(f"Finished: {len(files)} audio files converted.")
    log(f"Output: {output}")
    return output


class ConverterApp:
    def __init__(self, root):
        self.root = root
        root.title("Blip & Blop — audio converter (.zik / .mp3)")
        root.geometry("700x470")
        root.minsize(580, 380)
        self.path = tk.StringVar()
        self.rate = tk.StringVar(value=DEFAULT_RATE)
        self.bitrate = tk.StringVar(value=DEFAULT_BITRATE)
        ttk.Label(root, text="Input assets folder (must not be named data)", font=("Segoe UI", 11, "bold")).pack(anchor="w", padx=12, pady=(12, 4))
        row = ttk.Frame(root); row.pack(fill="x", padx=12)
        self.entry = ttk.Entry(row, textvariable=self.path); self.entry.pack(side="left", fill="x", expand=True)
        ttk.Button(row, text="Browse…", command=self.browse).pack(side="left", padx=(8, 0))
        self.drop_label = ttk.Label(root, text="Drop the input assets folder here", relief="groove", anchor="center")
        self.drop_label.pack(fill="x", padx=12, pady=10, ipady=16)
        try:
            from tkinterdnd2 import DND_FILES
            self.drop_label.drop_target_register(DND_FILES)
            self.drop_label.dnd_bind("<<Drop>>", self.drop)
            self.entry.drop_target_register(DND_FILES)
            self.entry.dnd_bind("<<Drop>>", self.drop)
        except Exception:
            self.drop_label.configure(text="Drag-and-drop needs tkinterdnd2; Browse works without it.\nInstall: py -m pip install tkinterdnd2")
        opts = ttk.Frame(root); opts.pack(fill="x", padx=12)
        ttk.Label(opts, text="Sample rate (Hz):").pack(side="left")
        ttk.Combobox(opts, textvariable=self.rate, values=RATES, width=8, state="readonly").pack(side="left", padx=(6, 18))
        ttk.Label(opts, text="Bitrate:").pack(side="left")
        ttk.Combobox(opts, textvariable=self.bitrate, values=BITRATES, width=6, state="readonly").pack(side="left", padx=6)
        ttk.Label(root, text="Converts only .zik and .mp3 into a sibling folder named data, keeping names and relative paths. Other files in data are left untouched. Input is never modified. Requires ffmpeg.").pack(anchor="w", padx=12, pady=(8, 0))
        buttons = ttk.Frame(root); buttons.pack(fill="x", padx=12, pady=8)
        self.run_button = ttk.Button(buttons, text="Convert audio", command=self.start); self.run_button.pack(side="left")
        ttk.Button(buttons, text="Close", command=root.destroy).pack(side="right")
        self.logbox = tk.Text(root, height=14, wrap="word", state="disabled")
        self.logbox.pack(fill="both", expand=True, padx=12, pady=(0, 12))

    def browse(self):
        selected = filedialog.askdirectory(title="Select the original data folder")
        if selected: self.path.set(selected)

    def drop(self, event):
        try:
            items = self.root.tk.splitlist(event.data)
            if items: self.path.set(items[0].strip("{}"))
        except Exception:
            self.path.set(event.data.strip("{}"))

    def log(self, message):
        self.root.after(0, self._append_log, message)

    def _append_log(self, message):
        self.logbox.configure(state="normal")
        self.logbox.insert("end", message + "\n")
        self.logbox.see("end")
        self.logbox.configure(state="disabled")

    def start(self):
        source = Path(self.path.get().strip().strip('"'))
        if not source.is_dir():
            messagebox.showerror("Select data folder", "Choose or drop the original data folder first.")
            return
        output = source.resolve().parent / "data"
        rate, bitrate = self.rate.get(), self.bitrate.get()
        self.run_button.configure(state="disabled")
        self.logbox.configure(state="normal"); self.logbox.delete("1.0", "end"); self.logbox.configure(state="disabled")
        def worker():
            try:
                convert_folder(source, rate, bitrate, self.log)
                self.root.after(0, lambda: messagebox.showinfo("Conversion complete", f"Converted audio written to:\n{output}"))
            except Exception as exc:
                self.log("ERROR: " + str(exc))
                self.log(traceback.format_exc())
                error_text = str(exc)
                self.root.after(0, lambda message=error_text: messagebox.showerror("Conversion failed", message))
            finally:
                self.root.after(0, lambda: self.run_button.configure(state="normal"))
        threading.Thread(target=worker, daemon=True).start()


def main():
    parser = argparse.ArgumentParser(description="Convert .zik/.mp3 files to MP3.")
    parser.add_argument("folder", nargs="?")
    parser.add_argument("--rate", choices=RATES, default=DEFAULT_RATE)
    parser.add_argument("--bitrate", choices=BITRATES, default=DEFAULT_BITRATE)
    args = parser.parse_args()
    try:
        from tkinterdnd2 import TkinterDnD
        root = TkinterDnD.Tk()
    except Exception:
        root = tk.Tk()
    app = ConverterApp(root)
    app.rate.set(args.rate); app.bitrate.set(args.bitrate)
    if args.folder: app.path.set(str(Path(args.folder).resolve()))
    root.mainloop()


if __name__ == "__main__":
    main()
