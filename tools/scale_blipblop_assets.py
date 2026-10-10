#!/usr/bin/env python3
"""Scale Blip'n Blop image assets for PSP while preserving aspect and transparency.

Supports the game's custom .gfx banks, .fnt bitmap-font banks, standalone .lgx
images, and common raster images. All images use ONE global scale factor, so
sprite/frame proportions stay consistent; no image is stretched independently.

Requires Pillow: py -m pip install Pillow
Example (Windows 10):
  py scale_blipblop_assets.py "C:\\BlipBlop\\data" "C:\\BlipBlop\\data_psp"

Default scale matches this PSP port's centered 360x270 4:3 viewport on the
480x272 display: 360/640 = 270/480 = 0.5625. The result is letterboxed,
not stretched, and logical placement/hotspots are preserved in .bbscale files.
"""
from __future__ import annotations

import argparse
import math
import shutil
import struct
import sys
from pathlib import Path
from typing import Iterable, List, Tuple

try:
    from PIL import Image, ImageOps
except ImportError:
    print("ERROR: Pillow is required. Install it with: py -m pip install Pillow", file=sys.stderr)
    raise SystemExit(2)

LGX_HEADER = struct.Struct("<3sBHHH")  # 10 bytes: magic, version, width, height, depth
I32 = struct.Struct("<i")
GFX_RECORD = struct.Struct("<iii")  # hotspot x, hotspot y, LGX blob byte size
RASTER_EXTS = {".png", ".bmp", ".jpg", ".jpeg", ".tga", ".webp"}
LGX_EXTS = {".lgx"}

# Sidecars preserve exact pre-scale dimensions/hotspots. Rounded image dimensions
# alone cannot always be inverted for tiny sprites or bitmap-font glyphs.
def write_scale_sidecar(path_out: Path, magic: bytes, payload: bytes) -> None:
    if len(magic) != 4:
        raise ValueError("scale sidecar magic must be four bytes")
    sidecar = path_out.with_name(path_out.name + ".bbscale")
    sidecar.parent.mkdir(parents=True, exist_ok=True)
    sidecar.write_bytes(magic + payload)

# The game sets these chroma keys according to LGX version in PictureBank.
KEY_V0 = (246, 210, 148)  # RGB565 assets
KEY_V1 = (246, 205, 148)  # RGB555 assets


def scaled_dim(value: int, scale: float) -> int:
    return max(1, int(math.floor(value * scale + 0.5)))


def quantize_channel(v: int, bits: int) -> int:
    # Round to nearest rather than truncating to reduce colour bias after resizing.
    return max(0, min((1 << bits) - 1, int(v * ((1 << bits) - 1) / 255.0 + 0.5)))


def expand_channel(v: int, bits: int) -> int:
    top = (1 << bits) - 1
    return (v * 255 + top // 2) // top


def pack_rgb(rgb: Tuple[int, int, int], version: int) -> int:
    r, g, b = rgb
    if version == 0:
        return (quantize_channel(r, 5) << 11) | (quantize_channel(g, 6) << 5) | quantize_channel(b, 5)
    return (quantize_channel(r, 5) << 10) | (quantize_channel(g, 5) << 5) | quantize_channel(b, 5)


def unpack_rgb(pixel: int, version: int) -> Tuple[int, int, int]:
    if version == 0:
        return (expand_channel((pixel >> 11) & 31, 5),
                expand_channel((pixel >> 5) & 63, 6),
                expand_channel(pixel & 31, 5))
    return (expand_channel((pixel >> 10) & 31, 5),
            expand_channel((pixel >> 5) & 31, 5),
            expand_channel(pixel & 31, 5))


def decode_lgx(blob: bytes) -> Tuple[int, int, int, List[int]]:
    if len(blob) < LGX_HEADER.size:
        raise ValueError("LGX header truncated")
    magic, version, width, height, depth = LGX_HEADER.unpack_from(blob)
    if magic != b"LGX":
        raise ValueError(f"invalid LGX magic {magic!r}")
    if version not in (0, 1) or depth != 16 or width == 0 or height == 0:
        raise ValueError(f"unsupported LGX header version={version} size={width}x{height} depth={depth}")
    count = width * height
    payload = memoryview(blob)[LGX_HEADER.size:]
    if version == 0:
        required = count * 2
        if len(payload) < required:
            raise ValueError(f"LGX v0 truncated: needs {required} payload bytes, has {len(payload)}")
        pixels = list(struct.unpack_from("<" + "H" * count, payload, 0))
        return width, height, version, pixels

    if len(payload) % 2:
        payload = payload[:-1]
    words = struct.unpack("<" + "H" * (len(payload) // 2), payload)
    pixels: List[int] = []
    pos = 0
    while len(pixels) < count:
        if pos >= len(words):
            raise ValueError(f"LGX v1 RLE truncated after {len(pixels)}/{count} pixels")
        token = words[pos]
        pos += 1
        if token & 0x8000:
            if pos >= len(words):
                raise ValueError("LGX v1 RLE missing run colour")
            run = token & 0x7FFF
            colour = words[pos]
            pos += 1
            if run < 1 or len(pixels) + run > count:
                raise ValueError(f"LGX v1 invalid run {run} at pixel {len(pixels)} of {count}")
            pixels.extend([colour] * run)
        else:
            pixels.append(token)
    return width, height, version, pixels


def encode_lgx(width: int, height: int, version: int, pixels: Iterable[int]) -> bytes:
    pix = list(pixels)
    if len(pix) != width * height:
        raise ValueError("internal error: pixel count mismatch")
    header = LGX_HEADER.pack(b"LGX", version, width, height, 16)
    if version == 0:
        return header + struct.pack("<" + "H" * len(pix), *pix)

    # Version 1 RLE: high bit set means (run length, following colour word).
    words: List[int] = []
    i = 0
    n = len(pix)
    while i < n:
        j = i + 1
        while j < n and pix[j] == pix[i] and j - i < 0x7FFF:
            j += 1
        run = j - i
        if run >= 2:
            words.append(0x8000 | run)
            words.append(pix[i] & 0x7FFF)
            i = j
        else:
            words.append(pix[i] & 0x7FFF)
            i += 1
    return header + struct.pack("<" + "H" * len(words), *words)


def is_key_pixel(pixel: int, version: int, key: Tuple[int, int, int]) -> bool:
    # Match the original packed key and common quantization variants exactly.
    candidates = {pack_rgb(key, version)}
    if version == 0:
        candidates.add(((key[0] >> 3) << 11) | ((key[1] >> 2) << 5) | (key[2] >> 3))
        candidates.add(((key[0] * 31 // 255) << 11) | ((key[1] * 63 // 255) << 5) | (key[2] * 31 // 255))
    else:
        candidates.add(((key[0] >> 3) << 10) | ((key[1] >> 3) << 5) | (key[2] >> 3))
        candidates.add(((key[0] * 31 // 255) << 10) | ((key[1] * 31 // 255) << 5) | (key[2] * 31 // 255))
    if pixel in candidates:
        return True
    # Some legacy assets were quantized by a different Windows/SDL path.
    rgb = unpack_rgb(pixel, version)
    return all(abs(rgb[c] - key[c]) <= 3 for c in range(3))


def lgx_to_rgba(width: int, height: int, version: int, pixels: List[int], key_version: int | None = None) -> Image.Image:
    key_ver = version if key_version is None else key_version
    key = KEY_V0 if key_ver == 0 else KEY_V1
    raw = bytearray(width * height * 4)
    out = 0
    for px in pixels:
        r, g, b = unpack_rgb(px, version)
        alpha = 0 if is_key_pixel(px, version, key) else 255
        raw[out:out + 4] = bytes((r, g, b, alpha))
        out += 4
    return Image.frombytes("RGBA", (width, height), bytes(raw))


def rgba_to_lgx(image: Image.Image, version: int, key_version: int | None = None) -> bytes:
    key_ver = version if key_version is None else key_version
    key = KEY_V0 if key_ver == 0 else KEY_V1
    rgba = image.convert("RGBA")
    pixels: List[int] = []
    for r, g, b, a in rgba.getdata():
        # LGX has no alpha channel: preserve transparency with the game's chroma key.
        if a < 128:
            rgb = key
        else:
            rgb = (r, g, b)
        pixels.append(pack_rgb(rgb, version))
    return encode_lgx(rgba.width, rgba.height, version, pixels)


def resize_lgx_blob(blob: bytes, scale: float, key_version: int | None = None) -> Tuple[bytes, Tuple[int, int], Tuple[int, int]]:
    width, height, version, pixels = decode_lgx(blob)
    new_w, new_h = scaled_dim(width, scale), scaled_dim(height, scale)
    rgba = lgx_to_rgba(width, height, version, pixels, key_version)
    if (new_w, new_h) != (width, height):
        rgba = rgba.resize((new_w, new_h), Image.Resampling.LANCZOS)
    result = rgba_to_lgx(rgba, version, key_version)
    return result, (width, height), (new_w, new_h)


def transform_gfx(path_in: Path, path_out: Path, scale: float) -> Tuple[int, int]:
    data = path_in.read_bytes()
    if len(data) < 4:
        raise ValueError("GFX file too short for image count")
    count = I32.unpack_from(data, 0)[0]
    if count < 0 or count > 4096:
        raise ValueError(f"invalid GFX image count {count}")
    pos = 4
    out = bytearray(I32.pack(count))
    metadata = bytearray(I32.pack(count))
    total_old = total_new = 0
    for index in range(count):
        if pos + GFX_RECORD.size > len(data):
            raise ValueError(f"image {index}: truncated record")
        xspot, yspot, size = GFX_RECORD.unpack_from(data, pos)
        pos += GFX_RECORD.size
        if size < LGX_HEADER.size or pos + size > len(data):
            raise ValueError(f"image {index}: invalid payload size {size}")
        blob = data[pos:pos + size]
        pos += size
        new_blob, old_dim, new_dim = resize_lgx_blob(blob, scale)
        metadata.extend(struct.pack("<iiii", old_dim[0], old_dim[1], xspot, yspot))
        new_spot_x = int(math.floor(xspot * scale + 0.5))
        new_spot_y = int(math.floor(yspot * scale + 0.5))
        out.extend(GFX_RECORD.pack(new_spot_x, new_spot_y, len(new_blob)))
        out.extend(new_blob)
        total_old += old_dim[0] * old_dim[1] * 2
        total_new += new_dim[0] * new_dim[1] * 2
    if pos != len(data):
        # The game loader expects the listed records to consume the file exactly.
        raise ValueError(f"{len(data) - pos} trailing bytes after {count} GFX records")
    path_out.parent.mkdir(parents=True, exist_ok=True)
    path_out.write_bytes(out)
    write_scale_sidecar(path_out, b"BGS1", bytes(metadata))
    return total_old, total_new


def transform_fnt(path_in: Path, path_out: Path, scale: float) -> Tuple[int, int]:
    data = path_in.read_bytes()
    if len(data) < 8:
        raise ValueError("FNT file too short")
    line_h, space_w = struct.unpack_from("<ii", data, 0)
    out = bytearray(struct.pack("<ii", scaled_dim(line_h, scale), scaled_dim(space_w, scale)))
    metadata = bytearray(struct.pack("<ii", line_h, space_w))
    pos = 8
    total_old = total_new = 0
    # Fonte::load reads entries 1..255 (255 length-prefixed LGX glyphs).
    for glyph in range(1, 256):
        if pos + 4 > len(data):
            raise ValueError(f"glyph {glyph}: missing length field")
        size = I32.unpack_from(data, pos)[0]
        pos += 4
        if size < 0 or pos + size > len(data):
            raise ValueError(f"glyph {glyph}: invalid LGX size {size}")
        out.extend(I32.pack(0 if size == 0 else 1))
        if size:
            blob = data[pos:pos + size]
            new_blob, old_dim, new_dim = resize_lgx_blob(blob, scale, key_version=1)
            metadata.extend(struct.pack("<ii", old_dim[0], old_dim[1]))
            # Replace the placeholder length just written with the new blob size.
            out[-4:] = I32.pack(len(new_blob))
            out.extend(new_blob)
            total_old += old_dim[0] * old_dim[1] * 2
            total_new += new_dim[0] * new_dim[1] * 2
        else:
            metadata.extend(struct.pack("<ii", 0, 0))
        pos += size
    if pos != len(data):
        raise ValueError(f"{len(data) - pos} trailing bytes after FNT glyph table")
    path_out.parent.mkdir(parents=True, exist_ok=True)
    path_out.write_bytes(out)
    write_scale_sidecar(path_out, b"BFT1", bytes(metadata))
    return total_old, total_new


def transform_raster(path_in: Path, path_out: Path, scale: float) -> Tuple[int, int]:
    with Image.open(path_in) as source:
        image = ImageOps.exif_transpose(source)
        old_w, old_h = image.size
        new_size = (scaled_dim(old_w, scale), scaled_dim(old_h, scale))
        if image.size != new_size:
            # Convert palette transparency / keyed PNG transparency to real alpha before resize.
            has_alpha = "A" in image.getbands() or "transparency" in image.info
            image = image.convert("RGBA" if has_alpha else "RGB")
            image = image.resize(new_size, Image.Resampling.LANCZOS)
        path_out.parent.mkdir(parents=True, exist_ok=True)
        suffix = path_out.suffix.lower()
        if suffix in (".jpg", ".jpeg"):
            if image.mode in ("RGBA", "LA"):
                bg = Image.new("RGB", image.size, (0, 0, 0))
                bg.paste(image, mask=image.getchannel("A"))
                image = bg
            elif image.mode not in ("RGB", "L"):
                image = image.convert("RGB")
            image.save(path_out, quality=92, optimize=True)
        elif suffix == ".bmp":
            # BMP alpha support varies; retain RGBA when present, otherwise RGB.
            if image.mode not in ("RGB", "RGBA", "L"):
                image = image.convert("RGBA" if "A" in image.getbands() else "RGB")
            image.save(path_out)
        else:
            save_kwargs = {}
            if suffix == ".webp":
                save_kwargs = {"quality": 92, "method": 6}
            image.save(path_out, **save_kwargs)
        write_scale_sidecar(path_out, b"BIM1", struct.pack("<ii", old_w, old_h))
        return old_w * old_h * 4, new_size[0] * new_size[1] * 4


def main() -> int:
    parser = argparse.ArgumentParser(description="Uniformly downscale Blip'n Blop assets for PSP without stretching.")
    parser.add_argument("source", type=Path, help="Source game asset directory (for example, the game's data folder)")
    parser.add_argument("destination", type=Path, help="Output directory; source files are never overwritten")
    parser.add_argument("--screen-width", type=int, default=480, help="PSP screen width (default: 480)")
    parser.add_argument("--screen-height", type=int, default=270, help="Rendered viewport height (default: 270; PSP display has 2px vertical margins)")
    parser.add_argument("--logical-width", type=int, default=640, help="Original logical canvas width (default: 640)")
    parser.add_argument("--logical-height", type=int, default=480, help="Original logical canvas height (default: 480)")
    parser.add_argument("--scale", type=float, default=None, help="Override uniform scale factor (e.g. 0.5625)")
    args = parser.parse_args()

    src = args.source.resolve()
    dst = args.destination.resolve()
    if not src.is_dir():
        parser.error(f"source directory does not exist: {src}")
    if src == dst or src in dst.parents:
        parser.error("destination must not be the source directory or a subdirectory of it")
    if dst in src.parents:
        parser.error("destination must not contain the source directory")
    if min(args.screen_width, args.screen_height, args.logical_width, args.logical_height) <= 0:
        parser.error("screen and logical dimensions must be positive")

    scale = args.scale if args.scale is not None else min(
        args.screen_width / args.logical_width,
        args.screen_height / args.logical_height,
    )
    if not (0.0 < scale <= 1.0):
        parser.error("scale must be greater than 0 and at most 1")

    print(f"Source:      {src}")
    print(f"Destination: {dst}")
    print(f"Global scale: {scale:.6f} ({scale * 100:.2f}%)")
    print(f"Fit: {args.logical_width}x{args.logical_height} -> "
          f"{scaled_dim(args.logical_width, scale)}x{scaled_dim(args.logical_height, scale)} "
          f"inside {args.screen_width}x{args.screen_height}; aspect ratio preserved")
    print("Copying all files; resizing supported image assets only. Original files are untouched.")
    print("Exact original dimensions/hotspots are written to adjacent .bbscale sidecars; keep them with the assets.\n")

    processed = 0
    copied = 0
    failed = 0
    old_bytes = new_bytes = 0
    for path in src.rglob("*"):
        rel = path.relative_to(src)
        target = dst / rel
        if path.is_dir():
            target.mkdir(parents=True, exist_ok=True)
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        ext = path.suffix.lower()
        try:
            if ext == ".gfx":
                before, after = transform_gfx(path, target, scale)
                old_bytes += before
                new_bytes += after
                processed += 1
                print(f"[GFX] {rel}: decoded surface bytes {before:,} -> {after:,}")
            elif ext == ".fnt":
                before, after = transform_fnt(path, target, scale)
                old_bytes += before
                new_bytes += after
                processed += 1
                print(f"[FNT] {rel}: glyph surface bytes {before:,} -> {after:,}")
            elif ext in LGX_EXTS:
                blob = path.read_bytes()
                new_blob, old_dim, new_dim = resize_lgx_blob(blob, scale)
                target.write_bytes(new_blob)
                write_scale_sidecar(target, b"BLG1", struct.pack("<ii", old_dim[0], old_dim[1]))
                old_bytes += old_dim[0] * old_dim[1] * 2
                new_bytes += new_dim[0] * new_dim[1] * 2
                processed += 1
                print(f"[LGX] {rel}: {old_dim[0]}x{old_dim[1]} -> {new_dim[0]}x{new_dim[1]}")
            elif ext in RASTER_EXTS:
                before, after = transform_raster(path, target, scale)
                old_bytes += before
                new_bytes += after
                processed += 1
                print(f"[IMG] {rel}: resized")
            else:
                shutil.copy2(path, target)
                copied += 1
        except Exception as exc:
            failed += 1
            print(f"[ERROR] {rel}: {exc}", file=sys.stderr)
            # Keep the output tree complete for inspection, but copy the original
            # asset so a failed conversion is never silently destructive.
            try:
                shutil.copy2(path, target)
                print(f"        Original copied unchanged to {target}", file=sys.stderr)
            except OSError as copy_exc:
                print(f"        Could not copy original: {copy_exc}", file=sys.stderr)

    print("\nDone.")
    print(f"Converted assets: {processed}; copied unchanged: {copied}; errors: {failed}")
    if old_bytes:
        saved = 100.0 * (1.0 - new_bytes / old_bytes)
        print(f"Estimated decoded image memory: {old_bytes:,} -> {new_bytes:,} bytes ({saved:.1f}% reduction)")
    print(f"Output folder: {dst}")
    if failed:
        print("Some assets were copied unchanged after conversion errors. Review [ERROR] lines above.")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
