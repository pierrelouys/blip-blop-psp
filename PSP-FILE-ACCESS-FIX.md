# PSP relative file-access fix

The game opens its resources using relative paths such as `data/uk.dat`,
`data/menu.lft`, and `data/inter.gfx`. Those paths resolve against the process
working directory, not automatically against the directory containing EBOOT.PBP.

The PSP startup path now checks `fopen("data/uk.dat", "rb")` immediately after
SDL initialization. If the check fails, it obtains SDL's executable base path
with `SDL_GetBasePath()`, changes to that directory with `chdir()`, and retries
the same file open. The trace reports the base path, `chdir` errno, and whether
the probe succeeds. No asset paths or CMake settings were changed.

This follows SDL's documented base-path/current-directory approach; see SDL's
migration guidance for the `SDL_GetBasePath()` + `chdir()` pattern:
https://github.com/libsdl-org/SDL/blob/main/docs/README-migration.md

The referenced SDL2-PSP sample repository was inspected at the repository level,
but GitHub did not make its branch's `src/main.c` source retrievable in this
environment. So this patch does not claim a line-for-line copy of that file.
Please use the startup trace on hardware/PPSSPP to confirm the reported path
and probe result.
