#pragma once
// The Recomp Settings menu (src/fromdust_menu.cpp).
#include <rex/result.h>

namespace rex::ui {
class IUISystem;
}

// The overlay's name: ui.bind.recomp is its hotkey (F1), IUISystem::ShowOverlay opens it.
inline constexpr const char* kRecompMenuName = "recomp";

rex::Result<void> AddRecompMenu(rex::ui::IUISystem& ui);
bool RecompMenuOpen();
