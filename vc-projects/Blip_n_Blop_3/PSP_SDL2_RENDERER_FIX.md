# PSP SDL2 renderer/startup correction

## Concrete differences corrected

The earlier PSP path mixed three different mechanisms: `pspDebugScreenInit()` /
`pspDebugScreenPrintData()` for text output, an SDL video device, and a custom
six-texture tiler for each frame. The supplied SDL2 PSP sample instead
initializes SDL, creates a 480×272 window with flags `0`, creates an accelerated
renderer, and presents each frame through SDL. `SDL2-PSP-Sample` also builds
against the PSP SDL2 port, and `paper-psp` is another PSP homebrew reference.

This revision follows that SDL-owned display path:

1. The PSP debug console is no longer initialized or written to after SDL takes
   ownership of video; `debug` writes to `BlipBlop.log`.
2. SDL initializes video, timer, and game-controller input first. The 480×272
   SDL window and accelerated renderer are created immediately. SDL audio is
   attempted after the renderer is up, so an audio initialization failure is not
   fatal to video startup.
3. The later legacy request for 640×480 no longer destroys/recreates the PSP
   window. The game still draws into its original 640×480 software surface.
4. The PSP presentation path uses one 480×272 streaming texture. Its pixel format
   is selected from the formats reported by `SDL_GetRendererInfo`, preferring
   `SDL_PIXELFORMAT_ABGR8888` when supported; `SDL_BlitScaled` converts/scales
   the legacy frame into this upload surface. Each frame follows clear, update,
   copy, present. The six-tile path is removed.

## Verification status

The source was reviewed against the PSP SDL2 sample's SDL initialization,
480×272 window, accelerated renderer, and present loop. The `SDL2-PSP-Sample`
Makefile and repository README were also inspected. GitHub's source pages for
the individual `paper-psp` files and `SDL2-PSP-Sample/src/main.c` were not
retrievable through the current source browser, so this note does not claim a
line-by-line review of those files.

This environment has no PSPDEV compiler or SDL2 PSP development package, so the
updated code has not been cross-compiled or run on PSP-1000/PPSSPP. Device
verification is still required before calling the black-screen issue resolved.
