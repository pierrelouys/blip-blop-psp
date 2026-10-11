#!/usr/bin/env python3
"""Convert Blip & Blop .gfx banks and compatible .sfx entries for PSP-1000.
Graphics use indexed P8I; eligible PCM WAV effects use IMA ADPCM WAV.

Usage: py convert_data_psp.py [path-to-data-folder]
The output is a sibling folder named data_psp. Image dimensions and hot spots
are preserved. Each image is quantized to at most 256 colors (including the
source format's transparency-key color), so color quality may change slightly.
No images are resized. Other files are copied unchanged for a complete mirror.

Optional drag/drop GUI dependency: py -m pip install tkinterdnd2
"""
from __future__ import annotations
import collections
import io
import os
from pathlib import Path
import shutil
import struct
import sys
import threading
import traceback
import wave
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



# Standard IMA ADPCM WAV (WAVE_FORMAT_IMA_ADPCM = 0x0011). SDL's WAV loader
# decodes it to the mixer format when loading a sound chunk. This saves asset
# storage/load-time memory; the PSP mixer rate below is what reduces persistent
# decoded Mix_Chunk memory.
IMA_STEP_TABLE = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
    1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767,
]
IMA_INDEX_TABLE = [-1, -1, -1, -1, 2, 4, 6, 8]


def _decode_pcm_wav_mono_22050(blob: bytes) -> tuple[list[int], int]:
    """Read integer PCM WAV, downmix to mono and resample down to <=22050 Hz."""
    with wave.open(io.BytesIO(blob), "rb") as wav:
        if wav.getcomptype() != "NONE":
            raise ValueError(f"WAV compression is {wav.getcomptype()}, not PCM")
        channels = wav.getnchannels()
        width = wav.getsampwidth()
        rate = wav.getframerate()
        frame_count = wav.getnframes()
        if channels < 1 or channels > 8 or width not in (1, 2, 3, 4) or rate < 4000:
            raise ValueError(f"unsupported PCM WAV parameters: channels={channels}, width={width}, rate={rate}")
        raw = wav.readframes(frame_count)

    frame_bytes = channels * width
    frame_count = len(raw) // frame_bytes
    mono: list[int] = []
    for frame in range(frame_count):
        base = frame * frame_bytes
        total = 0
        for channel in range(channels):
            off = base + channel * width
            chunk = raw[off:off + width]
            if width == 1:
                sample = (chunk[0] - 128) << 8
            else:
                sample = int.from_bytes(chunk, "little", signed=True)
                if width == 3:
                    sample >>= 8
                elif width == 4:
                    sample >>= 16
            total += sample
        mono.append(max(-32768, min(32767, total // channels)))

    if rate > 22050 and mono:
        # Box-filter each source interval. This avoids the harsh aliasing that
        # plain sample dropping would introduce for high-frequency effects.
        out_count = max(1, (len(mono) * 22050) // rate)
        resampled = []
        for out_i in range(out_count):
            left = out_i * rate / 22050.0
            right = (out_i + 1) * rate / 22050.0
            first = int(left)
            last = min(len(mono), int(right + 0.999999))
            acc = 0.0
            weight_sum = 0.0
            for src_i in range(first, last):
                weight = max(0.0, min(right, src_i + 1.0) - max(left, float(src_i)))
                acc += mono[src_i] * weight
                weight_sum += weight
            resampled.append(int(acc / weight_sum) if weight_sum else mono[min(first, len(mono)-1)])
        mono = resampled
        rate = 22050
    return mono, min(rate, 22050)


def _ima_encode_nibble(sample: int, predictor: int, index: int) -> tuple[int, int, int]:
    step = IMA_STEP_TABLE[index]
    diff = sample - predictor
    code = 0
    if diff < 0:
        code = 8
        diff = -diff
    delta = step >> 3
    if diff >= step:
        code |= 4; diff -= step; delta += step
    if diff >= (step >> 1):
        code |= 2; diff -= step >> 1; delta += step >> 1
    if diff >= (step >> 2):
        code |= 1; delta += step >> 2
    predictor += -delta if (code & 8) else delta
    predictor = max(-32768, min(32767, predictor))
    index += IMA_INDEX_TABLE[code & 7]
    index = max(0, min(88, index))
    return code, predictor, index


def _encode_ima_adpcm_wav(samples: list[int], rate: int, block_align: int = 256) -> bytes:
    if not samples:
        raise ValueError("empty WAV")
    samples_per_block = 1 + (block_align - 4) * 2
    blocks = bytearray()
    for base in range(0, len(samples), samples_per_block):
        values = samples[base:base + samples_per_block]
        predictor = values[0]
        index = 0
        block = bytearray(struct.pack("<hBB", predictor, index, 0))
        for i in range(1, len(values), 2):
            lo, predictor, index = _ima_encode_nibble(values[i], predictor, index)
            if i + 1 < len(values):
                hi, predictor, index = _ima_encode_nibble(values[i + 1], predictor, index)
            else:
                hi = 0
            block.append((hi << 4) | lo)
        if len(block) > block_align:
            raise ValueError("IMA ADPCM block encoder overflow")
        block.extend(b"\x00" * (block_align - len(block)))
        blocks.extend(block)

    avg_bytes = max(1, rate * block_align // samples_per_block)
    # WAVEFORMATEX + IMA ADPCM extension: wSamplesPerBlock.
    fmt_data = struct.pack("<HHIIHHHH", 0x0011, 1, rate, avg_bytes,
                           block_align, 4, 2, samples_per_block)
    chunks = (
        b"fmt " + struct.pack("<I", len(fmt_data)) + fmt_data +
        b"fact" + struct.pack("<II", 4, len(samples)) +
        b"data" + struct.pack("<I", len(blocks)) + bytes(blocks)
    )
    body = b"WAVE" + chunks
    return b"RIFF" + struct.pack("<I", len(body)) + body


def _convert_sound_payload_to_ima(payload: bytes) -> bytes | None:
    if len(payload) < 12 or payload[:4] != b"RIFF" or payload[8:12] != b"WAVE":
        return None
    try:
        samples, rate = _decode_pcm_wav_mono_22050(payload)
        converted = _encode_ima_adpcm_wav(samples, rate)
    except (wave.Error, EOFError, ValueError, struct.error, OverflowError):
        return None
    # Keep the original if ADPCM framing/padding would make a tiny sound larger.
    return converted if len(converted) < len(payload) else None


def convert_sfx(path: Path) -> tuple[int, int, int, int]:
    """Convert supported WAV entries in the legacy count/(n_buff,size,payload) bank."""
    raw = path.read_bytes()
    if len(raw) < 4:
        raise ValueError("SFX bank is shorter than its count")
    count = I32.unpack_from(raw, 0)[0]
    if count < 0 or count > 4096:
        raise ValueError(f"invalid SFX count {count}")
    pos = 4
    out = bytearray(I32.pack(count))
    converted_count = 0
    for sound_no in range(count):
        if pos + 8 > len(raw):
            raise ValueError(f"sound {sound_no}: truncated bank header")
        n_buff, size = struct.unpack_from("<ii", raw, pos)
        pos += 8
        if size < 0 or pos + size > len(raw):
            raise ValueError(f"sound {sound_no}: invalid payload size {size}")
        payload = raw[pos:pos + size]
        pos += size
        compressed = _convert_sound_payload_to_ima(payload)
        if compressed is not None:
            payload = compressed
            converted_count += 1
        out.extend(struct.pack("<ii", n_buff, len(payload)))
        out.extend(payload)
    if pos != len(raw):
        raise ValueError(f"unexpected trailing bytes after {count} sounds: {len(raw)-pos}")
    new_raw = bytes(out)
    if converted_count:
        path.write_bytes(new_raw)
    return count, len(raw), len(new_raw), converted_count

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
    files = sorted(p for p in output.rglob("*") if p.is_file() and p.suffix.lower() == ".gfx")
    sfx_files = sorted(p for p in output.rglob("*") if p.is_file() and p.suffix.lower() == ".sfx")
    if not files:
        raise ValueError(f"No .gfx files found in {data_dir}")
    total_saved = 0; total_images = 0
    for index, path in enumerate(files, 1):
        count, old_size, new_size = convert_gfx(path)
        total_images += count
        total_saved += old_size - new_size
        log(f"[GFX {index}/{len(files)}] {path.relative_to(output)}: {count} images, {old_size:,} -> {new_size:,} bytes")
    total_sfx_saved = 0; total_sounds = 0; total_sfx_converted = 0
    for index, path in enumerate(sfx_files, 1):
        try:
            count, old_size, new_size, converted_count = convert_sfx(path)
        except Exception as exc:
            log(f"[SFX {index}/{len(sfx_files)}] {path.relative_to(output)}: left unchanged ({exc})")
            continue
        total_sounds += count
        total_sfx_converted += converted_count
        total_sfx_saved += old_size - new_size
        log(f"[SFX {index}/{len(sfx_files)}] {path.relative_to(output)}: {count} sounds ({converted_count} IMA ADPCM), {old_size:,} -> {new_size:,} bytes")
    log(f"Finished: {len(files)} graphics banks / {total_images} images; {len(sfx_files)} sound banks / {total_sounds} sounds; {total_sfx_converted} sound entries compressed to IMA ADPCM.")
    log(f"File-size change: graphics {-total_saved:+,} bytes; SFX {-total_sfx_saved:+,} bytes (negative means smaller output).")
    log(f"Output: {output}")
    log("Graphics dimensions and hotspots are unchanged. Sound conversion only touches PCM WAV entries when IMA ADPCM is smaller; unsupported and already-compressed sounds are preserved.")
    return output


class ConverterApp:
    def __init__(self, root):
        self.root = root
        root.title("Blip & Blop — PSP data converter")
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
        ttk.Label(root, text="Creates a sibling data_psp folder. Original files are not modified.").pack(anchor="w", padx=12)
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
