#!/usr/bin/env python3
"""Convert Blip'n Blop assets to compact indexed LGX v2 for PSP.

LGX v2 stores a 256-entry RGB565 palette and one 8-bit index per pixel. The
PSP runtime keeps these as SDL indexed surfaces, so large images use about half
the pixel RAM. Tiny images remain 16-bit because an SDL palette costs about 1 KiB.
Game graphics are NOT resized: the game simulates
at 640x480 and the PSP port scales the final frame to its centered 360x270
viewport. Resizing all sprites here would make them tiny or break collision and
hotspot geometry. Bitmap font glyphs alone are high-quality downsized by 90%,
with line-height and space-width metrics updated so centered/right-aligned text
reflows to the new size.

Install: py -m pip install -r requirements.txt
Run:     py scale_blipblop_assets.py C:\\BlipBlop\\data C:\\BlipBlop\\data_psp
"""
from __future__ import annotations
import argparse
import math
import shutil
import struct
import sys
from pathlib import Path
from PIL import Image

HEADER = struct.Struct('<3sBHHH')
I32 = struct.Struct('<i')
REC = struct.Struct('<iii')
KEY_V0 = (246, 210, 148)
KEY_V1 = (246, 205, 148)
PALETTE_RAM_BYTES = 256 * 4  # SDL_Color entries allocated by an 8-bit SDL surface


def expand(v: int, bits: int) -> int:
    top = (1 << bits) - 1
    return (v * 255 + top // 2) // top


def pack565(rgb):
    r, g, b = rgb
    return (((r * 31 + 127) // 255) << 11) | (((g * 63 + 127) // 255) << 5) | ((b * 31 + 127) // 255)

def pack555(rgb):
    r, g, b = rgb
    return (((r * 31 + 127) // 255) << 10) | (((g * 31 + 127) // 255) << 5) | ((b * 31 + 127) // 255)


def unpack_pixel(p, version):
    if version == 0:
        return (expand((p >> 11) & 31, 5), expand((p >> 5) & 63, 6), expand(p & 31, 5))
    return (expand((p >> 10) & 31, 5), expand((p >> 5) & 31, 5), expand(p & 31, 5))


def decode_lgx(blob: bytes):
    if len(blob) < HEADER.size:
        raise ValueError('LGX header truncated')
    magic, ver, w, h, depth = HEADER.unpack_from(blob)
    if magic != b'LGX' or not w or not h:
        raise ValueError('invalid LGX header')
    n = w * h
    payload = blob[HEADER.size:]
    if ver == 2 and depth == 8:
        if len(payload) < 2:
            raise ValueError('indexed LGX missing palette')
        count = struct.unpack_from('<H', payload)[0]
        if not 2 <= count <= 256 or len(payload) < 2 + count * 2 + n:
            raise ValueError('indexed LGX palette or pixels truncated')
        words = struct.unpack_from('<' + 'H' * count, payload, 2)
        pal = [unpack_pixel(x, 0) for x in words]
        indices = payload[2 + count * 2:2 + count * 2 + n]
        raw = bytearray(n * 4)
        key = KEY_V1
        for i, ix in enumerate(indices):
            rgb = pal[ix] if ix < len(pal) else (0, 0, 0)
            a = 0 if ix == 0 else 255
            raw[i*4:i*4+4] = bytes((*rgb, a))
        return Image.frombytes('RGBA', (w, h), bytes(raw)), ver
    if depth != 16 or ver not in (0, 1):
        raise ValueError(f'unsupported LGX version={ver} depth={depth}')
    pixels = []
    if ver == 0:
        if len(payload) < n * 2:
            raise ValueError('LGX v0 pixels truncated')
        pixels = struct.unpack_from('<' + 'H' * n, payload)
    else:
        if len(payload) % 2:
            payload = payload[:-1]
        words = struct.unpack('<' + 'H' * (len(payload)//2), payload)
        pos = 0
        while len(pixels) < n:
            if pos >= len(words): raise ValueError('LGX v1 RLE truncated')
            token = words[pos]; pos += 1
            if token & 0x8000:
                if pos >= len(words): raise ValueError('LGX v1 run colour missing')
                run, colour = token & 0x7fff, words[pos]; pos += 1
                if run < 1 or len(pixels) + run > n: raise ValueError('LGX v1 invalid run')
                pixels.extend([colour] * run)
            else:
                pixels.append(token)
    key = KEY_V0 if ver == 0 else KEY_V1
    raw = bytearray(n * 4)
    for i, p in enumerate(pixels):
        rgb = unpack_pixel(p, ver)
        # Legacy key is stored as an approximate 565/555 value. Compare with a
        # small tolerance because different old encoders rounded the channels.
        transparent = all(abs(rgb[c] - key[c]) <= 4 for c in range(3))
        raw[i*4:i*4+4] = bytes((*rgb, 0 if transparent else 255))
    return Image.frombytes('RGBA', (w, h), bytes(raw)), ver


def encode_indexed(image: Image.Image) -> bytes:
    rgba = image.convert('RGBA')
    # Reserve index zero for the game's chroma key; quantize visible pixels to
    # 255 colors and use Floyd-Steinberg dithering to avoid flat posterization.
    rgb = rgba.convert('RGB')
    quant = rgb.quantize(colors=255, method=Image.Quantize.MEDIANCUT,
                         dither=Image.Dither.FLOYDSTEINBERG)
    qidx = quant.tobytes()
    alpha = rgba.getchannel('A').tobytes()
    indices = bytearray(len(qidx))
    for i, q in enumerate(qidx):
        indices[i] = 0 if alpha[i] < 128 else min(255, q + 1)
    qpal = quant.getpalette() or []
    if len(qpal) < 255 * 3:
        qpal += [0] * (255 * 3 - len(qpal))
    # Index zero is the legacy RGB555 chroma key, encoded as RGB565.
    palette = [pack565(KEY_V1)]
    for i in range(255):
        palette.append(pack565(tuple(qpal[i*3:i*3+3])))
    payload = struct.pack('<H', 256) + struct.pack('<' + 'H'*256, *palette) + bytes(indices)
    return HEADER.pack(b'LGX', 2, rgba.width, rgba.height, 8) + payload


def encode_legacy(image: Image.Image, version: int = 0) -> bytes:
    rgba = image.convert('RGBA')
    key = KEY_V0 if version == 0 else KEY_V1
    pixels = []
    for r, g, b, a in rgba.getdata():
        rgb = key if a < 128 else (r, g, b)
        pixels.append(pack565(rgb) if version == 0 else pack555(rgb))
    if version == 0:
        payload = struct.pack('<' + 'H' * len(pixels), *pixels)
    else:
        words = []; i = 0
        while i < len(pixels):
            j = i + 1
            while j < len(pixels) and pixels[j] == pixels[i] and j-i < 0x7fff:
                j += 1
            run = j-i
            if run >= 2:
                words.extend((0x8000 | run, pixels[i] & 0x7fff)); i = j
            else:
                words.append(pixels[i] & 0x7fff); i += 1
        payload = struct.pack('<' + 'H' * len(words), *words)
    return HEADER.pack(b'LGX', version, rgba.width, rgba.height, 16) + payload


def scale_font_glyph(image: Image.Image, scale: float) -> Image.Image:
    if scale >= 0.999999:
        return image
    w, h = image.size
    nw, nh = max(1, int(math.floor(w * scale + .5))), max(1, int(math.floor(h * scale + .5)))
    # LANCZOS is a high-quality downsampling filter; binary transparency is
    # restored by the indexed encoder after alpha-aware resampling.
    return image.resize((nw, nh), Image.Resampling.LANCZOS)


def convert_gfx(src: Path, dst: Path):
    data = src.read_bytes()
    if len(data) < 4: raise ValueError('GFX too short')
    count = I32.unpack_from(data)[0]
    if not 0 <= count <= 4096: raise ValueError(f'invalid GFX image count {count}')
    out = bytearray(I32.pack(count)); pos = 4; before = after = 0
    for i in range(count):
        if pos + REC.size > len(data): raise ValueError(f'image {i}: record truncated')
        xs, ys, size = REC.unpack_from(data, pos); pos += REC.size
        if size < HEADER.size or pos + size > len(data): raise ValueError(f'image {i}: bad blob size')
        blob = data[pos:pos+size]; pos += size
        image, version = decode_lgx(blob)
        # SDL's 8-bit surface owns a 256-entry palette (~1 KiB). For tiny
        # sprites that palette costs more than the saved pixel bytes, so keep
        # those in native 16-bit LGX and use indexed storage only above break-even.
        if image.width * image.height > 1024:
            newblob = encode_indexed(image)
            after += image.width * image.height + PALETTE_RAM_BYTES
        else:
            newblob = blob if version in (0, 1) else encode_legacy(image, 0)
            after += image.width * image.height * 2
        out.extend(REC.pack(xs, ys, len(newblob))); out.extend(newblob)
        before += image.width * image.height * 2
    if pos != len(data): raise ValueError(f'{len(data)-pos} trailing bytes in GFX')
    dst.parent.mkdir(parents=True, exist_ok=True); dst.write_bytes(out)
    return before, after, count


def convert_fnt(src: Path, dst: Path, font_scale: float):
    data = src.read_bytes()
    if len(data) < 8: raise ValueError('FNT too short')
    line_h, space_w = struct.unpack_from('<ii', data)
    out = bytearray(struct.pack('<ii', max(1, round(line_h*font_scale)), max(1, round(space_w*font_scale))))
    pos = 8; before = after = 0; glyph_count = 0
    for glyph in range(1, 256):
        if pos + 4 > len(data): raise ValueError(f'glyph {glyph}: size missing')
        size = I32.unpack_from(data, pos)[0]; pos += 4
        if size < 0 or pos + size > len(data): raise ValueError(f'glyph {glyph}: invalid size {size}')
        if size == 0:
            out.extend(I32.pack(0)); continue
        image, version = decode_lgx(data[pos:pos+size]); pos += size
        before += image.width * image.height * 2
        image = scale_font_glyph(image, font_scale)
        if image.width * image.height > 1024:
            blob = encode_indexed(image)
            after += image.width * image.height + PALETTE_RAM_BYTES
        else:
            # Most glyphs are tiny: keep 16-bit pixels to avoid a 1 KiB palette
            # per character, but still resize them with LANCZOS.
            blob = encode_legacy(image, 0)
            after += image.width * image.height * 2
        out.extend(I32.pack(len(blob))); out.extend(blob)
        glyph_count += 1
    if pos != len(data): raise ValueError(f'{len(data)-pos} trailing bytes in FNT')
    dst.parent.mkdir(parents=True, exist_ok=True); dst.write_bytes(out)
    return before, after, glyph_count


def convert_lgx(src: Path, dst: Path):
    image, version = decode_lgx(src.read_bytes())
    if image.width * image.height > 1024:
        blob = encode_indexed(image); after = image.width * image.height + PALETTE_RAM_BYTES
    else:
        blob = encode_legacy(image, 0); after = image.width * image.height * 2
    dst.parent.mkdir(parents=True, exist_ok=True); dst.write_bytes(blob)
    return image.width*image.height*2, after, 1


def main():
    ap = argparse.ArgumentParser(description='Convert Blip’n Blop assets to 8-bit indexed LGX v2 for PSP.')
    ap.add_argument('source', type=Path, help='original game data directory')
    ap.add_argument('destination', type=Path, help='output directory; source is never modified')
    ap.add_argument('--font-scale', type=float, default=0.90, help='font glyph/metrics scale (default: 0.90)')
    args = ap.parse_args()
    if not args.source.is_dir(): ap.error(f'source directory not found: {args.source}')
    if not 0.5 <= args.font_scale <= 1.0: ap.error('--font-scale must be between 0.5 and 1.0')
    src = args.source.resolve(); dst = args.destination.resolve()
    if src == dst or src in dst.parents: ap.error('destination must not be the source or inside it')
    if dst.exists():
        if any(dst.iterdir()): ap.error('destination already exists and is not empty; choose a fresh output directory')
    else: dst.mkdir(parents=True)
    total_before = total_after = converted = failed = 0
    for path in src.rglob('*'):
        rel = path.relative_to(src); out = dst / rel
        if path.is_dir(): out.mkdir(parents=True, exist_ok=True); continue
        ext = path.suffix.lower()
        try:
            if ext == '.gfx': b, a, n = convert_gfx(path, out)
            elif ext == '.fnt': b, a, n = convert_fnt(path, out, args.font_scale)
            elif ext == '.lgx': b, a, n = convert_lgx(path, out)
            else:
                out.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(path, out); continue
            total_before += b; total_after += a; converted += 1
            print(f'OK {rel}: images/glyphs={n}, estimated decoded image RAM {b:,} -> {a:,} bytes')
        except Exception as e:
            failed += 1
            # Do not silently ship a malformed or half-converted asset. Copying
            # the source lets the game still attempt to load it and the error is
            # made explicit in the command output/exit status.
            out.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(path, out)
            print(f'ERROR {rel}: {e}; copied unchanged', file=sys.stderr)
    print(f'\nConverted banks: {converted}; failed: {failed}')
    print(f'Estimated decoded image RAM: {total_before:,} -> {total_after:,} bytes ({(100.0*(1-total_after/total_before)) if total_before else 0:.1f}% reduction including font scaling).')
    print('Graphics dimensions/hotspots unchanged; fonts scaled with LANCZOS and metrics updated.')
    print('Indexed format is used only when its 8-bit pixels offset the SDL palette overhead; small images stay 16-bit for quality and lower total heap use.')
    return 1 if failed else 0

if __name__ == '__main__':
    raise SystemExit(main())
