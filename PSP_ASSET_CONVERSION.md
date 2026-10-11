# PSP-1000 graphics and audio assets

The game can optionally load converted `.gfx` banks from `data_psp/` on PSP.
The original `data/` directory remains untouched. The converter also rewrites
embedded WAV payloads inside `.sfx` sound banks to mono 16-bit PCM at no more
than 22050 Hz. The PSP runtime prefers these `data_psp/*.sfx` banks when present.
Fonts, scripts, music, and other files are copied unchanged.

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

For effects, the sound bank container is preserved but each embedded PCM WAV is
normalized to mono 16-bit PCM at up to 22050 Hz. The PSP mixer runs at 22050 Hz
stereo. SDL_mixer predecodes `Mix_Chunk` data to the output mixer format, so the
output rate—not simply the source file's codec—controls resident decoded sample
memory. Running at 22050 Hz halves decoded sample memory compared with 44100 Hz,
while reducing source WAVs also cuts SFX-bank size and load-time temporary data.
Effects stay predecoded as chunks to avoid first-play disk I/O; `.zik` / tracker
music remains on the existing streaming music path. This is not MP3/OGG-style
compression: those formats would need a streaming-per-effect implementation to
save decoded-chunk RAM, which is not provided here.

The runtime recognizes the `P8I` payload inside the existing `.gfx` bank
container. On PSP only, `PictureBank::loadGFX()` prefers `data_psp/<relative
path>` when it exists; otherwise it falls back to the original `data/` asset.
Non-PSP builds continue using the original assets.

The converter supports the repository's LGX v0 RGB565 and LGX v1 RGB555/RLE
image encodings. For `.sfx`, it preserves the bank structure but normalizes
embedded PCM WAVs to mono 16-bit PCM at up to 22050 Hz. The PSP mixer also runs
at 22050 Hz stereo, which halves the decoded PCM storage of sound effects
relative to 44100 Hz stereo. This avoids the playback-time I/O and latency of
streaming short effects; music remains on SDL_mixer's streaming `Mix_Music` path.
The converter aborts on malformed/unsupported sound banks rather than silently
writing invalid files. The project archive does not include the proprietary
original `data` assets, so run the converter against your local asset folder.

This trade-off reduces SFX bandwidth and memory at the cost of some high-frequency
detail. Music file encoding/quality is not changed.
