# PSP-1000 asset conversion

Use the single combined converter `tools\convert_psp.pyw`. Install the dependencies:

```bat
py -m pip install Pillow tkinterdnd2
```

Install `ffmpeg` and add it to `PATH`. Launch the converter, then drag the source assets folder onto the drop area (or use Browse). The input folder must not itself be named `data`: the converter always writes a clean sibling output folder named `data`, replacing an existing output folder after confirmation. It never writes converted content into the input folder.

The converter downscales `.gfx` images to 9/16 size with Pillow's alpha-aware Lanczos resampling, then stores them as indexed P8I assets. `.lft` font banks are copied byte-for-byte: resampling and palette quantization make bitmap glyphs grainy. Original logical dimensions, hotspots, and font metrics are retained in metadata for runtime layout. `.zik` and `.mp3` files are re-encoded to 22,050 Hz MP3 while retaining their original filenames/extensions. `.sfx` banks are copied byte-for-byte and are never converted. Other files are mirrored unchanged.

The repository archive does not include the proprietary game assets. Test the generated `data` folder with the target PSP build before distributing it.
