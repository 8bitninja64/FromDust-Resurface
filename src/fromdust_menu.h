#pragma once
// The Recomp Settings menu (src/fromdust_menu.cpp).
#include <rex/result.h>

namespace rex::ui {
class IUISystem;
}

rex::Result<void> AddRecompMenu(rex::ui::IUISystem& ui);
