// The controls: what each button does in From Dust, its default keys, and the controller
// layout. Used by src/main.cpp (defaults), src/fromdust_remap.cpp and both menus.
#pragma once

#include <array>
#include <iterator>
#include <string>
#include <string_view>

namespace fromdust_keys {

struct Control {
  const char* action;   // in the menus
  const char* keybind;  // the SDK's setting for the keyboard and mouse
  const char* keys;     // our default, laid out for From Dust (Help & Options > Controls)
  const char* pad;      // SDL's mapping name of the button, null for sticks
  const char* button;   // the button's name
  const char* name;     // its name in FromDust.ini and the launcher (recomp-hub.toml)
  const char* setting;  // fromdust.pad_<name>: the button that the action is on
};

inline constexpr Control kControls[] = {
    {"Absorb", "hid.keybind_left_trigger", "LMB,I", "lefttrigger", "LT", "lt", "fromdust.pad_lt"},
    {"Release", "hid.keybind_right_trigger", "RMB,O", "righttrigger", "RT", "rt", "fromdust.pad_rt"},
    {"Select / call the men", "hid.keybind_a", "Semicolon,Space", "a", "A", "a", "fromdust.pad_a"},
    {"Cancel / back", "hid.keybind_b", "Quote,Backspace", "b", "B", "b", "fromdust.pad_b"},
    {"Faster Breath", "hid.keybind_x", "Shift,L", "x", "X", "x", "fromdust.pad_x"},
    {"Y button", "hid.keybind_y", "P", "y", "Y", "y", "fromdust.pad_y"},
    {"Zoom on a man", "hid.keybind_left_shoulder", "Q", "leftshoulder", "LB", "lb", "fromdust.pad_lb"},
    {"Global view", "hid.keybind_right_shoulder", "E", "rightshoulder", "RB", "rb", "fromdust.pad_rb"},
    {"Power up", "hid.keybind_dpad_up", "1,Shift+Up", "dpup", "D-pad up", "dpad_up", "fromdust.pad_dpad_up"},
    {"Power right", "hid.keybind_dpad_right", "2,Shift+Right", "dpright", "D-pad right", "dpad_right", "fromdust.pad_dpad_right"},
    {"Power down", "hid.keybind_dpad_down", "3,Shift+Down", "dpdown", "D-pad down", "dpad_down", "fromdust.pad_dpad_down"},
    {"Power left", "hid.keybind_dpad_left", "4,Shift+Left", "dpleft", "D-pad left", "dpad_left", "fromdust.pad_dpad_left"},
    {"Pause", "hid.keybind_start", "X,Return", "start", "Start", "start", "fromdust.pad_start"},
    {"Memory of the Tribe", "hid.keybind_back", "Z,Tab", "back", "Back", "back", "fromdust.pad_back"},
    {"Left stick press", "hid.keybind_lstick_press", "F", "leftstick", "Left stick press", "ls", "fromdust.pad_ls"},
    {"Right stick press", "hid.keybind_rstick_press", "K", "rightstick", "Right stick press", "rs", "fromdust.pad_rs"},
    {"Move up", "hid.keybind_lstick_up", "W", nullptr, nullptr, nullptr, nullptr},
    {"Move down", "hid.keybind_lstick_down", "S", nullptr, nullptr, nullptr, nullptr},
    {"Move left", "hid.keybind_lstick_left", "A", nullptr, nullptr, nullptr, nullptr},
    {"Move right", "hid.keybind_lstick_right", "D", nullptr, nullptr, nullptr, nullptr},
    {"Camera up", "hid.keybind_rstick_up", "Up", nullptr, nullptr, nullptr, nullptr},
    {"Camera down", "hid.keybind_rstick_down", "Down", nullptr, nullptr, nullptr, nullptr},
    {"Camera left", "hid.keybind_rstick_left", "Left", nullptr, nullptr, nullptr, nullptr},
    {"Camera right", "hid.keybind_rstick_right", "Right", nullptr, nullptr, nullptr, nullptr},
};

// Calls f with each item of a comma separated list.
template <typename F>
void ForEach(std::string_view list, F f) {
  while (!list.empty()) {
    const size_t comma = list.find(',');
    if (const std::string_view item = list.substr(0, comma); !item.empty()) f(item);
    if (comma == std::string_view::npos) break;
    list.remove_prefix(comma + 1);
  }
}

// The button each action is on, as an index of kControls, from the fromdust.pad_* settings. Several
// actions may share a button (the launcher allows it). `get` reads a setting.
inline constexpr size_t kCount = std::size(kControls);
using Layout = std::array<size_t, kCount>;
template <typename F>
Layout ReadLayout(F get) {
  Layout layout{};
  for (size_t i = 0; i < kCount; ++i) {
    layout[i] = i;
    if (!kControls[i].pad) continue;
    const std::string text = get(kControls[i].setting);
    for (size_t j = 0; j < kCount; ++j)
      if (kControls[j].pad && text == kControls[j].name) layout[i] = j;
  }
  return layout;
}

}  // namespace fromdust_keys
