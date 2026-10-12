#include "pause_menu.h"

#include "../control_alias.h"
#include "../input.h"
#include "../txt_data.h"
#include "txt_defines.h"

PauseMenu::PauseMenu() {
    items_.AddEntry(txt_data[TXT_RESUME]);
    items_.AddEntry(txt_data[TXT_OPTIONS]);
    items_.AddEntry(txt_data[TXT_EXIT]);
}
int PauseMenu::ProcessEvent() {
    // START pauses during gameplay and resumes from this menu. Keep that
    // control working alongside Triangle's back/cancel action.
    if (in.scanKey(DIK_PAUSE) || in.scanKey(DIK_ESCAPE) || in.scanKey(DIK_LMENU))
        return MenuType::Game_1;
    if (in.scanKey(DIK_UP) || in.scanAlias(ALIAS_P1_UP)) {
        items_.MoveUp();
    } else if (in.scanKey(DIK_DOWN) || in.scanAlias(ALIAS_P1_DOWN)) {
        items_.MoveDown();
    }
    if (in.scanKey(DIK_RETURN) || in.scanAlias(ALIAS_P1_FIRE)) {
        switch (items_.focused()) {
            case 0:
                return MenuType::Game_1;
            case 1:
                return MenuType::Options;
            case 2:
                return MenuType::Exit;
        }
        return MenuType::Main;
    }
    // Stay paused until the user resumes, opens Options, or exits.
    return MenuType::Main;
}
