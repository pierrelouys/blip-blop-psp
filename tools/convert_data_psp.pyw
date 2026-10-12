#!/usr/bin/env python3
"""Prepare graphics and music assets for the PSP-1000 low-memory build.

GUI:  py convert_data_psp.pyw [path-to-original-data-folder]
CLI:  py convert_data_psp.pyw --cli path-to-original-data-folder

Medium LGX images are quantized to P8I; tiny and full-screen images stay
native to balance decoded RAM, frame time, and image quality. MP3 tracks stored
as .zik are re-encoded to 22.05
kHz stereo (FFmpeg required) to match the PSP mixer while retaining its lower
PCM-buffer memory use. The source folder is never modified.

Optional drag/drop GUI dependency: py -m pip install tkinterdnd2
"""
from __future__ import annotations
import argparse
import collections
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import traceback
import tkinter as tk
from typing import Optional
from tkinter import filedialog, messagebox, ttk

MAGIC_LGX = b"LGX"
MAGIC_P8I = b"P8I"
HEADER = struct.Struct("<3sBHHH")
I32 = struct.Struct("<i")
# Every indexed surface carries a 256-colour SDL palette and a cached 565
# blit table. Avoid converting tiny images where that metadata costs more RAM
# than the one-byte-per-pixel saving. Keep very large images native so a huge
# scenic blit does not become the frame-time bottleneck.
MIN_INDEXED_IMAGE_PIXELS = 2048
MAX_INDEXED_IMAGE_PIXELS = 480 * 272  # PSP display area; keep full-screen images native
PSP_AUDIO_RATE = 22050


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
        # Model the PSP decoder's RGB555 -> RGB565 expansion exactly. In
        # particular, green is first expanded from 5 to 6 bits with integer
        # truncation; using direct RGB555-to-RGB888 scaling changes colors.
        colors = [(((v >> 10) & 31) * 255 // 31,
                   (((v >> 5) & 31) * 63 // 31) * 255 // 63,
                   (v & 31) * 255 // 31) for v in values]
        key = (30 * 255 // 31, (25 * 63 // 31) * 255 // 63,
               18 * 255 // 31)  # RGB565 output of the RGB555 transparency key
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


def convert_gfx(path: Path) -> tuple[int, int, int, int, int]:
    raw = path.read_bytes()
    if len(raw) < 4:
        raise ValueError("GFX file is shorter than its image count")
    count = I32.unpack_from(raw, 0)[0]
    if count < 0 or count > 4096:
        raise ValueError(f"invalid GFX image count {count}")
    pos = 4
    out = bytearray(I32.pack(count))
    total_in = len(raw); total_out = 4; converted = 0; kept_native = 0
    for image_no in range(count):
        if pos + 12 > len(raw):
            raise ValueError(f"image {image_no}: truncated record header")
        xspot, yspot, size = struct.unpack_from("<iii", raw, pos); pos += 12
        if size < HEADER.size or pos + size > len(raw):
            raise ValueError(f"image {image_no}: invalid payload size {size}")
        blob = raw[pos:pos + size]; pos += size
        if blob[:3] == MAGIC_LGX:
            if len(blob) >= HEADER.size:
                magic, version, width, height, depth = HEADER.unpack_from(blob)
            else:
                raise ValueError(f"image {image_no}: truncated LGX header")
            pixels = width * height
            if magic != MAGIC_LGX or version not in (0, 1) or depth != 16 or not width or not height:
                raise ValueError(f"image {image_no}: invalid LGX header")
            if version == 0 and len(blob) < HEADER.size + pixels * 2:
                raise ValueError(f"image {image_no}: truncated LGX v0 pixels")
            if version == 1 and (len(blob) - HEADER.size) % 2:
                raise ValueError(f"image {image_no}: invalid LGX v1 payload length")
            if pixels < MIN_INDEXED_IMAGE_PIXELS:
                # For tiny images, the SDL palette and cached blitter table
                # would outweigh the saved pixel-buffer bytes.
                new_blob = blob
                kept_native += 1
            elif pixels >= MAX_INDEXED_IMAGE_PIXELS:
                # Full-screen scenery/splash surfaces are commonly blitted on
                # every frame. Keep images at least as large as the PSP display
                # native, avoiding quantization and a large indexed blit.
                new_blob = blob
                kept_native += 1
            else:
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
    return count, total_in, total_out, converted, kept_native


def _mp3_frame_length(data: bytes, offset: int) -> int:
    if offset < 0 or offset + 4 > len(data):
        return 0
    header = int.from_bytes(data[offset:offset + 4], "big")
    if (header & 0xFFE00000) != 0xFFE00000:
        return 0
    version = (header >> 19) & 0x3
    layer = (header >> 17) & 0x3
    bitrate_index = (header >> 12) & 0xF
    sample_index = (header >> 10) & 0x3
    padding = (header >> 9) & 0x1
    if version == 1 or layer != 1 or bitrate_index in (0, 15) or sample_index == 3:
        return 0
    mpeg1 = (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0)
    mpeg2 = (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0)
    sample_rate = (44100, 48000, 32000)[sample_index]
    if version == 2:
        sample_rate //= 2
    elif version == 0:
        sample_rate //= 4
    bitrate = (mpeg1 if version == 3 else mpeg2)[bitrate_index] * 1000
    coefficient = 144 if version == 3 else 72
    frame_length = coefficient * bitrate // sample_rate + padding
    return frame_length if frame_length >= 4 else 0


def _find_mp3_frame_offset(data: bytes, search_bytes: int = 64 * 1024) -> Optional[int]:
    limit = min(len(data), search_bytes)
    probe = data[:limit]
    for offset in range(max(0, limit - 4)):
        frame_length = _mp3_frame_length(probe, offset)
        if not frame_length or offset + frame_length + 4 > limit:
            continue
        if _mp3_frame_length(probe, offset + frame_length):
            return offset
    return None


def _looks_like_mp3_zik(path: Path) -> bool:
    with path.open("rb") as stream:
        prefix = stream.read(64 * 1024)
    return prefix.startswith(b"ID3") or _find_mp3_frame_offset(prefix) is not None


def _normalise_zik_mp3(source: Path, target: Path, audio_rate: int, log=print,
                       ffmpeg_path: Optional[str] = None) -> bool:
    """Re-encode legacy .zik MP3 streams for the PSP mixer; return True if MP3."""
    data = source.read_bytes()
    if data.startswith(b"ID3"):
        offset = 0
    else:
        found = _find_mp3_frame_offset(data)
        if found is None:
            return False  # e.g. a tracker module stored under a .zik extension
        offset = found

    ffmpeg = ffmpeg_path or shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError(
            f"MP3 asset found but ffmpeg is not installed: {source}. "
            "Install FFmpeg and ensure ffmpeg.exe is on PATH; the PSP converter "
            f"re-encodes MP3 .zik tracks to {audio_rate} Hz for the low-memory mixer."
        )

    with tempfile.TemporaryDirectory(prefix="bb_psp_audio_") as temp_dir:
        temp = Path(temp_dir)
        input_path = source if offset == 0 else temp / "input.mp3"
        if offset != 0:
            input_path.write_bytes(data[offset:])  # strip the legacy zero-filled frame prefix
        output_path = temp / "normalised.mp3"
        command = [
            ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error", "-y",
            "-f", "mp3", "-i", str(input_path), "-map", "0:a:0", "-vn",
            "-ar", str(audio_rate), "-ac", "2", "-c:a", "libmp3lame",
            "-b:a", "96k", "-map_metadata", "-1", "-write_xing", "0",
            "-id3v2_version", "0", "-f", "mp3", str(output_path),
        ]
        try:
            result = subprocess.run(command, check=False, capture_output=True, text=True)
        except OSError as exc:
            raise RuntimeError(f"Could not run FFmpeg for {source}: {exc}") from exc
        if result.returncode != 0 or not output_path.is_file() or output_path.stat().st_size == 0:
            detail = (result.stderr or "no FFmpeg diagnostic").strip()
            raise RuntimeError(f"FFmpeg failed converting {source}: {detail}")
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(output_path, target)
    log(f"  audio {source.name}: MP3 normalised to {audio_rate} Hz stereo")
    return True


def convert_folder(data_dir: Path, log=print, audio_rate: int = PSP_AUDIO_RATE,
                   ffmpeg_path: Optional[str] = None):
    data_dir = data_dir.resolve()
    if not data_dir.is_dir():
        raise ValueError(f"Not a folder: {data_dir}")
    if data_dir.name.lower() == "data_psp":
        raise ValueError("Select the original data folder, not data_psp")
    output = data_dir.parent / "data_psp"
    if output == data_dir:
        raise ValueError("Input and output folders must differ")

    source_gfx = sorted(p for p in data_dir.rglob("*") if p.is_file() and p.suffix.lower() == ".gfx")
    if not source_gfx:
        raise ValueError(f"No .gfx files found in {data_dir}")
    source_tracks = sorted(p for p in data_dir.rglob("*") if p.is_file() and p.suffix.lower() == ".zik")
    mp3_tracks = []
    if audio_rate > 0:
        mp3_tracks = [path for path in source_tracks if _looks_like_mp3_zik(path)]
        resolved_ffmpeg = ffmpeg_path or shutil.which("ffmpeg")
        if mp3_tracks and not resolved_ffmpeg:
            raise RuntimeError(
                "MP3 .zik music was found, but FFmpeg is not on PATH. Install FFmpeg "
                "before running the converter; the existing data_psp folder has not been changed."
            )
    else:
        resolved_ffmpeg = ffmpeg_path

    # Build beside the destination and swap into place only after every bank
    # and audio track converts successfully. A malformed asset must not erase a
    # previously working data_psp tree.
    output.parent.mkdir(parents=True, exist_ok=True)
    staging_root = Path(tempfile.mkdtemp(prefix=".data_psp_stage_", dir=str(output.parent)))
    staged_output = staging_root / "data_psp"
    backup_output = staging_root / "previous_data_psp"
    had_previous_output = output.exists()
    try:
        shutil.copytree(data_dir, staged_output)
        files = sorted(p for p in staged_output.rglob("*") if p.is_file() and p.suffix.lower() == ".gfx")
        total_saved = 0; total_images = 0; total_converted = 0; total_native = 0
        for index, path in enumerate(files, 1):
            count, old_size, new_size, converted, native = convert_gfx(path)
            total_images += count
            total_converted += converted
            total_native += native
            total_saved += old_size - new_size
            log(f"[{index}/{len(files)}] {path.relative_to(staged_output)}: {count} images; "
                f"{converted} indexed, {native} native, {old_size:,} -> {new_size:,} bytes")

        audio_converted = 0
        for source in mp3_tracks:
            target = staged_output / source.relative_to(data_dir)
            if _normalise_zik_mp3(source, target, audio_rate, log, resolved_ffmpeg):
                audio_converted += 1

        if had_previous_output:
            output.rename(backup_output)
        try:
            staged_output.rename(output)
        except Exception:
            if had_previous_output and backup_output.exists() and not output.exists():
                backup_output.rename(output)
            raise

        log(f"Finished: {len(files)} banks, {total_images} images "
            f"({total_converted} indexed, {total_native} native). "
            f"File-size change: {-total_saved:+,} bytes; {audio_converted} MP3 tracks converted.")
        log(f"Output: {output}")
        log("Medium images use indexed P8I; tiny and large images remain native LGX to balance RAM and frame time.")
        if audio_rate > 0:
            log(f"MP3 .zik music is encoded at {audio_rate} Hz stereo for the PSP mixer; other files are copied unchanged.")
        return output
    finally:
        shutil.rmtree(staging_root, ignore_errors=True)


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
        ttk.Label(root, text="Creates data_psp with indexed medium images and 22.05 kHz MP3 music. Original data is untouched.").pack(anchor="w", padx=12)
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
    # A headless path is useful for repeatable builds/CI; the existing one-arg
    # invocation still opens the drag-and-drop GUI with that folder preselected.
    if len(sys.argv) >= 2 and sys.argv[1] == "--cli":
        parser = argparse.ArgumentParser(description="Convert Blip & Blop assets for PSP-1000")
        parser.add_argument("--cli", dest="data_dir", required=True, help="original data folder")
        parser.add_argument("--audio-rate", type=int, default=PSP_AUDIO_RATE,
                            help="target MP3 .zik sample rate; use 0 to skip audio conversion")
        parser.add_argument("--ffmpeg", default=None, help="path to ffmpeg executable (default: PATH)")
        args = parser.parse_args()
        convert_folder(Path(args.data_dir), audio_rate=args.audio_rate, ffmpeg_path=args.ffmpeg)
        return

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
