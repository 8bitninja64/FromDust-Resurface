// fromdust - title settings (registered in src/main.cpp, read by the hooks).
#pragma once

#include <rex/setting.h>

class FromdustSettings final : public rex::SettingOwner {
 public:
  FromdustSettings() : SettingOwner("fromdust") {}

  // Cheat: every story map and every challenge is unlocked when the save loads. The game keeps
  // the unlocks in its save, so they stay after the next autosave even with the cheat off.
  REX_SETTING(bool, unlock_all_levels, false,
              "Cheat: unlock all 13 story maps and all 30 challenges (kept in the save)");
};

FromdustSettings& GetFromdustSettings();
