# PSP GU display backend

On PSP (`-DPSP=ON`), `Graphics` uses the PSPSDK Graphics Utility library (GU)
for display-buffer management, textured-quad presentation, and buffer swapping.
The PSP path does not create an `SDL_Window`, `SDL_Renderer`, or `SDL_Texture`,
and it does not initialize SDL's video subsystem. Desktop builds continue to use
SDL's window and renderer unchanged.

The existing game renderer still composes each frame into a 360x270
`SDL_Surface`. The GU path copies that software-composited frame into two texture
pages in EDRAM (256 rows plus a 16-row tail), then presents them in the existing
360x270 viewport centered on the PSP's 480x272 display. The split keeps the two
texture pages and double 32-bit framebuffers inside the PSP's 2 MiB EDRAM budget;
a single 512x512x32-bit texture would exceed the available space alongside the
framebuffers.

This is a display-backend migration, not a removal of every SDL dependency:
SDL software surfaces and BMP loading are still used by the legacy compositor,
and SDL_mixer remains the game's audio compatibility layer. GU is a graphics API;
input and audio continue to use their existing PSP/controller and SDL_mixer paths.
A later phase can replace the software-compositing surface API and asset decoders
if the goal is to eliminate SDL completely.
