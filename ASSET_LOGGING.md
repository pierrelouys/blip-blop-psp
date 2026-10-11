# Asset lifetime log

The game creates `bb-assets.log` at startup (truncating the previous session), alongside `bb-diagnostics.log`. If the working directory is not writable, it tries `data/bb-assets.log`.

Each line is a chronological event. `seq` is a monotonically increasing event number within the session. Actions include `LOAD`, `UNLOAD`, `FAIL`, and `SKIP`.

Fields:

- `type` / `path`: resource category and source asset. Graphics bank image entries use `bank-path#image[index]`; fonts use `font-path#glyph[index]`; SFX banks use `bank-path#sample[index]`.
- `resident_bytes`: best available estimate of memory retained by that asset. Graphics and bitmap surfaces use SDL `pitch * height`; font glyphs use the same; SDL_mixer sound samples use the decoded PCM chunk length; text strings use their capacities. These exclude allocator headers and most object metadata.
- `source_bytes`: on-disk file size or embedded source record size, not resident RAM.
- `known_live_resident_bytes`: running total of categories for which a resident byte count is available. It is deliberately not presented as total process memory.
- `resident_bytes=-1`: backend does not expose a reliable resident-memory count (not zero). This is used for FMOD/SDL_mixer music decoder streams and aggregate level-state allocations.

Music streams, level entities, renderer internals, SDL object metadata, allocator fragmentation, and other allocations outside the tracked asset buffers cannot be attributed exactly by this log. Compare it with `bb-diagnostics.log` for libc heap statistics and the failure context. A `FAIL` entry records an attempted load that did not become resident.
