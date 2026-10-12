#include "bb_diag.h"
#include <cstdio>
#include "start_menu.h"

#include "../control_alias.h"
#include "../input.h"
#include "../txt_data.h"
#include "txt_defines.h"

StartMenu::StartMenu() {
    BB_DiagPrintf( "[BB-DIAG] StartMenu ctor: begin\n"); fflush(stderr);
    items_.AddEntry(txt_data[TXT_START_GAME1]);
    items_.AddEntry(txt_data[TXT_START_GAME2]);
    items_.AddEntry(txt_data[TXT_RETURN]);
    BB_DiagPrintf( "[BB-DIAG] StartMenu ctor: end items=%d\n", items_.size()); fflush(stderr);
}

int StartMenu::ProcessEvent() {
    // Return to the title menu rather than making the user choose an item.
    if (in.scanKey(DIK_LMENU)) return MenuType::Main;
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
                return MenuType::Game_2;
            case 2:
                return MenuType::Main;
        }
    }
    return MenuType::Start;
}
