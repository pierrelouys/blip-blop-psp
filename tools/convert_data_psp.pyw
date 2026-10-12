#!/usr/bin/env python3
"""Convert Blip & Blop .gfx banks to indexed 8-bit P8I assets for PSP-1000.

Usage: py convert_data_psp.pyw [path-to-source-folder]
The output is a sibling folder named data. Every .gfx image is resized to
9/16 of its original width and height (640x480 artwork becomes 360x270),
quantized to indexed color, and RLE encoded. The original logical image size and
hotspot are retained as metadata so the renderer can scale source rectangles
back to their original logical dimensions. Other files are copied to make a
complete runtime data/ tree. Original files are never modified.

Optional drag/drop GUI dependency: py -m pip install tkinterdnd2
"""
from __future__ import annotations
import collections
import os
import re
from pathlib import Path
import shutil
import struct
import sys
import threading
import traceback
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

MAGIC_LGX = b"LGX"
MAGIC_P8I = b"P8I"
HEADER = struct.Struct("<3sBHHH")
I32 = struct.Struct("<i")
SCALE_NUM = 9
SCALE_DEN = 16
# P8I depth 9 marks a scaled surface; four bytes after its palette store the
# original logical width and height. Depth 8 remains compatible with old P8I.
P8I_SCALED_DEPTH = 9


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


def decode_p8i(blob: bytes):
    """Decode legacy P8I to RGB pixels. Scaled P8I is already converted."""
    if len(blob) < HEADER.size + 768:
        raise ValueError("P8I image is truncated")
    magic, version, width, height, depth = HEADER.unpack_from(blob)
    if magic != MAGIC_P8I or version not in (0, 1) or depth != 8 or not width or not height:
        raise ValueError("unsupported P8I image header")
    pixels = width * height
    palette_start = HEADER.size
    palette = [tuple(blob[palette_start + i * 3:palette_start + i * 3 + 3]) for i in range(256)]
    encoded = blob[palette_start + 768:]
    indices = bytearray()
    pos = 0
    while pos < len(encoded) and len(indices) < pixels:
        token = encoded[pos]
        pos += 1
        count = (token & 0x7f) + 1 if token & 0x80 else token + 1
        if count > pixels - len(indices):
            raise ValueError("P8I RLE stream exceeds image bounds")
        if token & 0x80:
            if pos >= len(encoded):
                raise ValueError("P8I RLE run is truncated")
            indices.extend([encoded[pos]] * count)
            pos += 1
        else:
            if pos + count > len(encoded):
                raise ValueError("P8I literal run is truncated")
            indices.extend(encoded[pos:pos + count])
            pos += count
    if len(indices) != pixels or pos != len(encoded):
        raise ValueError("P8I RLE stream has the wrong decoded length")
    colors = [palette[i] for i in indices]
    return width, height, version, colors, palette[0]


def resize_nearest(colors, width: int, height: int):
    """Resize RGB pixels without third-party dependencies, retaining aspect ratio."""
    new_width = max(1, (width * SCALE_NUM + SCALE_DEN // 2) // SCALE_DEN)
    new_height = max(1, (height * SCALE_NUM + SCALE_DEN // 2) // SCALE_DEN)
    resized = []
    for y in range(new_height):
        source_y = min(height - 1, (y * height) // new_height)
        row = source_y * width
        for x in range(new_width):
            source_x = min(width - 1, (x * width) // new_width)
            resized.append(colors[row + source_x])
    return new_width, new_height, resized


def convert_image(blob: bytes) -> bytes:
    if len(blob) < HEADER.size:
        raise ValueError("image header is truncated")
    magic, version, width, height, depth = HEADER.unpack_from(blob)
    if magic == MAGIC_P8I and depth == P8I_SCALED_DEPTH:
        # An already scaled image is kept intact, making repeat conversions safe.
        return blob
    if magic == MAGIC_LGX:
        width, height, version, colors, key = decode_lgx(blob)
    elif magic == MAGIC_P8I:
        width, height, version, colors, key = decode_p8i(blob)
    else:
        raise ValueError(f"unsupported image magic {magic!r}")

    logical_width, logical_height = width, height
    width, height, colors = resize_nearest(colors, width, height)
    palette, mapping = median_cut_palette(colors, key)
    indices = bytes(mapping[c] for c in colors)
    palette_bytes = bytearray()
    for i in range(256):
        r, g, b = palette[i] if i < len(palette) else (0, 0, 0)
        palette_bytes.extend((r, g, b))
    header = HEADER.pack(MAGIC_P8I, version, width, height, P8I_SCALED_DEPTH)
    logical_size = struct.pack("<HH", logical_width, logical_height)
    return header + bytes(palette_bytes) + logical_size + packbits(indices)


def convert_lft(path: Path) -> tuple[int, int, int]:
    """Resize every embedded glyph LGX/P8I record in the font bank."""
    raw = path.read_bytes()
    if len(raw) < 8:
        raise ValueError("LFT file is shorter than its font metrics")
    # Legacy font header: int line-height, int space-width, then 255 size/blob records.
    out = bytearray(raw[:8])
    pos = 8
    total_in = len(raw)
    changed = 0
    for glyph in range(1, 256):
        if pos + 4 > len(raw):
            raise ValueError(f"glyph {glyph}: missing image size")
        size = I32.unpack_from(raw, pos)[0]
        pos += 4
        if size < 0 or pos + size > len(raw):
            raise ValueError(f"glyph {glyph}: invalid payload size {size}")
        blob = raw[pos:pos + size]
        pos += size
        if size:
            if blob[:3] not in (MAGIC_LGX, MAGIC_P8I):
                raise ValueError(f"glyph {glyph}: unsupported image magic {blob[:3]!r}")
            converted = convert_image(blob)
            if converted != blob:
                changed += 1
            blob = converted
        out.extend(I32.pack(len(blob)))
        out.extend(blob)
    if pos != len(raw):
        raise ValueError(f"unexpected {len(raw) - pos} trailing bytes in LFT bank")
    path.write_bytes(out)
    return changed, total_in, len(out)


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
        if blob[:3] in (MAGIC_LGX, MAGIC_P8I):
            new_blob = convert_image(blob)
            if new_blob != blob:
                converted += 1
        else:
            raise ValueError(f"image {image_no}: unknown payload magic {blob[:3]!r}")
        out.extend(struct.pack("<iii", xspot, yspot, len(new_blob)))
        out.extend(new_blob)
        total_out += 12 + len(new_blob)
    if pos != len(raw):
        raise ValueError(f"unexpected trailing bytes after {count} images: {len(raw)-pos}")
    path.write_bytes(out)
    return count, total_in, total_out


def normalize_runtime_manifests(output: Path, log=print) -> int:
    """Use the same forward-slash data/ prefix in Windows-created manifests."""
    psp_prefix = re.compile(rb"(?i)(?<![A-Za-z0-9_])data_psp[\\/]+")
    prefix = re.compile(rb"(?i)(?<![A-Za-z0-9_])data[\\/]+")
    changed = 0
    for path in sorted(output.rglob("*")):
        if path.is_file() and path.suffix.lower() in (".lst", ".mbk"):
            original = path.read_bytes()
            normalized = psp_prefix.sub(b"data/", original)
            normalized = prefix.sub(b"data/", normalized)
            if normalized != original:
                path.write_bytes(normalized)
                changed += 1
                log(f"Normalized runtime paths: {path.relative_to(output)}")
    return changed


def convert_folder(data_dir: Path, log=print):
    data_dir = data_dir.resolve()
    if not data_dir.is_dir():
        raise ValueError(f"Not a folder: {data_dir}")
    if data_dir.name.lower() == "data":
        raise ValueError(
            "Select a separate source assets folder (for example data_psp or data_original); "
            "the converter writes its output to a sibling data/ folder."
        )
    output = data_dir.parent / "data"
    if output.resolve() == data_dir:
        raise ValueError("Input and output folders must differ")
    if output.exists():
        shutil.rmtree(output)
    shutil.copytree(data_dir, output)
    normalized = normalize_runtime_manifests(output, log=log)
    log(f"Runtime paths: normalized {normalized} manifest(s) to use data/.")
    files = sorted(p for p in output.rglob("*") if p.is_file() and p.suffix.lower() == ".gfx")
    if not files:
        raise ValueError(f"No .gfx files found in {data_dir}")
    total_saved = 0; total_images = 0
    for index, path in enumerate(files, 1):
        count, old_size, new_size = convert_gfx(path)
        total_images += count
        total_saved += old_size - new_size
        log(f"[{index}/{len(files)}] {path.relative_to(output)}: {count} images, {old_size:,} -> {new_size:,} bytes")
    lft_files = sorted(p for p in output.rglob("*") if p.is_file() and p.suffix.lower() == ".lft")
    converted_glyphs = 0
    for index, path in enumerate(lft_files, 1):
        count, old_size, new_size = convert_lft(path)
        converted_glyphs += count
        total_saved += old_size - new_size
        log(f"[font {index}/{len(lft_files)}] {path.relative_to(output)}: {count} glyphs resized, {old_size:,} -> {new_size:,} bytes")
    log(f"Finished: {len(files)} GFX banks, {total_images} images, {len(lft_files)} font banks, {converted_glyphs} glyphs resized. File-size change: {-total_saved:+,} bytes.")
    log(f"Output: {output}")
    log("GFX images and embedded LFT glyphs resized to 9/16 dimensions; original logical dimensions/hotspots are preserved and pixels use <=256 indexed colors.")
    log("Runtime SDL blits scale the smaller source surfaces to the original logical dimensions, reducing decoded image RAM by about 68.4%.")
    return output


class ConverterApp:
    def __init__(self, root):
        self.root = root
        root.title("Blip & Blop — PSP data converter")
        root.geometry("700x470")
        root.minsize(580, 380)
        self.path = tk.StringVar()
        ttk.Label(root, text="Source asset folder (separate from data/ output)", font=("Segoe UI", 11, "bold")).pack(anchor="w", padx=12, pady=(12, 4))
        row = ttk.Frame(root); row.pack(fill="x", padx=12)
        self.entry = ttk.Entry(row, textvariable=self.path); self.entry.pack(side="left", fill="x", expand=True)
        ttk.Button(row, text="Browse…", command=self.browse).pack(side="left", padx=(8, 0))
        self.drop_label = ttk.Label(root, text="Drop the source asset folder here", relief="groove", anchor="center")
        self.drop_label.pack(fill="x", padx=12, pady=10, ipady=16)
        try:
            from tkinterdnd2 import DND_FILES, TkinterDnD
            self.drop_label.drop_target_register(DND_FILES)
            self.drop_label.dnd_bind("<<Drop>>", self.drop)
            self.entry.drop_target_register(DND_FILES)
            self.entry.dnd_bind("<<Drop>>", self.drop)
        except Exception:
            self.drop_label.configure(text="Drag-and-drop needs tkinterdnd2; Browse works without it.\nInstall: py -m pip install tkinterdnd2")
        ttk.Label(root, text="Creates/replaces sibling data/. GFX images are resized to 9/16; original files are not modified.").pack(anchor="w", padx=12)
        buttons = ttk.Frame(root); buttons.pack(fill="x", padx=12, pady=8)
        self.run_button = ttk.Button(buttons, text="Convert to data", command=self.start); self.run_button.pack(side="left")
        ttk.Button(buttons, text="Close", command=root.destroy).pack(side="right")
        self.logbox = tk.Text(root, height=14, wrap="word", state="disabled")
        self.logbox.pack(fill="both", expand=True, padx=12, pady=(0, 12))

    def browse(self):
        selected = filedialog.askdirectory(title="Select the source asset folder (not data/)")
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
            messagebox.showerror("Select source folder", "Choose or drop a source folder separate from the data/ output.")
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
