# PSP-1000 rendering and asset conversion

## Rendering model

The game keeps its original 640x480 **logical world coordinate system** for level data, physics, collision maps, scripts, and gameplay timing. On PSP, the actual primary/back surfaces and scrolling cache are allocated at 9/16 size (360x270). The common `SDL::Surface` blit/fill wrapper maps logical positions and rectangle boundaries to that target, so sprite drawing, scroll copies, clipping, UI coordinates, and glyph blits use the same conversion rather than applying asset resizing alone. Keeping collision and script coordinates logical avoids changing level data; P8I v2 stores the source image dimensions so sprite bounds and hot spots remain exact in logical coordinates.

The PSP window remains 480x272. The 360x270 4:3 viewport is centered at `(60, 1)`, leaving 60-pixel side bars and one pixel above/below. PSP GE texture allocation is padded to power-of-two dimensions, while only the 360x270 pixel rectangle is uploaded and presented.

## Convert image and font assets on Windows

Install Python dependencies (drag-and-drop support is optional):

```bat
py -m pip install Pillow tkinterdnd2
```

Run `tools\convert_data_psp.pyw` and select the original `data` folder. The converter creates a sibling `data_psp` directory, never edits the source assets, and converts `.gfx` images plus `.lft` font glyphs. Images are resized to 9/16 using Pillow's Lanczos resampler, then quantized to indexed 8-bit P8I. Resampling is alpha-aware before converting back to the runtime's binary color-key transparency. P8I v2 contains the physical dimensions, original logical dimensions, and original LGX color-key format; GFX hot spots and LFT line-height/space metrics remain in logical units. Non-art files are mirrored unchanged.

On PSP, `PictureBank::loadGFX()` and `Fonte::load()` load banks from `data_psp/<relative path>`; converted `.gfx` and `.lft` banks are required because full-size originals do not match the 360x270 render target. Missing converted banks fail to load instead of silently drawing full-size sprites. Non-PSP builds continue to use the original assets. Copy `data_psp` beside `data` on the PSP memory stick.

## Convert audio separately

Run `tools\convert_audio_psp.pyw` and select the original `data` folder. Audio output goes to the separate sibling tree `data_audio_psp\data`; the source directory is never modified. Standalone supported `.mp3` and audio `.zik` files are re-encoded to 22,050 Hz; tracker modules and unknown inputs are copied unchanged. `.sfx` banks are always copied byte-for-byte and are never opened or converted. Other source files are mirrored unchanged to preserve relative paths. Conversion requires `ffmpeg` on `PATH`.
