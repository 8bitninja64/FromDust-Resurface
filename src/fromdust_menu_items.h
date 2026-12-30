// What Recomp Settings lists: one table for the page in the game's own menus
// (src/fromdust_menu_page.cpp) and the F1 overlay (src/fromdust_menu.cpp). Every item reads and
// writes the SDK's settings registry, so there is no second copy of a value.
#pragma once

#include "fromdust_keys.h"
#include "fromdust_launcher.h"
#include "fromdust_saves.h"

#include <rex/app/app.h>
#include <rex/apu/audio_system.h>
#include <rex/settings_registry.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>

namespace fromdust_menu {

struct Choice {
  const char* label;
  const char* value;
};

struct Item {
  enum class Kind {
    kToggle,
    kList,
    kNumber,
    kKey,      // `setting` is a keybind; A waits for a new key
    kPad,      // `pad` is a controller button; A waits for a new one
    kChoice,   // stepped by `step_to`, shown by `text`
    kCommand,  // A twice runs `run`
  };
  const char* label;
  Kind kind;
  const char* setting = nullptr;
  const char* second = nullptr;       // set together with `setting` (resolution scale x and y)
  std::span<const Choice> choices{};  // kList
  double low = 0, high = 0, step = 0;  // kNumber
  double scale = 1;                    // shown = value * scale
  const char* format = "%.0f";
  const char* pad = nullptr;
  std::string (*text)() = nullptr;  // shown instead of the value
  void (*step_to)(int direction, bool wrap) = nullptr;
  void (*run)() = nullptr;
};

struct Category {
  const char* label;
  std::span<const Item> items;
};

inline constexpr Choice kFps[] = {{"30 (original)", "30"}, {"60", "60"},   {"120", "120"},
                                  {"144", "144"},          {"165", "165"}, {"240", "240"}};
inline constexpr Choice kAspect[] = {{"Auto", "auto"}, {"16:9", "16:9"}, {"16:10", "16:10"},      {"21:9", "21:9"},
                                     {"32:9", "32:9"}, {"4:3", "4:3"},   {"Original", "original"}};
inline constexpr Choice kAntialiasing[] = {{"Off", "none"}, {"FXAA", "fxaa"}, {"FXAA extreme", "fxaa_extreme"}};
inline constexpr Choice kFiltering[] = {{"Game default", "-1"}, {"Off", "0"}, {"2x", "2"},
                                        {"4x", "3"},            {"8x", "4"},  {"16x", "5"}};
inline constexpr Choice kPadButton[] = {{"Off", ""}, {"Left stick", "LS"}, {"Right stick", "RS"}, {"Back", "Back"}};
inline constexpr Choice kScale[] = {{"720p", "1"}, {"1440p", "2"}, {"2160p", "3"}, {"2880p", "4"}};

// "auto" uses HDR only on a display that is in HDR mode. "on" in the settings file forces it.
inline constexpr Choice kHdr[] = {{"Off", "off"}, {"On", "auto"}};
inline constexpr Choice kShadows[] = {{"Original", "512"}, {"High (slow at 2x, 3x)", "1024"}};

inline constexpr Choice kSpeakers[] = {{"Auto", "auto"}, {"Stereo", "stereo"}};
inline constexpr Choice kSlot[] = {{"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"5", "5"}};

inline rex::SettingBase* Find(const char* name) {
  if (!name) return nullptr;
  auto found = rex::GetSettingsRegistry().Find(name);
  return found ? *found : nullptr;
}
inline std::string SettingText(const char* name) {
  rex::SettingBase* setting = Find(name);
  return setting ? setting->GetText() : std::string();
}
inline bool SetSetting(const char* name, std::string_view text) {
  rex::SettingBase* setting = Find(name);
  return setting && setting->GetText() != text && setting->SetText(rex::SettingLayer::kRuntime, text);
}

// What the speakers are set to and what is there.
inline std::string SpeakersText() {
  rex::apu::IAudioSystem* audio = REX_AUDIO();
  const bool surround = audio && audio->GetOutputChannels() == 6;
  return std::string(SettingText("fromdust.speakers") == "stereo" ? "Stereo" : "Auto") +
         (surround ? " (5.1 in use)" : " (stereo in use)");
}

// --- Saves. The folders are read once a second at most.
struct SaveView {
  int active = 1;
  std::string slots[fromdust_saves::kSlots];
  std::vector<std::string> backups;       // of the active slot
  std::vector<std::string> backup_texts;  // read when shown
  int chosen = 0;
  std::chrono::steady_clock::time_point read{};
};
inline SaveView& Saves() {
  namespace saves = fromdust_saves;
  static SaveView view;
  const auto now = std::chrono::steady_clock::now();
  if (view.read.time_since_epoch().count() && now - view.read < std::chrono::seconds(1)) return view;
  view.read = now;
  view.active = saves::ActiveSlot();
  for (int i = 0; i < saves::kSlots; ++i)
    view.slots[i] = saves::Describe(saves::Maps(i + 1 == view.active ? saves::Root() : saves::SlotFolder(i + 1)));
  std::vector<std::string> backups = saves::Backups(view.active);
  if (backups != view.backups) {
    // Stay on the chosen one when a new backup comes in.
    const std::string chosen = view.chosen < int(view.backups.size()) ? view.backups[size_t(view.chosen)] : "";
    view.backups = std::move(backups);
    view.backup_texts.assign(view.backups.size(), "");
    const auto at = std::find(view.backups.begin(), view.backups.end(), chosen);
    view.chosen = at == view.backups.end() ? 0 : int(at - view.backups.begin());
  }
  return view;
}
inline int WantedSlot() { return std::clamp(std::atoi(SettingText("fromdust.save_slot").c_str()), 1, fromdust_saves::kSlots); }
inline std::string SlotText() {
  const int slot = WantedSlot();
  const SaveView& view = Saves();
  return std::to_string(slot) + " (" + view.slots[slot - 1] + (slot == view.active ? ", in use)" : ")");
}
inline std::string SwitchText() { return WantedSlot() == Saves().active ? "choose another slot first" : "restarts, save first"; }
inline void RunSwitch() {
  if (WantedSlot() == Saves().active) return;
  fromdust_launcher::ForgetWaiting();
  (void)rex::app::SaveSettings();
  rex::app::RequestRestart();
}
inline std::string BackupText() {
  SaveView& view = Saves();
  if (view.backups.empty()) return "none yet";
  const size_t i = size_t(view.chosen);
  if (view.backup_texts[i].empty()) {
    const auto maps = fromdust_saves::Maps(fromdust_saves::BackupFolder(view.active) / view.backups[i]);
    view.backup_texts[i] = fromdust_saves::When(view.backups[i]) + ", " + fromdust_saves::Describe(maps);
  }
  return view.backup_texts[i] + " (" + std::to_string(i + 1) + "/" + std::to_string(view.backups.size()) + ")";
}
inline void StepBackup(int direction, bool wrap) {
  SaveView& view = Saves();
  const int count = int(view.backups.size());
  if (!count) return;
  view.chosen = wrap ? (view.chosen + direction + count) % count : std::clamp(view.chosen + direction, 0, count - 1);
}
inline std::string RestoreText() { return Saves().backups.empty() ? "no backup" : "restarts, save first"; }
inline void RunRestore() {
  const SaveView& view = Saves();
  if (view.backups.empty() || !fromdust_saves::AskForRestore(view.active, view.backups[size_t(view.chosen)])) return;
  SetSetting("fromdust.save_slot", std::to_string(view.active));  // not also another slot
  fromdust_launcher::ForgetWaiting();
  (void)rex::app::SaveSettings();
  rex::app::RequestRestart();
}

// --- Keys and buttons
inline void ResetKeys() {
  for (const fromdust_keys::Control& control : fromdust_keys::kControls) SetSetting(control.keybind, control.keys);
  (void)rex::app::SaveSettings();
}
inline void ResetPad() {
  for (const fromdust_keys::Control& control : fromdust_keys::kControls)
    if (control.pad) SetSetting(control.setting, control.name);
  (void)rex::app::SaveSettings();
}
inline std::string NoText() { return ""; }

// --- The launcher
inline std::string LauncherText() { return fromdust_launcher::Available() ? "save first" : "not here"; }
inline void RunLauncher() {
  (void)rex::app::SaveSettings();
  if (fromdust_launcher::Available() && fromdust_launcher::Open()) rex::app::RequestShutdown(0);
}

using enum Item::Kind;
inline constexpr Item kDisplay[] = {
    {.label = "Frame rate", .kind = kList, .setting = "fromdust.fps", .choices = kFps},
    {.label = "Aspect ratio", .kind = kList, .setting = "fromdust.aspect_ratio", .choices = kAspect},
    {.label = "Resolution",
     .kind = kList,
     .setting = "gpu.resolution_scale_x",
     .second = "gpu.resolution_scale_y",
     .choices = kScale},
    {.label = "Antialiasing", .kind = kList, .setting = "gpu.xenos.swap_post_effect", .choices = kAntialiasing},
    {.label = "Texture filtering", .kind = kList, .setting = "gpu.anisotropic_override", .choices = kFiltering},
    {.label = "V-sync", .kind = kToggle, .setting = "gpu.vsync"},
    {.label = "Fullscreen", .kind = kToggle, .setting = "ui.fullscreen"},
};
inline constexpr Item kGraphics[] = {
    {.label = "Camera distance",
     .kind = kNumber,
     .setting = "fromdust.camera_distance",
     .low = 0.5,
     .high = 3,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "Field of view",
     .kind = kNumber,
     .setting = "fromdust.field_of_view",
     .low = 0.6,
     .high = 2,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "Shadow quality", .kind = kList, .setting = "fromdust.shadow_resolution", .choices = kShadows},
    {.label = "Shadow distance",
     .kind = kNumber,
     .setting = "fromdust.shadow_distance",
     .low = 0.5,
     .high = 3,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "Distance blur", .kind = kToggle, .setting = "fromdust.distance_blur"},
#ifdef _WIN32  // in the Direct3D 12 renderer only; tools/package_linux.sh takes them out of the launcher
    {.label = "Texture pack", .kind = kToggle, .setting = "gpu.xenos.texture_pack"},
    {.label = "Upscaling (FSR)", .kind = kToggle, .setting = "gpu.xenos.present_fsr"},
    {.label = "FSR sharpness",
     .kind = kNumber,
     .setting = "gpu.xenos.present_fsr_sharpness",
     .low = 0,
     .high = 1,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "HDR", .kind = kList, .setting = "gpu.xenos.present_hdr", .choices = kHdr},
    {.label = "HDR brightness",
     .kind = kNumber,
     .setting = "gpu.xenos.present_hdr_paper_white",
     .low = 80,
     .high = 500,
     .step = 20,
     .scale = 1,
     .format = "%.0f nits"},
#endif
};
inline constexpr Item kAudio[] = {
    {.label = "Volume",
     .kind = kNumber,
     .setting = "apu.gain",
     .low = 0,
     .high = 2,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "Mute in the background", .kind = kToggle, .setting = "apu.mute_unfocused"},
    {.label = "Speakers", .kind = kList, .setting = "fromdust.speakers", .choices = kSpeakers, .text = SpeakersText},
    {.label = "Center (voice)",
     .kind = kNumber,
     .setting = "apu.center",
     .low = 0,
     .high = 2,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "Rear speakers",
     .kind = kNumber,
     .setting = "apu.surround",
     .low = 0,
     .high = 2,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "Subwoofer",
     .kind = kNumber,
     .setting = "fromdust.subwoofer_bass",
     .low = 0,
     .high = 2,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
};
inline constexpr Item kMouse[] = {
    {.label = "Mouse moves the Breath", .kind = kToggle, .setting = "fromdust.mouse_cursor"},
    {.label = "Mouse speed",
     .kind = kNumber,
     .setting = "fromdust.mouse_sensitivity",
     .low = 0.1,
     .high = 5,
     .step = 0.1,
     .format = "%.1fx"},
    {.label = "Keyboard and mouse", .kind = kToggle, .setting = "hid.mnk_mode"},
    {.label = "Vibration", .kind = kToggle, .setting = "hid.vibration"},
};
inline constexpr Item kGame[] = {
    {.label = "Skip the intro logos", .kind = kToggle, .setting = "fromdust.skip_intro"},
    {.label = "Skip cinematics", .kind = kToggle, .setting = "fromdust.skip_cinematics"},
    {.label = "Fast forward speed",
     .kind = kNumber,
     .setting = "fromdust.fast_forward_speed",
     .low = 1,
     .high = 16,
     .step = 1,
     .format = "%.0fx"},
    {.label = "Fast forward button", .kind = kList, .setting = "fromdust.fast_forward_button", .choices = kPadButton},
    {.label = "Open the launcher", .kind = kCommand, .text = LauncherText, .run = RunLauncher},
};
inline constexpr Item kCheats[] = {
    {.label = "Last level powers", .kind = kToggle, .setting = "fromdust.all_powers"},
    {.label = "No power cooldown", .kind = kToggle, .setting = "fromdust.no_power_cooldown"},
    {.label = "Instant pickup", .kind = kToggle, .setting = "fromdust.instant_pickup"},
    {.label = "Unlock all levels", .kind = kToggle, .setting = "fromdust.unlock_all_levels"},
};
inline constexpr Item kSaves[] = {
    {.label = "Save slot", .kind = kList, .setting = "fromdust.save_slot", .choices = kSlot, .text = SlotText},
    {.label = "Switch to this slot", .kind = kCommand, .text = SwitchText, .run = RunSwitch},
    {.label = "Backup", .kind = kChoice, .text = BackupText, .step_to = StepBackup},
    {.label = "Restore this backup", .kind = kCommand, .text = RestoreText, .run = RunRestore},
    {.label = "Automatic backups", .kind = kToggle, .setting = "fromdust.auto_backup"},
};
inline constexpr size_t kControlCount = std::size(fromdust_keys::kControls);
inline constexpr size_t kPadCount = [] {
  size_t count = 0;
  for (const auto& control : fromdust_keys::kControls) count += control.pad != nullptr;
  return count;
}();
inline constexpr auto kKeys = [] {
  std::array<Item, kControlCount + 1> items{};
  size_t i = 0;
  for (const auto& control : fromdust_keys::kControls)
    items[i++] = {.label = control.action, .kind = kKey, .setting = control.keybind};
  items[i] = {.label = "Reset all keys", .kind = kCommand, .text = NoText, .run = ResetKeys};
  return items;
}();
inline constexpr auto kPads = [] {
  std::array<Item, kPadCount + 1> items{};
  size_t i = 0;
  for (const auto& control : fromdust_keys::kControls)
    if (control.pad) items[i++] = {.label = control.action, .kind = kPad, .setting = control.setting, .pad = control.pad};
  items[i] = {.label = "Reset all buttons", .kind = kCommand, .text = NoText, .run = ResetPad};
  return items;
}();
// The game's page has a check mark on its first four rows, used or not: keep four items or more.
inline constexpr Category kCategories[] = {{"Display", kDisplay}, {"Graphics", kGraphics}, {"Audio", kAudio},   {"Controls", kMouse},
                                           {"Keyboard", kKeys},   {"Controller", kPads}, {"Game", kGame},
                                           {"Saves", kSaves},     {"Cheats", kCheats}};

inline std::string Text(const Item& item) { return SettingText(item.setting); }

// --- Capture of a new key or button (src/fromdust_remap.cpp)
inline std::string CaptureName(const Item& item) {
  return item.kind == kPad ? std::string("pad:") + item.pad : std::string(item.setting);
}
inline bool Capturing() { return !SettingText("fromdust.capture").empty(); }
inline bool Capturing(const Item& item) {
  return (item.kind == kKey || item.kind == kPad) && SettingText("fromdust.capture") == CaptureName(item);
}

inline std::string KeyName(std::string_view key) {
  static constexpr const char* kNames[][2] = {
      {"LMB", "Left mouse"}, {"RMB", "Right mouse"}, {"MMB", "Middle mouse"}, {"Semicolon", ";"}, {"Quote", "'"},
      {"Comma", "comma"},    {"Period", "."},        {"Slash", "/"},          {"Minus", "-"},     {"Return", "Enter"}};
  for (const auto& name : kNames)
    if (key == name[0]) return name[1];
  return std::string(key);
}
// Index in kControls of a controller item's action.
inline size_t Action(const Item& item) {
  for (size_t i = 0; i < fromdust_keys::kCount; ++i)
    if (item.pad && fromdust_keys::kControls[i].pad && std::string_view(item.pad) == fromdust_keys::kControls[i].pad) return i;
  return 0;
}
inline std::string ControlText(const Item& item) {
  std::string text;
  if (item.kind == kPad) {
    const auto layout = fromdust_keys::ReadLayout([](const char* name) { return SettingText(name); });
    return fromdust_keys::kControls[layout[Action(item)]].button;
  }
  fromdust_keys::ForEach(Text(item), [&](std::string_view key) { text += (text.empty() ? "" : ", ") + KeyName(key); });
  return text.empty() ? "none" : text;
}

inline double Number(const Item& item) { return std::atof(Text(item).c_str()); }

inline bool IsOn(const Item& item) { return Text(item) == "true"; }

// Index of the current value in the choices; -1 for a value set by hand.
inline int Current(const Item& item) {
  const std::string text = Text(item);
  rex::SettingBase* second = Find(item.second);
  if (second && second->GetText() != text) return -1;
  for (size_t i = 0; i < item.choices.size(); ++i)
    if (text == item.choices[i].value) return int(i);
  return -1;
}

inline std::string NumberText(const Item& item, double value) {
  char text[32];
  std::snprintf(text, sizeof(text), item.format, value * item.scale);
  return text;
}

inline bool RestartPending(const Item& item) {
  rex::SettingBase* setting = Find(item.setting);
  rex::SettingBase* second = Find(item.second);
  return (setting && setting->IsRestartPending()) || (second && second->IsRestartPending());
}

// The value as shown next to the label.
inline std::string Shown(const Item& item) {
  if (Capturing(item)) return item.kind == kPad ? "press a button..." : "press a key...";
  if (item.text) return item.text();
  if (item.kind == kKey || item.kind == kPad) return ControlText(item);
  if (item.kind == kToggle) return IsOn(item) ? "On" : "Off";
  if (item.kind == kNumber) return NumberText(item, Number(item));
  const int current = Current(item);
  return current >= 0 ? item.choices[size_t(current)].label : "Custom";
}

// Ticked in the game's page: a toggle that is on, a value that is not "off".
inline bool IsActive(const Item& item) {
  if (item.kind == kKey || item.kind == kPad) return true;
  if (!item.setting) return false;
  if (item.kind == kToggle) return IsOn(item);
  if (item.kind == kNumber) return Number(item) > 0;
  const std::string text = Text(item);
  return !text.empty() && text != "none" && text != "0";
}

// Writes a value (not saved yet). False when nothing changed or the command line holds the setting.
inline bool Set(const Item& item, std::string_view text) {
  bool changed = false;
  for (const char* name : {item.setting, item.second}) {
    rex::SettingBase* setting = Find(name);
    if (!setting || setting->GetText() == text) continue;
    if (setting->SetText(rex::SettingLayer::kRuntime, text)) changed = true;
  }
  return changed;
}

inline bool SetNumber(const Item& item, double value) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.2f", value);
  return Set(item, text);
}

// One step to the next (+1) or previous (-1) value. `wrap`: from the last value to the first (A).
inline std::string Stepped(const Item& item, int direction, bool wrap) {
  if (item.kind == kToggle) return IsOn(item) ? "false" : "true";
  if (item.kind == kList) {
    const int count = int(item.choices.size());
    int next = Current(item) + direction;
    if (next >= count) next = wrap ? 0 : count - 1;
    if (next < 0) next = 0;
    return item.choices[size_t(next)].value;
  }
  double next = std::round(Number(item) / item.step + direction) * item.step;
  if (next > item.high + item.step / 2) next = wrap ? item.low : item.high;
  if (next < item.low) next = item.low;
  char text[32];
  std::snprintf(text, sizeof(text), "%.2f", next);
  return text;
}

}  // namespace fromdust_menu
