# PSP GU display backend

On PSP (`-DPSP=ON`), `Graphics` uses the PSPSDK Graphics Utility library (GU)
for display-buffer management, textured-quad presentation, and buffer swapping.
The PSP path does not create an `SDL_Window`, `SDL_Renderer`, or `SDL_Texture`,
and it does not initialize SDL's video subsystem. Desktop builds continue to use
SDL's window and renderer unchanged.

The game renderer composes frames into a 480x272 `SDL_Surface` on PSP. GU copies
the software-composited frame into two texture pages in EDRAM (256 rows plus a
16-row tail). During stages, it presents the full 480x272 frame at the original
9/16 art scale: the logical view becomes 853 pixels wide so more of the level is
visible horizontally, while sprite and background artwork are not stretched.
The original 480-row stage coordinate range renders to 270 physical rows; its
last row is extended over the final two physical rows rather than scaling the
scene. Menus, loading screens, and intro cinematics continue to use the old
360x270 content area, centered on the PSP display at its original size.

The texture split keeps both texture pages and the double 32-bit framebuffers
inside the PSP's 2 MiB EDRAM budget; a single 512x512x32-bit texture would exceed
the available space alongside the framebuffers.

This is a display-backend migration, not a removal of every SDL dependency:
SDL software surfaces and BMP loading are still used by the legacy compositor,
and SDL_mixer remains the game's audio compatibility layer. GU is a graphics API;
input and audio continue to use their existing PSP/controller and SDL_mixer paths.
A later phase can replace the software-compositing surface API and asset decoders
if the goal is to eliminate SDL completely.
