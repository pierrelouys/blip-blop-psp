#!/usr/bin/env python3
"""Convert graphics, fonts and audio into a separate sibling folder named data.

Usage: py convert_psp.pyw [path-to-input-folder]
Requires Pillow and ffmpeg. Install tkinterdnd2 for drag-and-drop support.
The selected input is never modified. .sfx banks are copied unchanged.
"""
from __future__ import annotations
import collections
import os
from pathlib import Path
import shutil
import struct
import sys
import threading
import traceback
import subprocess
import tempfile
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

try:
    from PIL import Image
except ImportError:
    Image = None

MAGIC_LGX = b"LGX"
MAGIC_P8I = b"P8I"
HEADER = struct.Struct("<3sBHHH")
P8I_METADATA = struct.Struct("<HHB")  # logical width, height, source LGX version
I32 = struct.Struct("<i")


def decode_lgx(blob: bytes):
    if len(blob) < HEADER.size:
        raise ValueError("LGX header is truncated")
    magic, version, width, height, depth = HEADER.unpack_from(blob)
    if magic != MAGIC_LGX or version not in (0, 1) or depth != 16 or not width or not height:
        raise ValueError(f"unsupported LGX header magic={magic!r} version={version} depth={depth} size={width}x{height}")
    pixels = width * height
    payload = blob[HEADER.size:]
    values = []
    if version == 0:
        if len(payload) < pixels * 2:
            raise ValueError("LGX v0 pixel data is truncated")
        values = list(struct.unpack_from("<" + "H" * pixels, payload))
    else:
        if len(payload) % 2:
            raise ValueError("LGX v1 payload has an odd byte count")
        words = memoryview(payload).cast("H")
        i = 0
        while len(values) < pixels:
            if i >= len(words):
                raise ValueError("LGX v1 RLE stream ended early")
            token = int(words[i]); i += 1
            if token & 0x8000:
                run = token & 0x7FFF
                if run <= 0 or i >= len(words):
                    raise ValueError("invalid LGX v1 run")
                colour = int(words[i]); i += 1
                if colour >= 0x8000 or run > pixels - len(values):
                    raise ValueError("LGX v1 run exceeds image bounds")
                values.extend([colour] * run)
            else:
                values.append(token)
        # Legacy decoder stops after width*height output pixels; preserve that
        # behavior and ignore any trailing padding in the source record.
    if version == 0:
        colors = [(((v >> 11) & 31) * 255 // 31,
                   ((v >> 5) & 63) * 255 // 63,
                   (v & 31) * 255 // 31) for v in values]
        # Exact color produced by SDL_MapRGB on the original RGB565 surface.
        key = (30 * 255 // 31, 52 * 255 // 63, 18 * 255 // 31)  # RGB(246,210,148)
    else:
        colors = [(((v >> 10) & 31) * 255 // 31,
                   ((v >> 5) & 31) * 255 // 31,
                   (v & 31) * 255 // 31) for v in values]
        key = (30 * 255 // 31, 25 * 255 // 31, 18 * 255 // 31)  # RGB(246,205,148) mapped to RGB555
    return width, height, version, colors, key


def median_cut_palette(colors, key, max_colors=255):
    counts = collections.Counter(c for c in colors if c != key)
    if not counts:
        return [key], {key: 0}
    buckets = [list(counts.items())]
    while len(buckets) < max_colors:
        candidates = []
        for bi, bucket in enumerate(buckets):
            if len(bucket) < 2:
                continue
            ranges = [max(c[0][ch] for c in bucket) - min(c[0][ch] for c in bucket) for ch in range(3)]
            channel = max(range(3), key=lambda ch: ranges[ch])
            score = ranges[channel] * sum(count for _, count in bucket)
            if score > 0:
                candidates.append((score, bi, channel))
        if not candidates:
            break
        _, bi, channel = max(candidates)
        bucket = sorted(buckets.pop(bi), key=lambda item: item[0][channel])
        total = sum(n for _, n in bucket)
        running = 0
        split = 1
        for j, (_, n) in enumerate(bucket[:-1], 1):
            running += n
            split = j
            if running * 2 >= total:
                break
        buckets.insert(bi, bucket[split:])
        buckets.insert(bi, bucket[:split])
    palette = [key]
    mapping = {key: 0}
    for bucket in buckets[:max_colors]:
        total = sum(n for _, n in bucket)
        color = tuple(sum(rgb[ch] * n for rgb, n in bucket) // total for ch in range(3))
        # Palette index 0 is the transparency key. Never let a non-key cluster
        # map to the same RGB, or SDL's color-key blit would hide it as well.
        if color == key:
            color = (color[0] + 1, color[1], color[2]) if color[0] < 255 else (color[0] - 1, color[1], color[2])
        idx = len(palette)
        palette.append(color)
        for rgb, _ in bucket:
            mapping[rgb] = idx
    return palette, mapping


def packbits(data: bytes) -> bytes:
    out = bytearray()
    n = len(data); i = 0
    while i < n:
        run = 1
        while i + run < n and run < 128 and data[i + run] == data[i]:
            run += 1
        if run >= 3:
            out.append(0x80 | (run - 1)); out.append(data[i]); i += run
            continue
        start = i; i += run
        while i < n and i - start < 128:
            run = 1
            while i + run < n and run < 128 and data[i + run] == data[i]:
                run += 1
            if run >= 3:
                break
            take = min(run, 128 - (i - start))
            i += take
            if take < run:
                break
        literal = data[start:i]
        out.append(len(literal) - 1); out.extend(literal)
    return bytes(out)


def convert_image(blob: bytes) -> bytes:
    """Lanczos-downscale one LGX image and store it as indexed P8I v2."""
    if Image is None:
        raise RuntimeError("Pillow is required for Lanczos resizing. Install it with: py -m pip install Pillow")
    width, height, version, colors, key = decode_lgx(blob)
    target_width = max(1, (width * 9 + 8) // 16)
    target_height = max(1, (height * 9 + 8) // 16)

    # Premultiplied-alpha filtering avoids key-color fringes; the old runtime
    # only supports a color key, so restore binary transparency after filtering.
    rgba = Image.new("RGBA", (width, height))
    rgba.putdata([(r, g, b, 0 if rgb == key else 255) for rgb in colors
                  for r, g, b in [rgb]])
    resampling = getattr(Image, "Resampling", Image).LANCZOS
    filtered = rgba.convert("RGBa").resize((target_width, target_height), resample=resampling).convert("RGBA")
    scaled_colors = []
    for r, g, b, alpha in filtered.getdata():
        scaled_colors.append(key if alpha < 128 else (r, g, b))

    palette, mapping = median_cut_palette(scaled_colors, key)
    indices = bytes(mapping[c] for c in scaled_colors)
    palette_bytes = bytearray()
    for i in range(256):
        r, g, b = palette[i] if i < len(palette) else (0, 0, 0)
        palette_bytes.extend((r, g, b))
    header = HEADER.pack(MAGIC_P8I, 2, target_width, target_height, 8)
    metadata = P8I_METADATA.pack(width, height, version)
    return header + metadata + bytes(palette_bytes) + packbits(indices)


def convert_gfx(path: Path) -> tuple[int, int, int]:
    raw = path.read_bytes()
    if len(raw) < 4:
        raise ValueError("GFX file is shorter than its image count")
    count = I32.unpack_from(raw, 0)[0]
    if count < 0 or count > 4096:
        raise ValueError(f"invalid GFX image count {count}")
    pos = 4
    out = bytearray(I32.pack(count))
    total_in = len(raw); total_out = 4; converted = 0
    for image_no in range(count):
        if pos + 12 > len(raw):
            raise ValueError(f"image {image_no}: truncated record header")
        xspot, yspot, size = struct.unpack_from("<iii", raw, pos); pos += 12
        if size < HEADER.size or pos + size > len(raw):
            raise ValueError(f"image {image_no}: invalid payload size {size}")
        blob = raw[pos:pos + size]; pos += size
        if blob[:3] == MAGIC_LGX:
            new_blob = convert_image(blob)
            converted += 1
        elif blob[:3] == MAGIC_P8I:
            new_blob = blob  # safe to rerun on an already converted tree
        else:
            raise ValueError(f"image {image_no}: unknown payload magic {blob[:3]!r}")
        out.extend(struct.pack("<iii", xspot, yspot, len(new_blob)))
        out.extend(new_blob)
        total_out += 12 + len(new_blob)
    if pos != len(raw):
        raise ValueError(f"unexpected trailing bytes after {count} images: {len(raw)-pos}")
    path.write_bytes(out)
    return count, total_in, total_out



def convert_font(path: Path) -> tuple[int, int, int]:
    """Convert the 255 optional LGX glyph payloads in a binary .lft font bank."""
    raw = path.read_bytes()
    if len(raw) < 8:
        raise ValueError("font bank is shorter than its height/spacing header")
    out = bytearray(raw[:8])  # h and spc remain in logical units.
    pos = 8
    total_in = len(raw)
    converted = 0
    for glyph in range(1, 256):
        if pos + 4 > len(raw):
            raise ValueError(f"glyph {glyph}: missing payload length")
        size = I32.unpack_from(raw, pos)[0]
        pos += 4
        if size < 0 or pos + size > len(raw):
            raise ValueError(f"glyph {glyph}: invalid payload size {size}")
        payload = raw[pos:pos + size]
        pos += size
        if size and payload[:3] == MAGIC_LGX:
            payload = convert_image(payload)
            converted += 1
        elif size and payload[:3] != MAGIC_P8I:
            raise ValueError(f"glyph {glyph}: unsupported image payload {payload[:3]!r}")
        out.extend(I32.pack(len(payload)))
        out.extend(payload)
    if pos != len(raw):
        raise ValueError(f"unexpected {len(raw) - pos} trailing bytes in font bank")
    path.write_bytes(out)
    return converted, total_in, len(out)

def convert_audio(source: Path, destination: Path, ffmpeg: str) -> None:
    """Re-encode .zik/.mp3 as 22.05 kHz MP3 while retaining the game filename."""
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="bb_audio_") as td:
        temp = Path(td) / "converted.mp3"
        cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", str(source),
               "-vn", "-ar", "22050", "-codec:a", "libmp3lame", "-b:a", "64k", str(temp)]
        result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        if result.returncode or not temp.is_file() or temp.stat().st_size == 0:
            raise RuntimeError(result.stderr.strip() or f"ffmpeg failed for {source.name}")
        shutil.copy2(temp, destination)


def convert_folder(data_dir: Path, log=print, ffmpeg="ffmpeg"):
    """Convert into a sibling `data` directory without modifying the input."""
    data_dir = data_dir.resolve()
    if not data_dir.is_dir():
        raise ValueError(f"Not a folder: {data_dir}")
    output = data_dir.parent / "data"
    if output == data_dir:
        raise ValueError("The input folder is already named 'data'. Select/copy the source assets to a differently named folder so output can safely be written to the sibling 'data' folder.")
    if shutil.which(ffmpeg) is None and not Path(ffmpeg).is_file():
        raise RuntimeError("ffmpeg was not found. Install ffmpeg and add it to PATH.")
    if output.exists():
        shutil.rmtree(output)
    shutil.copytree(data_dir, output)
    files = sorted(p for p in output.rglob("*") if p.is_file())
    image_banks = 0; total_images = 0; converted_audio = 0; skipped_sfx = 0
    for index, path in enumerate(files, 1):
        relative = path.relative_to(output)
        suffix = path.suffix.lower()
        try:
            if suffix == ".gfx":
                count, old_size, new_size = convert_gfx(path)
                image_banks += 1; total_images += count
                log(f"{relative}: {count} downscaled images ({old_size:,} -> {new_size:,} bytes)")
            elif suffix == ".lft":
                # Preserve original bitmap glyphs. Lanczos/indexed conversion
                # destroys thin strokes and makes PSP text visibly grainy.
                # The runtime already understands native LGX glyph payloads.
                shutil.copy2(path, target)
                log(f"{relative}: font bank copied unchanged ({path.stat().st_size:,} bytes)")
            elif suffix in (".zik", ".mp3"):
                convert_audio(data_dir / relative, path, ffmpeg)
                converted_audio += 1
                log(f"{relative}: converted to 22050 Hz MP3")
            elif suffix == ".sfx":
                # Preserve original bank bytes; no embedded sample conversion.
                shutil.copy2(data_dir / relative, path)
                skipped_sfx += 1
                log(f"{relative}: copied unchanged (.sfx conversion disabled)")
        except Exception as exc:
            log(f"ERROR {relative}: {exc}")
            raise
    log(f"Finished: {image_banks} image/font banks, {total_images} images/glyphs, {converted_audio} audio files converted, {skipped_sfx} SFX banks unchanged.")
    log(f"Output: {output}")
    return output


class ConverterApp:
    def __init__(self, root):
        self.root = root
        root.title("Blip & Blop — PSP asset converter")
        root.geometry("700x470")
        root.minsize(580, 380)
        self.path = tk.StringVar()
        ttk.Label(root, text="Input assets folder (must not be named data)", font=("Segoe UI", 11, "bold")).pack(anchor="w", padx=12, pady=(12, 4))
        row = ttk.Frame(root); row.pack(fill="x", padx=12)
        self.entry = ttk.Entry(row, textvariable=self.path); self.entry.pack(side="left", fill="x", expand=True)
        ttk.Button(row, text="Browse…", command=self.browse).pack(side="left", padx=(8, 0))
        self.drop_label = ttk.Label(root, text="Drop the input assets folder here", relief="groove", anchor="center")
        self.drop_label.pack(fill="x", padx=12, pady=10, ipady=16)
        try:
            from tkinterdnd2 import DND_FILES, TkinterDnD
            self.drop_label.drop_target_register(DND_FILES)
            self.drop_label.dnd_bind("<<Drop>>", self.drop)
            self.entry.drop_target_register(DND_FILES)
            self.entry.dnd_bind("<<Drop>>", self.drop)
        except Exception:
            self.drop_label.configure(text="Drag-and-drop needs tkinterdnd2; Browse works without it.\nInstall: py -m pip install tkinterdnd2")
        ttk.Label(root, text="Writes converted files to a sibling folder named data. .gfx use Lanczos; .lft fonts and .sfx are copied unchanged; .zik/.mp3 are re-encoded. Input is never modified. Requires Pillow and ffmpeg.").pack(anchor="w", padx=12)
        buttons = ttk.Frame(root); buttons.pack(fill="x", padx=12, pady=8)
        self.run_button = ttk.Button(buttons, text="Convert to data", command=self.start); self.run_button.pack(side="left")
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
        if output.exists() and not messagebox.askyesno("Replace output?", f"This will replace the existing folder:\n{output}\n\nContinue?"):
            return
        self.run_button.configure(state="disabled")
        self.logbox.configure(state="normal"); self.logbox.delete("1.0", "end"); self.logbox.configure(state="disabled")
        def worker():
            try:
                convert_folder(source, self.log)
                self.root.after(0, lambda: messagebox.showinfo("Conversion complete", f"Converted assets written to:\n{output}"))
            except Exception as exc:
                self.log("ERROR: " + str(exc))
                self.log(traceback.format_exc())
                error_text = str(exc)
                self.root.after(0, lambda message=error_text: messagebox.showerror("Conversion failed", message))
            finally:
                self.root.after(0, lambda: self.run_button.configure(state="normal"))
        threading.Thread(target=worker, daemon=True).start()


def main():
    initial = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else None
    try:
        from tkinterdnd2 import TkinterDnD
        root = TkinterDnD.Tk()
    except Exception:
        root = tk.Tk()
    app = ConverterApp(root)
    if initial: app.path.set(str(initial))
    root.mainloop()


if __name__ == "__main__":
    main()
