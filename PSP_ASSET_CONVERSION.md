# PSP-1000 asset and audio preparation

The PSP build reads game assets from `data/`. Keep the original game files in a
separate source folder and place runtime-ready files in the repository's `data/`
folder. The game does not search `data_psp/` at runtime.

## 272p proportional rendering

On PSP, the game retains its original 640x480 logical coordinate system for
level geometry, collisions, sprite hotspots, clipping, and font layout. All
loaded image/font surfaces and screen/scroll buffers are proportionally reduced
to the 272p backing resolution (363x272). The same 17/30 scale is applied to
both axes at the drawing boundary, and the final 4:3 image is centered on the
480x272 display. This keeps game logic and the original assets unchanged while
reducing the pixel storage used by decoded images and frame buffers.

No graphics pre-conversion is required for this scaling. `tools/convert_data_psp.pyw`
remains an optional legacy experiment that writes a sibling `data_psp/` folder;
those files are not used by the current runtime path.

## Convert audio for the 22,050 Hz PSP mixer

`tools/convert_audio_psp.pyw` converts standalone MP3 audio and embedded WAV
samples inside `.sfx` banks to 22,050 Hz. Tracker-module `.zik` files are copied
unchanged because their playback is synthesized at the mixer output rate. The
tool reads from a selected source folder and writes only to the project's
`data/` output folder (or the folder supplied with `--output`). It never edits
or creates backups beside source files. The source and output directories must
be different.

Install FFmpeg and add `ffmpeg.exe` to `PATH`, then run:

```bat
py tools\convert_audio_psp.pyw "C:\path\to\original-audio"
```

Optional output override:

```bat
py tools\convert_audio_psp.pyw "C:\path\to\original-audio" --output data
```

Converted/copy-ready audio keeps the source filenames and is written into
`data/`; check the tool log for any files it could not parse.
