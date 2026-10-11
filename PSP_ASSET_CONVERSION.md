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
container. On PSP only, `PictureBank::loadGFX()` prefers `data_psp/<relative
path>` when it exists; otherwise it falls back to the original `data/` asset.
Non-PSP builds continue using the original assets.

The converter supports the repository's LGX v0 RGB565 and LGX v1 RGB555/RLE
image encodings. It aborts on malformed/unknown `.gfx` records instead of
silently copying a partially converted bank. The project archive does not
include the proprietary/original `data` assets, so run the converter against
your local asset folder.


## Sound effects and PSP-1000 memory

The converter also inspects legacy `.sfx` banks. Eligible uncompressed PCM WAV entries are downmixed to mono, resampled to at most 22,050 Hz, and encoded as standard 4-bit IMA ADPCM WAV **only when the new payload is smaller**. Unsupported, already-compressed, or too-small sounds are left unchanged. The bank container and sound indices remain unchanged.

On PSP builds, the SDL_mixer output/mix format is set to signed 16-bit, 22,050 Hz mono. SDL_mixer stores `Mix_Chunk` effects in the mixer format, so this avoids expanding mono 22,050 Hz effects to the previous 44,100 Hz stereo representation (up to a 4x reduction in decoded SFX buffer bytes). This is an intentional PSP memory/quality trade-off: sound effects and music are mixed in mono at 22,050 Hz. Music source files are still streamed and are not transcoded by this step.

The game prefers `data_psp/*.sfx` banks on PSP and falls back to the original `data/*.sfx` file when no converted counterpart exists. The log records the actual mixer rate/channels plus current and peak decoded SFX chunk bytes. Check these at runtime to confirm your particular SDL/PSP audio backend opened the expected mix format.
