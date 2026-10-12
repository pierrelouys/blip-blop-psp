# PSP-1000 asset conversion

The PSP build uses a single runtime asset directory: `data/`. The converters
write their outputs to a sibling `data/` directory and never modify the source
asset directory. The repository archive may contain an earlier converted asset
folder named `data_psp`; it can be selected as the source for a clean `data/`
output.

## Convert graphics and copy the complete asset tree

1. Install Python 3.
2. For drag-and-drop support, run `py -m pip install tkinterdnd2`.
3. Run `py tools\convert_data_psp.pyw data_psp` (or launch the `.pyw` and choose
a source folder such as `data_psp` or `data_original`).
4. The tool creates/replaces a sibling `data/` folder. Do not select the output
`data/` itself as the source; keep source and output separate.
5. Run `py tools\convert_audio_psp.pyw data_psp` to rewrite standalone audio
and `.sfx` samples for 22,050 Hz. Converted audio is written into the existing
sibling `data/` folder; original files are never changed.

The graphics converter resizes every `.gfx` image and every embedded `.lft`
font glyph to 9/16 of its width and height (for example, 640x480 becomes
360x270), quantizes it to a maximum of 256 palette colors, and RLE-encodes the
indexed pixels. The file stores both the smaller pixel dimensions and original logical
dimensions. Runtime surface blits
map source rectangles into the downsized pixels and scale them to the original
logical size, so sprite coordinates, hotspots, clipping and background-scroll
logic remain in the existing 640x480 game coordinate system. Since the PSP
presents that canvas in a centered 360x270 viewport, the reduced source art maps
naturally to the panel's effective 4:3 content area. Decoded indexed-pixel
storage is reduced by about 68.4% before SDL pitch/alignment overhead.

The `.gfx` container and embedded `.lft` glyphs use `P8I` indexed-image
payloads. Payload depth 9 marks scaled images and adds the original logical
width/height after the color palette; legacy depth-8 P8I inputs remain accepted
and are resized by the converter. The source must contain compatible `.gfx` banks (LGX v0 RGB565, LGX v1 RGB555/RLE,
or P8I).
Other files are copied as part of the complete `data/` tree. Manifest paths in
`.lst` and `.mbk` files are normalized to use forward-slash `data/` paths.

## Audio converter

`tools\convert_audio_psp.pyw` requires FFmpeg on `PATH`. It converts MP3/Ogg/WAV
standalone audio supported by the tool and embedded WAV samples in `.sfx` banks
to 22,050 Hz. Tracker-module `.zik` files are copied unchanged because they are
not ordinary sampled audio streams. Zero-padded MP3 streams inside `.zik` files
are detected by scanning for valid MPEG frames and are resampled too. All generated files go to `data/`, never
overwrite the selected source files. The game should still be tested on PSP
hardware, since a format may have module-specific decoding requirements.
