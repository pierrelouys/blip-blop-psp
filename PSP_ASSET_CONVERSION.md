# PSP-1000 asset conversion

Run the converter against the original `data/` folder. It writes a sibling
`data_psp/` tree and does not modify the original assets. Copy `data_psp/`
beside `data/` on the PSP memory stick.

## Requirements

- Python 3.8 or newer.
- FFmpeg on `PATH` (required only when the source tree contains MP3 `.zik`
  tracks that need conversion). On Windows, make sure `ffmpeg.exe` is visible
  from Command Prompt.
- Optional drag-and-drop support: `py -m pip install tkinterdnd2`.

## Convert on Windows

GUI:

```bat
py tools\convert_data_psp.pyw "%CD%\data"
```

Headless/repeatable conversion:

```bat
py tools\convert_data_psp.pyw --cli "%CD%\data"
```

The source `data/` directory stays untouched. The converter replaces the
sibling `data_psp/` output folder.

## Graphics behavior

The converter preserves `.gfx` record counts, dimensions, and hotspot
coordinates. Images with 2,048 through 130,559 pixels are quantized to at
most 256 colors and encoded as indexed P8I data. Tiny images remain native LGX
because the SDL palette and cached blit table can consume more RAM than the
one-byte-per-pixel saving. Images at least as large as the PSP's 480 x 272
display remain native LGX to avoid quantizing full-screen scenery and to
protect frame time. Banks can contain both P8I and native LGX records. The PSP
runtime recognizes both formats.

P8I palette entry **0** is reserved for the exact transparency key. The PSP
runtime must set the SDL color key to palette index 0 directly; converting the
RGB key back into a palette index is unreliable and causes colored bars or
fringes. An RGB555 v1 LGX transparency key also needs the exact RGB565 pixel
value used by the decoder, rather than a generic RGB approximation.

P8I images use one byte per pixel instead of two-byte RGB565, reducing
decoded pixel-buffer RAM for surfaces large enough to make palette metadata
worthwhile. The PSP `BltFast` implementation uses a cached 256-entry
palette-to-RGB565 table for indexed surfaces, avoiding SDL's generic
indexed-to-truecolor conversion on every blit. Tiny and large LGX surfaces use
the normal native-format blitter.

## Music behavior

The PSP mixer remains at **22,050 Hz stereo** to reduce decoded PCM sound-effect
memory. MP3 files named `.zik` are detected by their contents, any legacy
zero-filled prefix before the first valid MP3 frame is removed, and FFmpeg
re-encodes them as 22,050 Hz stereo MP3. Their `.zik` names/paths remain the
same, so the existing music manifests still work. Non-MP3 `.zik` files (for
example tracker modules), sound effects, manifests, scripts, and other files
are copied unchanged.

The project source archive does not contain the proprietary/original `data/`
folder, so this repository patch updates the converter/runtime but cannot
produce your actual `data_psp/` asset tree here. Run the converter against your
local game assets.
