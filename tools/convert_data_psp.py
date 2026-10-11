#!/usr/bin/env python3
"""Convert Blip & Blop assets to PSP-1000-friendly formats.

Usage: py convert_data_psp.py [path-to-data-folder]
The output is a sibling folder named data_psp. Graphics become indexed 8-bit
P8I assets (same dimensions/hot spots); WAV sounds inside .sfx banks become
mono 16-bit PCM at up to 22050 Hz. Other files are copied unchanged.

Optional drag/drop GUI dependency: py -m pip install tkinterdnd2
"""
from __future__ import annotations
import collections
import io
import os
from array import array
from pathlib import Path
import shutil
import struct
import sys
import wave
import threading
import traceback
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

MAGIC_LGX = b"LGX"
MAGIC_P8I = b"P8I"
HEADER = struct.Struct("<3sBHHH")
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
    width, height, version, colors, key = decode_lgx(blob)
    palette, mapping = median_cut_palette(colors, key)
    indices = bytes(mapping[c] for c in colors)
    palette_bytes = bytearray()
    for i in range(256):
        r, g, b = palette[i] if i < len(palette) else (0, 0, 0)
        palette_bytes.extend((r, g, b))
    header = HEADER.pack(MAGIC_P8I, version, width, height, 8)
    return header + bytes(palette_bytes) + packbits(indices)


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



def convert_wav_to_psp_pcm(blob: bytes) -> bytes:
    """Convert one embedded PCM WAV to mono 16-bit PCM, <= 22050 Hz.

    The runtime's PSP mixer is configured for 22050 Hz stereo, so Mix_Chunk
    memory is half that of the former 44100 Hz stereo output even though the
    final playback buffer is stereo. Mono lower-rate source WAVs also shrink
    the .sfx bank and the temporary memory used while loading each sample.
    """
    try:
        with wave.open(io.BytesIO(blob), "rb") as src:
            channels = src.getnchannels()
            sampwidth = src.getsampwidth()
            rate = src.getframerate()
            frames = src.getnframes()
            comptype = src.getcomptype()
            if comptype != "NONE":
                raise ValueError(f"compressed WAV type {comptype!r} is not supported")
            if not (1 <= channels <= 8) or sampwidth not in (1, 2, 3, 4) or rate <= 0:
                raise ValueError(f"unsupported WAV params channels={channels} width={sampwidth} rate={rate}")
            raw = src.readframes(frames)
    except (wave.Error, EOFError) as exc:
        raise ValueError(f"could not decode embedded WAV (only PCM WAV is supported): {exc}") from exc

    frame_bytes = channels * sampwidth
    if len(raw) != frames * frame_bytes:
        raise ValueError("embedded WAV data is truncated")

    # Do nothing to already compatible assets so repeated conversion is stable.
    target_rate = min(rate, 22050)
    if channels == 1 and sampwidth == 2 and rate <= 22050:
        return blob

    mono = array("h")
    offset = 0
    for _ in range(frames):
        total = 0
        for _ch in range(channels):
            chunk = raw[offset:offset + sampwidth]
            offset += sampwidth
            if sampwidth == 1:        # WAV 8-bit PCM is unsigned.
                sample = (chunk[0] - 128) << 8
            elif sampwidth == 2:
                sample = int.from_bytes(chunk, "little", signed=True)
            elif sampwidth == 3:
                value = int.from_bytes(chunk, "little", signed=False)
                if value & 0x800000:
                    value -= 1 << 24
                sample = value >> 8
            else:
                sample = int.from_bytes(chunk, "little", signed=True) >> 16
            total += sample
        mono.append(max(-32768, min(32767, int(total / channels))))

    if rate > target_rate and mono:
        # Box-filter resampling: average the source samples that overlap each
        # output interval. This low-pass approximation avoids harsh 2:1 skipping.
        output_frames = (len(mono) * target_rate + rate // 2) // rate
        reduced = array("h")
        step = float(rate) / float(target_rate)
        for out_index in range(output_frames):
            begin = out_index * step
            end = min(len(mono), (out_index + 1) * step)
            pos = begin
            weighted = 0.0
            while pos < end:
                source_index = int(pos)
                boundary = min(end, source_index + 1.0)
                weighted += mono[source_index] * (boundary - pos)
                pos = boundary
            reduced.append(max(-32768, min(32767, int(round(weighted / max(end - begin, 1e-9))))))
        mono = reduced

    if sys.byteorder != "little":
        mono.byteswap()
    output = io.BytesIO()
    with wave.open(output, "wb") as dst:
        dst.setnchannels(1)
        dst.setsampwidth(2)
        dst.setframerate(target_rate)
        dst.writeframes(mono.tobytes())
    return output.getvalue()


def convert_sfx_bank(path: Path) -> tuple[int, int, int, int]:
    """Convert every embedded WAV in the game's count + (buffers,size,data) bank."""
    raw = path.read_bytes()
    if len(raw) < 4:
        raise ValueError("SFX bank is shorter than its sound count")
    count = I32.unpack_from(raw)[0]
    if count < 0 or count > 10000:
        raise ValueError(f"invalid SFX count {count}")
    pos = 4
    out = bytearray(I32.pack(count))
    before = len(raw)
    converted = 0
    for index in range(count):
        if pos + 8 > len(raw):
            raise ValueError(f"sound {index}: truncated SFX entry header")
        buffer_count, size = struct.unpack_from("<ii", raw, pos)
        pos += 8
        if size <= 0 or pos + size > len(raw):
            raise ValueError(f"sound {index}: invalid embedded WAV size {size}")
        original = raw[pos:pos + size]
        pos += size
        replacement = convert_wav_to_psp_pcm(original)
        if replacement != original:
            converted += 1
        out.extend(struct.pack("<ii", buffer_count, len(replacement)))
        out.extend(replacement)
    if pos != len(raw):
        raise ValueError(f"unexpected trailing bytes after {count} sounds: {len(raw)-pos}")
    path.write_bytes(out)
    return count, converted, before, len(out)

def convert_folder(data_dir: Path, log=print):
    data_dir = data_dir.resolve()
    if not data_dir.is_dir():
        raise ValueError(f"Not a folder: {data_dir}")
    if data_dir.name.lower() == "data_psp":
        raise ValueError("Select the original data folder, not data_psp")
    output = data_dir.parent / "data_psp"
    if output == data_dir:
        raise ValueError("Input and output folders must differ")
    if output.exists():
        shutil.rmtree(output)
    shutil.copytree(data_dir, output)
    gfx_files = sorted(p for p in output.rglob("*") if p.is_file() and p.suffix.lower() == ".gfx")
    sfx_files = sorted(p for p in output.rglob("*") if p.is_file() and p.suffix.lower() == ".sfx")
    if not gfx_files and not sfx_files:
        raise ValueError(f"No .gfx or .sfx banks found in {data_dir}")
    total_saved = 0; total_images = 0
    for index, path in enumerate(gfx_files, 1):
        count, old_size, new_size = convert_gfx(path)
        total_images += count
        total_saved += old_size - new_size
        log(f"[GFX {index}/{len(gfx_files)}] {path.relative_to(output)}: {count} images, {old_size:,} -> {new_size:,} bytes")
    total_sounds = 0; audio_saved = 0
    for index, path in enumerate(sfx_files, 1):
        count, converted_count, old_size, new_size = convert_sfx_bank(path)
        total_sounds += count
        audio_saved += old_size - new_size
        log(f"[SFX {index}/{len(sfx_files)}] {path.relative_to(output)}: {count} sounds ({converted_count} converted), {old_size:,} -> {new_size:,} bytes")
    log(f"Finished: {len(gfx_files)} graphics banks / {total_images} images; {len(sfx_files)} sound banks / {total_sounds} sounds.")
    log(f"File-size change: graphics {total_saved:+,} bytes; SFX {audio_saved:+,} bytes.")
    log(f"Output: {output}")
    log("Graphics dimensions/hotspots are unchanged (colors quantized). Audio effects are mono 16-bit PCM, at no more than 22050 Hz; music files are unchanged and remain streamed.")
    return output


class ConverterApp:
    def __init__(self, root):
        self.root = root
        root.title("Blip & Blop — PSP graphics/audio converter")
        root.geometry("700x470")
        root.minsize(580, 380)
        self.path = tk.StringVar()
        ttk.Label(root, text="Original data folder", font=("Segoe UI", 11, "bold")).pack(anchor="w", padx=12, pady=(12, 4))
        row = ttk.Frame(root); row.pack(fill="x", padx=12)
        self.entry = ttk.Entry(row, textvariable=self.path); self.entry.pack(side="left", fill="x", expand=True)
        ttk.Button(row, text="Browse…", command=self.browse).pack(side="left", padx=(8, 0))
        self.drop_label = ttk.Label(root, text="Drop the original data folder here", relief="groove", anchor="center")
        self.drop_label.pack(fill="x", padx=12, pady=10, ipady=16)
        try:
            from tkinterdnd2 import DND_FILES, TkinterDnD
            self.drop_label.drop_target_register(DND_FILES)
            self.drop_label.dnd_bind("<<Drop>>", self.drop)
            self.entry.drop_target_register(DND_FILES)
            self.entry.dnd_bind("<<Drop>>", self.drop)
        except Exception:
            self.drop_label.configure(text="Drag-and-drop needs tkinterdnd2; Browse works without it.\nInstall: py -m pip install tkinterdnd2")
        ttk.Label(root, text="Creates a sibling data_psp folder with indexed graphics and smaller SFX WAVs. Originals are untouched.").pack(anchor="w", padx=12)
        buttons = ttk.Frame(root); buttons.pack(fill="x", padx=12, pady=8)
        self.run_button = ttk.Button(buttons, text="Convert to data_psp", command=self.start); self.run_button.pack(side="left")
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
        output = source.resolve().parent / "data_psp"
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
