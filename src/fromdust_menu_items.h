// What Recomp Settings lists: one table for the page in the game's own menus
// (src/fromdust_menu_page.cpp) and the F1 overlay (src/fromdust_menu.cpp). Every item reads and
// writes the SDK's settings registry, so there is no second copy of a value.
#pragma once

#include <rex/settings_registry.h>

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
  enum class Kind { kToggle, kList, kNumber };
  const char* label;
  Kind kind;
  const char* setting;
  const char* second = nullptr;       // set together with `setting` (resolution scale x and y)
  std::span<const Choice> choices{};  // kList
  double low = 0, high = 0, step = 0;  // kNumber
  double scale = 1;                    // shown = value * scale
  const char* format = "%.0f";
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
inline constexpr Item kAudioControls[] = {
    {.label = "Volume",
     .kind = kNumber,
     .setting = "apu.gain",
     .low = 0,
     .high = 2,
     .step = 0.1,
     .scale = 100,
     .format = "%.0f%%"},
    {.label = "Mute in the background", .kind = kToggle, .setting = "apu.mute_unfocused"},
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
};
inline constexpr Item kCheats[] = {
    {.label = "Last level powers", .kind = kToggle, .setting = "fromdust.all_powers"},
    {.label = "No power cooldown", .kind = kToggle, .setting = "fromdust.no_power_cooldown"},
    {.label = "Instant pickup", .kind = kToggle, .setting = "fromdust.instant_pickup"},
    {.label = "Unlock all levels", .kind = kToggle, .setting = "fromdust.unlock_all_levels"},
};
// The game's page has a check mark on its first four rows, used or not: keep four items or more.
inline constexpr Category kCategories[] = {
    {"Display", kDisplay}, {"Audio and controls", kAudioControls}, {"Game", kGame}, {"Cheats", kCheats}};

inline rex::SettingBase* Find(const char* name) {
  if (!name) return nullptr;
  auto found = rex::GetSettingsRegistry().Find(name);
  return found ? *found : nullptr;
}

inline std::string Text(const Item& item) {
  rex::SettingBase* setting = Find(item.setting);
  return setting ? setting->GetText() : std::string();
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
  if (item.kind == kToggle) return IsOn(item) ? "On" : "Off";
  if (item.kind == kNumber) return NumberText(item, Number(item));
  const int current = Current(item);
  return current >= 0 ? item.choices[size_t(current)].label : "Custom";
}

// Ticked in the game's page: a toggle that is on, a value that is not "off".
inline bool IsActive(const Item& item) {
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
