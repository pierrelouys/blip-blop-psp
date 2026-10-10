#!/usr/bin/env python3
"""Blip'n Blop PSP asset converter: uniform scale + 8-bit indexed LGX v2.

Windows:
    py -m pip install --user Pillow
    py psp_asset_resizer.py "C:\\Games\\BlipBlop" --output "C:\\Games\\BlipBlop_PSP"

All LGX images and images inside GFX banks use the same global scale (default
0.75; the 640-wide original canvas maps to 480 pixels). No crop, no stretch,
no per-image fitting. Relative sprite scale and aspect ratios are preserved.
Custom LGX v2 stores a variable RGB565 palette and 8-bit pixel indices; index
0 is reserved for the legacy transparency key. The matching PSP loader is
included in the project ZIP.
"""
from __future__ import annotations
import argparse
import os
import shutil
import struct
import sys
import tempfile
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print("Pillow is required: py -m pip install --user Pillow", file=sys.stderr)
    raise SystemExit(2)

GFX_COUNT = struct.Struct("<i")
GFX_RECORD = struct.Struct("<iii")
LGX_HEADER = struct.Struct("<3sBHHH")
RASTER_EXTS = {".bmp", ".png", ".jpg", ".jpeg", ".tga", ".tif", ".tiff", ".webp"}
KEY_V0 = (246, 210, 148)
KEY_V1 = (246, 205, 148)
MAX_DIM = 65535

class AssetError(Exception): pass

def rgb565_to_rgb(p):
    return (((p >> 11) & 31) * 255 // 31,
            ((p >> 5) & 63) * 255 // 63,
            (p & 31) * 255 // 31)

def rgb555_to_rgb(p):
    return (((p >> 10) & 31) * 255 // 31,
            ((p >> 5) & 31) * 255 // 31,
            (p & 31) * 255 // 31)

def decode_lgx(blob):
    if len(blob) < LGX_HEADER.size:
        raise AssetError("truncated LGX header")
    magic, ver, w, h, depth = LGX_HEADER.unpack_from(blob)
    if magic != b"LGX" or ver not in (0, 1) or depth != 16:
        raise AssetError(f"unsupported source LGX header magic={magic!r} version={ver} depth={depth}")
    if not w or not h or w > MAX_DIM or h > MAX_DIM:
        raise AssetError(f"invalid dimensions {w}x{h}")
    count = w*h
    payload = blob[LGX_HEADER.size:]
    out = bytearray(count*3)
    if ver == 0:
        if len(payload) < count*2:
            raise AssetError("LGX v0 payload truncated")
        for i in range(count):
            p = payload[i*2] | payload[i*2+1] << 8
            r,g,b = rgb565_to_rgb(p)
            out[i*3:i*3+3] = bytes((r,g,b))
    else:
        if len(payload) & 1: payload = payload[:-1]
        words = len(payload)//2
        cur=produced=0
        while produced < count:
            if cur >= words: raise AssetError(f"LGX v1 truncated at {produced}/{count} pixels")
            token=payload[cur*2] | payload[cur*2+1] << 8; cur+=1
            if token & 0x8000:
                run=token & 0x7fff
                if not run or cur >= words: raise AssetError("invalid LGX RLE run")
                p=payload[cur*2] | payload[cur*2+1] << 8; cur+=1
                if p & 0x8000 or run > count-produced: raise AssetError("LGX RLE run out of range")
                rgb=bytes(rgb555_to_rgb(p))
                out[produced*3:(produced+run)*3] = rgb*run
                produced += run
            else:
                out[produced*3:produced*3+3] = bytes(rgb555_to_rgb(token))
                produced += 1
    return ver,w,h,Image.frombytes("RGB",(w,h),bytes(out))

def scale_size(w,h,scale):
    return max(1,int(round(w*scale))), max(1,int(round(h*scale)))

def has_key_transparency(image, source_version):
    key = KEY_V0 if source_version == 0 else KEY_V1
    # Existing LGX supports color-key transparency, not per-pixel alpha.
    rgb = image.convert("RGB")
    raw = rgb.tobytes()
    alpha = bytearray(len(raw)//3)
    for i in range(0,len(raw),3):
        r,g,b=raw[i:i+3]
        # RGB565/RGB555 decoding quantizes the original key, so allow a small
        # per-channel tolerance around the legacy color-key value.
        transparent = abs(r-key[0]) <= 18 and abs(g-key[1]) <= 18 and abs(b-key[2]) <= 18
        alpha[i//3] = 0 if transparent else 255
    return rgb, alpha, key

def rgb_to_565(rgb):
    r,g,b=rgb
    return ((r*31//255)<<11) | ((g*63//255)<<5) | (b*31//255)

def encode_indexed_lgx(image, source_version, scale):
    rgb, alpha, source_key = has_key_transparency(image, source_version)
    if scale != 1.0:
        size=scale_size(*rgb.size,scale)
        # Resize color and transparency independently; transparent edges are
        # remapped to the legacy key after resampling to avoid dark fringes.
        rgb=rgb.resize(size, Image.Resampling.LANCZOS)
        alpha_img=Image.frombytes("L", image.size, bytes(alpha)).resize(size, Image.Resampling.NEAREST)
        alpha=alpha_img.tobytes()
    w,h=rgb.size
    if w > MAX_DIM or h > MAX_DIM: raise AssetError(f"scaled dimensions exceed LGX limit: {w}x{h}")
    raw=rgb.tobytes()
    # Palette index 0 is reserved for transparency. Quantize opaque pixels to
    # 255 colors; transparent pixels are replaced with a common opaque color
    # during quantization, then explicitly mapped to index 0.
    opaque=[i for i,a in enumerate(alpha) if a]
    if opaque:
        first=opaque[0]
        fill=tuple(raw[first*3:first*3+3])
    else:
        fill=(0,0,0)
    work=bytearray(raw)
    for i,a in enumerate(alpha):
        if not a: work[i*3:i*3+3]=bytes(fill)
    quant_input=Image.frombytes("RGB",(w,h),bytes(work))
    quant=quant_input.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    qindices=quant.tobytes()
    used_colors = (max(qindices) + 1) if qindices else 1
    palette=quant.getpalette()[:used_colors*3]
    if len(palette)<used_colors*3: palette += [0]*(used_colors*3-len(palette))
    indices=bytearray(len(alpha))
    for i,a in enumerate(alpha):
        indices[i]=qindices[i]+1 if a else 0
    palette_count = min(256, used_colors + 1)  # index zero is transparency
    # V2 payload: uint16 palette count, palette_count RGB565 entries, then
    # one byte per pixel. This avoids wasting 510 palette bytes on tiny sprites.
    palbytes=bytearray(struct.pack("<H",palette_count))
    palbytes += struct.pack("<H",rgb_to_565(KEY_V0))
    for i in range(used_colors):
        palbytes += struct.pack("<H",rgb_to_565(tuple(palette[i*3:i*3+3])))
    header=LGX_HEADER.pack(b"LGX",2,w,h,8)
    return header+bytes(palbytes)+bytes(indices), (w,h)

def process_gfx(data, scale, report, rel):
    if len(data)<4: raise AssetError("GFX header truncated")
    count=GFX_COUNT.unpack_from(data)[0]
    if count<0 or count>100000: raise AssetError(f"implausible GFX image count {count}")
    offset=4; out=bytearray(GFX_COUNT.pack(count)); changed=0
    for i in range(count):
        if offset+12>len(data): raise AssetError(f"image[{i}] record truncated")
        hx,hy,size=GFX_RECORD.unpack_from(data,offset); offset+=12
        if size<10 or offset+size>len(data): raise AssetError(f"image[{i}] invalid blob size {size}")
        blob=data[offset:offset+size]; offset+=size
        ver,w,h,img=decode_lgx(blob)
        newblob,(nw,nh)=encode_indexed_lgx(img,ver,scale)
        nhx=int(round(hx*scale)); nhy=int(round(hy*scale))
        out += GFX_RECORD.pack(nhx,nhy,len(newblob))+newblob
        changed += 1
        report.append(f"{rel}: image[{i}] {w}x{h}->{nw}x{nh}; hotspot ({hx},{hy})->({nhx},{nhy}); {size}->{len(newblob)} bytes; runtime pixels {w*h*2}->{nw*nh}")
    if offset<len(data):
        out += data[offset:]
        report.append(f"{rel}: preserved {len(data)-offset} trailing bytes")
    report.append(f"{rel}: converted {changed}/{count} images to indexed LGX v2")
    return bytes(out)

def process_lgx(data, scale):
    ver,w,h,img=decode_lgx(data)
    out,(nw,nh)=encode_indexed_lgx(img,ver,scale)
    return out,(w,h),(nw,nh)

def process_raster(src,dst,scale,report,rel):
    with Image.open(src) as im:
        im.load()
        old=im.size
        nw,nh=scale_size(*old,scale)
        resized=im.resize((nw,nh),Image.Resampling.LANCZOS) if (nw,nh)!=old else im.copy()
        fmt=im.format or dst.suffix.lstrip(".").upper()
        dst.parent.mkdir(parents=True,exist_ok=True)
        opts={}
        if fmt.upper()=="PNG": opts={"optimize":True}
        elif fmt.upper() in ("JPEG","JPG"):
            if resized.mode not in ("RGB","L"): resized=resized.convert("RGB")
            opts={"quality":95,"subsampling":0,"optimize":True}
        fd,tmp=tempfile.mkstemp(prefix=".asset_",suffix=dst.suffix,dir=str(dst.parent)); os.close(fd)
        try:
            resized.save(tmp,format=fmt,**opts); os.replace(tmp,dst)
        finally:
            if os.path.exists(tmp): os.unlink(tmp)
        report.append(f"{rel}: raster {old[0]}x{old[1]}->{nw}x{nh}; alpha={'preserved' if 'A' in im.getbands() else 'not present'}")

def atomic_write(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(prefix=".asset_",dir=str(path.parent)); os.close(fd)
    try:
        Path(tmp).write_bytes(data); os.replace(tmp,path)
    finally:
        if os.path.exists(tmp): os.unlink(tmp)

def main():
    ap=argparse.ArgumentParser(description="Uniformly scale Blip'n Blop assets and convert LGX to PSP indexed 8-bit.")
    ap.add_argument("source",help="game asset/project directory")
    ap.add_argument("--output",help="output directory (default: <source>_PSP_Indexed)")
    ap.add_argument("--scale",type=float,default=0.75,help="one global scale for EVERY image (default 0.75; 0<scale<=1)")
    args=ap.parse_args()
    if not (0<args.scale<=1): ap.error("--scale must be >0 and <=1 (downscale only)")
    source=Path(args.source).resolve()
    if not source.is_dir(): ap.error(f"source directory not found: {source}")
    output=Path(args.output).resolve() if args.output else source.with_name(source.name+"_PSP_Indexed")
    if output==source or source in output.parents: ap.error("output must not be the source or inside the source tree")
    if output.exists(): shutil.rmtree(output)
    output.mkdir(parents=True)
    report=[f"Source: {source}",f"Output: {output}",f"Global scale: {args.scale}", "LGX v2: 8-bit indices + variable RGB565 palette; palette index 0 is transparent."]
    errors=[]
    for path in source.rglob("*"):
        if not path.is_file(): continue
        rel=path.relative_to(source); dst=output/rel; ext=path.suffix.lower()
        try:
            if ext==".gfx":
                atomic_write(dst,process_gfx(path.read_bytes(),args.scale,report,str(rel)))
            elif ext==".lgx":
                blob,old,new=process_lgx(path.read_bytes(),args.scale)
                atomic_write(dst,blob)
                report.append(f"{rel}: LGX {old[0]}x{old[1]}->{new[0]}x{new[1]}; indexed runtime pixels {old[0]*old[1]*2}->{new[0]*new[1]}")
            elif ext in RASTER_EXTS:
                process_raster(path,dst,args.scale,report,str(rel))
            else:
                dst.parent.mkdir(parents=True,exist_ok=True); shutil.copy2(path,dst)
        except Exception as exc:
            errors.append(f"{rel}: ERROR: {exc}")
            report.append(errors[-1])
            # Preserve failed original to keep output tree usable, but report loudly.
            dst.parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(path,dst)
    report += ["",f"Errors: {len(errors)}"]
    atomic_write(output/"psp_asset_resize_report.txt",("\n".join(report)+"\n").encode("utf-8"))
    print(f"Done. Output: {output}")
    print(f"Global image scale: {args.scale:.4f}; errors: {len(errors)}")
    if errors:
        print("Review psp_asset_resize_report.txt; failed files were copied unchanged.",file=sys.stderr)
        raise SystemExit(1)

if __name__=="__main__": main()
