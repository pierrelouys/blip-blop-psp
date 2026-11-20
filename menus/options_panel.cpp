#include "config.h"
#include "bb_diag.h"
#include <cstdio>
#include "options_panel.h"

#include "../config.h"
#include "../control_alias.h"
#include "../input.h"
#include "../txt_data.h"
#include "txt_defines.h"
#if !defined(__PSP__)
#include "../dd_gfx.h"
#endif

#if defined(__PSP__)
#define LOGGING_OPTION_INDEX 1
#else
#define LOGGING_OPTION_INDEX 2
#endif

OptionsPanel::OptionsPanel() {
    BB_DiagPrintf( "[BB-DIAG] OptionsPanel ctor: begin\n"); fflush(stderr);
    vsync_on_txt_ = txt_data[TXT_VSYNC] + " " + txt_data[TXT_ON];
    vsync_off_txt_ = txt_data[TXT_VSYNC] + " " + txt_data[TXT_OFF];
    logging_on_txt_ = "LOG TO FILE: ON";
    logging_off_txt_ = "LOG TO FILE: OFF";

    items_.AddEntry("VSYNC");
#if defined(__PSP__)
    // On the handheld, file logging replaces the meaningless fullscreen toggle.
    items_.AddEntry(logging_to_file ? logging_on_txt_ : logging_off_txt_);
    items_.AddEntry(txt_data[TXT_P1KEYS]);
    items_.AddEntry(txt_data[TXT_P2KEYS], false);
#else
    items_.AddEntry(txt_data[TXT_FULLSCREEN]);
    items_.AddEntry(logging_to_file ? logging_on_txt_ : logging_off_txt_);
    items_.AddEntry(txt_data[TXT_P1KEYS]);
    items_.AddEntry(txt_data[TXT_P2KEYS]);
#endif
    items_.AddEntry(txt_data[TXT_RETURN]);
    RefreshVsync();
    RefreshFileLogging();
    BB_DiagPrintf( "[BB-DIAG] OptionsPanel ctor: end items=%d\n", items_.size()); fflush(stderr);
}

void OptionsPanel::RefreshVsync() {
    items_.ChangeEntry(0, vSyncOn ? vsync_on_txt_ : vsync_off_txt_);
}

void OptionsPanel::RefreshFileLogging() {
    items_.ChangeEntry(LOGGING_OPTION_INDEX,
                       logging_to_file ? logging_on_txt_ : logging_off_txt_);
}

void OptionsPanel::ToggleFileLogging() {
    logging_to_file = !logging_to_file;
    BB_SetFileLogging(logging_to_file);
    RefreshFileLogging();
    save_BB3_settings();
}

int OptionsPanel::ProcessEvent() {
    if (in.scanKey(DIK_LMENU)) return MenuType::Main;
    if (in.scanKey(DIK_UP) || in.scanAlias(ALIAS_P1_UP)) {
        items_.MoveUp();
    } else if (in.scanKey(DIK_DOWN) || in.scanAlias(ALIAS_P1_DOWN)) {
        items_.MoveDown();
    }
    if (in.scanKey(DIK_RIGHT) || in.scanAlias(ALIAS_P1_RIGHT) ||
        in.scanKey(DIK_LEFT) || in.scanAlias(ALIAS_P1_LEFT)) {
        if (items_.focused() == 0) {
            vSyncOn = !vSyncOn;
            RefreshVsync();
            save_BB3_settings();
#if defined(__PSP__)
        } else if (items_.focused() == LOGGING_OPTION_INDEX) {
            ToggleFileLogging();
#else
        } else if (items_.focused() == 1) {
            fullscreen = !fullscreen;
            DDToggleFullscreen();
            save_BB3_settings();
        } else if (items_.focused() == LOGGING_OPTION_INDEX) {
            ToggleFileLogging();
#endif
        }
    }
    if (in.scanKey(DIK_RETURN) || in.scanAlias(ALIAS_P1_FIRE)) {
        switch (items_.focused()) {
            case 0:
                vSyncOn = !vSyncOn;
                RefreshVsync();
                save_BB3_settings();
                break;
#if defined(__PSP__)
            case 1:
                ToggleFileLogging();
                break;
            case 2:
                return MenuType::Keys_1;
            case 3: // Player 2 controls are displayed but disabled on PSP.
                break;
            case 4:
                return MenuType::Main;
#else
            case 1:
                fullscreen = !fullscreen;
                DDToggleFullscreen();
                save_BB3_settings();
                break;
            case 2:
                ToggleFileLogging();
                break;
            case 3:
                return MenuType::Keys_1;
            case 4:
                return MenuType::Keys_2;
            case 5:
                return MenuType::Main;
#endif
        }
    }
    return MenuType::Options;
}
