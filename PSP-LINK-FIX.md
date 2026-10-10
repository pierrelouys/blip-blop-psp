# PSP build follow-up: PBP title and link ordering

The previous CI run made it through C++ compilation and `psp-fixup-imports`, then failed while generating `PARAM.SFO`: `/bin/sh: Blop: not found`.

The project passed `TITLE "Blip & Blop"` to PSPSDK's `create_pbp_file`. Some installed PSPSDK `CreatePBP.cmake` versions expand the title through a shell command without robust quoting. The title is now `BlipBlop` to avoid spaces and shell metacharacters in the packaging command. This changes only the displayed homebrew title.

The non-fatal `stubs out of order` warning also prompted a link-order cleanup: `m` now precedes the explicit PSPSDK import libraries, and `pspuser` ends the SDK library list. The warning did not stop the prior build; the `mksfoex` failure did. The next CI run will show whether the link-order cleanup removes the warning for this toolchain version.

A compiler warning in `PauseMenu::ProcessEvent()` was fixed by returning `MenuType::Main` when no selection is activated, preserving the pause menu rather than falling off a non-void function.

## Validation status

These changes are source/workflow fixes based on the provided log and the official PSPSDK `CreatePBP.cmake` command shape. A full PSP build has not been run locally; GitHub Actions is the verification step.
