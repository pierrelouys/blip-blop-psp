#include "options_menu.h"

#include "../input.h"

int OptionsMenu::ProcessEvent() {
    in.update();

    MenuType next = MenuType(active_menu_->ProcessEvent());
    in.waitClean();
    switch (next) {
        case MenuType::Main:
            // Re-entering Options should always start at its root panel.
            active_menu_ = &options_menu_;
            return MenuType::Main;
        case MenuType::Options:
            active_menu_ = &options_menu_;
            break;
        case MenuType::Keys_1:
            active_menu_ = &p1_menu_;
            break;
        case MenuType::Keys_2:
            active_menu_ = &p2_menu_;
            break;
    }
    return MenuType::Options;
}
