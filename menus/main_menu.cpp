#include "bb_diag.h"
#include <cstdio>
#include "main_menu.h"

#include "../control_alias.h"
#include "../input.h"
#include "../txt_data.h"
#include "txt_defines.h"

MainMenu::MainMenu() {
    BB_DiagPrintf( "[BB-DIAG] MainMenu ctor: begin\n"); fflush(stderr);
    items_.SetLineSpacing(40);
    items_.AddEntry(txt_data[TXT_START_GAME]);
    items_.AddEntry("OPTIONS");
    items_.AddEntry(txt_data[TXT_EXIT]);
    BB_DiagPrintf( "[BB-DIAG] MainMenu ctor: end items=%d\n", items_.size()); fflush(stderr);
}

int MainMenu::ProcessEvent() {
    // Triangle has no back action at the root title menu; EXIT is selected
    // explicitly from the menu instead.
    if (in.scanKey(DIK_UP) || in.scanAlias(ALIAS_P1_UP)) {
        items_.MoveUp();
    } else if (in.scanKey(DIK_DOWN) || in.scanAlias(ALIAS_P1_DOWN)) {
        items_.MoveDown();
    }
    if (in.scanKey(DIK_RETURN) || in.scanAlias(ALIAS_P1_FIRE)) {
        switch (items_.focused()) {
            case 0:
                return MenuType::Start;
            case 1:
                return MenuType::Options;
            case 2:
                return MenuType::Exit;
        }
    }
    return MenuType::Main;
}
