# PSP-1000 indexed graphics assets

The game can optionally load converted `.gfx` banks from `data_psp/` on PSP.
The original `data/` directory remains untouched and continues to supply audio,
fonts, scripts, and any graphics bank that has no converted counterpart.

## Convert on Windows

1. Install Python 3 if needed.
2. For drag-and-drop support, open Command Prompt and run:

   ```bat
   py -m pip install tkinterdnd2
   ```

3. Run `tools\convert_data_psp.py` (or pass the original data folder as an argument).
4. Browse to or drop the original `data` folder. The tool creates/replaces the
   sibling `data_psp` folder. It never changes the source folder.
5. Copy `data_psp` beside the game's `data` folder on the PSP memory stick.

The converter preserves every image's width, height, and hotspot coordinates.
It quantizes each image to a maximum of 256 palette colors and uses RLE for the
indexed pixels. The game decodes these banks to SDL 8-bit indexed surfaces, so
pixel-buffer memory is approximately half that of the existing PSP RGB565
surfaces (1 byte/pixel instead of 2). Color quantization is lossy; inspect the
result in-game, especially gradients and full-screen backgrounds.

The runtime recognizes the `P8I` payload inside the existing `.gfx` bank
container. On PSP, `PictureBank::loadGFX()` prefers
`data_psp/<relative path>` when it exists, reducing decoded pixel-buffer RAM.
The frequently drawn player/effect banks (`blip`, `blop`, `bb`, and `misc`) use
the original LGX surfaces to avoid palette expansion on every sprite blit.
Other full banks and the lazy scrolling background can use compact indexed
surfaces. Pass `preferIndexed=false` to `PictureBank::loadGFX()` for any other
hot bank where frame time matters more than its extra RAM use. Non-PSP builds
continue using the original assets.

The converter supports the repository's LGX v0 RGB565 and LGX v1 RGB555/RLE
image encodings. It aborts on malformed/unknown `.gfx` records instead of
silently copying a partially converted bank. The project archive does not
include the proprietary/original `data` assets, so run the converter against
your local asset folder.
