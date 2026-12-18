// fromdust - title settings (registered in src/main.cpp, read by the hooks).
#pragma once

#include <rex/setting.h>

class FromdustSettings final : public rex::SettingOwner {
 public:
  FromdustSettings() : SettingOwner("fromdust") {}

  // Frame rate target. The game presents on every second vblank, so this sets gpu.vblank_rate
  // to twice the value (src/main.cpp). An explicit gpu.vblank_rate still wins.
  REX_SETTING(i32, fps, 60, "Frame rate target: 30 (original), 60, 120, 144 ... up to 240",
              rex::Range{30, 240});

  // Skip the Ubisoft and Dolby logo videos at boot (src/fromdust_hooks.cpp).
  REX_SETTING(bool, skip_intro_videos, true, "Skip the Ubisoft and Dolby logo videos at boot");

  // Cheat: every story map and every challenge is unlocked when the save loads. The game keeps
  // the unlocks in its save, so they stay after the next autosave even with the cheat off.
  REX_SETTING(bool, unlock_all_levels, false,
              "Cheat: unlock all 13 story maps and all 30 challenges (kept in the save)");
};

FromdustSettings& GetFromdustSettings();
