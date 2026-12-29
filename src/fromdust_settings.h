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

  // Boot straight to the title: the logo videos end after one frame and the guest clock runs
  // fast until the title shows, so the timed rating and Bink screens pass at once
  // (src/fromdust_hooks.cpp).
  REX_SETTING(bool, skip_intro, true, "Boot straight to the title screen, skipping all logos");

  // Every story video (Bink) ends after its first frame.
  REX_SETTING(bool, skip_cinematics, false, "Skip all video cinematics automatically");

  // Hold this key to run the game faster: cinematics, videos, and play (src/main.cpp).
  REX_SETTING(std::string, fast_forward_key, "F6",
              "Hold to fast forward (an SDL key name such as F6, Left Ctrl or Y; empty = off)");
  REX_SETTING(std::string, fast_forward_button, "",
              "Controller button to hold for fast forward: LS or RS (stick press), Back; empty = off");
  REX_SETTING(f64, fast_forward_speed, 4.0, "Fast forward speed factor", rex::Range{1.0, 16.0});

  // Screen shape: the 3D view fits this aspect ratio (wider: more at the sides; narrower such as
  // 16:10: more height), the HUD and menus stay 16:9 in the middle (src/fromdust_hooks.cpp,
  // src/main.cpp).
  REX_SETTING(std::string, aspect_ratio, "auto",
              "Aspect ratio: auto (follow the window), W:H such as 21:9, or original");

  // The god view's camera (src/fromdust_camera.cpp).
  REX_SETTING(f64, camera_distance, 1.0, "God view: camera distance (1 = original, 2 = twice as far)",
              rex::Range{0.5, 3.0});
  REX_SETTING(f64, field_of_view, 1.0, "God view: field of view (1 = original, 1.5 = half as much again)",
              rex::Range{0.6, 2.0});

  // Shadows and the far view (src/fromdust_shadows.cpp).
  REX_SETTING(i32, shadow_resolution, 512, "Shadow map tile: 512 (original) or 1024 (sharper)", rex::Range{256, 1024},
              rex::kRequiresRestart);
  REX_SETTING(f64, shadow_distance, 1.0, "How far the sun's shadows reach (1 = original), from the next map on",
              rex::Range{0.5, 3.0});
  REX_SETTING(bool, distance_blur, true, "Blur the distance (depth of field, original); off = sharp far view");

  // The Breath follows the mouse pointer in the god view (src/fromdust_mouse.cpp). Moving the
  // mouse hands it control, the left stick or WASD takes it back.
  REX_SETTING(bool, mouse_cursor, true, "The Breath follows the mouse");
  REX_SETTING(f64, mouse_sensitivity, 1.0, "Mouse speed for the Breath (1 = moves with the hand)",
              rex::Range{0.1, 5.0});

  // Cheat: every story map and every challenge is unlocked when the save loads. The game keeps
  // the unlocks in its save, so they stay after the next autosave even with the cheat off.
  REX_SETTING(bool, unlock_all_levels, false,
              "Cheat: unlock all 13 story maps and all 30 challenges (kept in the save)");

  // Cheats in src/fromdust_cheats.cpp.
  REX_SETTING(bool, all_powers, false,
              "Cheat: the last level's four creation powers on every level, without villages or limits");
  REX_SETTING(bool, no_power_cooldown, false, "Cheat: powers from villages are always charged and never run out");
  REX_SETTING(bool, instant_pickup, false, "Cheat: the Breath picks up matter at once");

  // Surround sound (src/fromdust_audio.cpp). The game always mixes 5.1.
  REX_SETTING(std::string, speakers, "auto", "Speakers: auto (5.1 when the device has it) or stereo",
              rex::kRequiresRestart);
  REX_SETTING(f64, subwoofer_bass, 1.0, "Bass sent to the subwoofer of a 5.1 device (the game's own mix has none in play)",
              rex::Range{0.0, 2.0});

  // The controller button each action is on (src/fromdust_remap.cpp), changed in the menus and the
  // launcher. Names as in src/fromdust_keys.h. The keys are hid.keybind_*.
  REX_SETTING(std::string, pad_a, "a", "The button that acts as A");
  REX_SETTING(std::string, pad_b, "b", "The button that acts as B");
  REX_SETTING(std::string, pad_x, "x", "The button that acts as X");
  REX_SETTING(std::string, pad_y, "y", "The button that acts as Y");
  REX_SETTING(std::string, pad_lb, "lb", "The button that acts as LB");
  REX_SETTING(std::string, pad_rb, "rb", "The button that acts as RB");
  REX_SETTING(std::string, pad_lt, "lt", "The button that acts as LT");
  REX_SETTING(std::string, pad_rt, "rt", "The button that acts as RT");
  REX_SETTING(std::string, pad_back, "back", "The button that acts as BACK");
  REX_SETTING(std::string, pad_start, "start", "The button that acts as START");
  REX_SETTING(std::string, pad_ls, "ls", "The button that acts as LS");
  REX_SETTING(std::string, pad_rs, "rs", "The button that acts as RS");
  REX_SETTING(std::string, pad_dpad_up, "dpad_up", "The button that acts as DPAD_UP");
  REX_SETTING(std::string, pad_dpad_down, "dpad_down", "The button that acts as DPAD_DOWN");
  REX_SETTING(std::string, pad_dpad_left, "dpad_left", "The button that acts as DPAD_LEFT");
  REX_SETTING(std::string, pad_dpad_right, "dpad_right", "The button that acts as DPAD_RIGHT");
  REX_SETTING(std::string, pad_buttons, "", "Remap of older versions, taken over into pad_* at the start");
  REX_SETTING(std::string, capture, "", "The control that waits for a new key or button (menus only)", rex::kNoSave);

  // Save slots and backups (src/fromdust_saves.cpp).
  REX_SETTING(i32, save_slot, 1, "Save slot", rex::Range{1, 5}, rex::kRequiresRestart);
  REX_SETTING(bool, auto_backup, true, "Copy the save after every change (user/backups)");
};

FromdustSettings& GetFromdustSettings();

// Boot state for the clock control in src/main.cpp, from the video hook.
struct FromdustBootProgress {
  int boot_videos;                  // videos opened before the title (0 to 2)
  double seconds_since_boot_video;  // host seconds since the last of them opened
  bool title_reached;               // the title screen asked for the save
};
FromdustBootProgress GetFromdustBootProgress();

// Leaves the flat UI out of the picture (src/fromdust_hooks.cpp).
void SetFromdustUiHidden(bool hidden);

// Target aspect ratio for the 3D projection (0 = the game's own), from fromdust.aspect_ratio.
void SetFromdustAspect(float aspect);
// The aspect ratio the image is presented at, for mapping the mouse pointer (src/fromdust_mouse.cpp).
void SetFromdustPresentAspect(float aspect);
// True while the god view wants the mouse pointer locked (src/fromdust_mouse.cpp).
bool FromdustMouseWantsLock();

// True while a Bink video is open (src/fromdust_hooks.cpp).
bool FromdustVideoOpen();
