# Porting notes

- `src/` is the provided `Blip_n_Blop_3` source, retaining its SDL2 surface
  renderer and SDL_mixer-backed `fake_fmod.cpp` compatibility implementation.
- The desktop CMake file referenced `Engine/` and a Windows-only target shape;
  this port uses a source glob covering the actual supplied root and `menus/`
  source layout and creates a PSP executable/PBP through PSPSDK.
- Assets were not present in the supplied archive, so no `data/` files are
  fabricated or redistributed.
- Controller translation, complete PSP compiler compatibility, and hardware
  performance remain validation tasks; the README calls these out explicitly.

- CI uses the current PSPSDK toolchain filename `pspdev.cmake`, verifies that
  the compiler, pkg-config wrapper, and `make` are present, and installs the
  PSP SDL2/SDL2_mixer packages before CMake configuration.
