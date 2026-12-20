// The controls: what each button does in From Dust, its default keys, and the saved controller
// remap. Used by src/main.cpp (defaults), src/fromdust_remap.cpp and both menus.
#pragma once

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
};

inline constexpr Control kControls[] = {
    {"Absorb", "hid.keybind_left_trigger", "LMB,I", "lefttrigger", "LT"},
    {"Release", "hid.keybind_right_trigger", "RMB,O", "righttrigger", "RT"},
    {"Select / call the men", "hid.keybind_a", "Semicolon,Space", "a", "A"},
    {"Cancel / back", "hid.keybind_b", "Quote,Backspace", "b", "B"},
    {"Faster Breath", "hid.keybind_x", "Shift,L", "x", "X"},
    {"Y button", "hid.keybind_y", "P", "y", "Y"},
    {"Zoom on a man", "hid.keybind_left_shoulder", "Q", "leftshoulder", "LB"},
    {"Global view", "hid.keybind_right_shoulder", "E", "rightshoulder", "RB"},
    {"Power up", "hid.keybind_dpad_up", "1,Shift+Up", "dpup", "D-pad up"},
    {"Power right", "hid.keybind_dpad_right", "2,Shift+Right", "dpright", "D-pad right"},
    {"Power down", "hid.keybind_dpad_down", "3,Shift+Down", "dpdown", "D-pad down"},
    {"Power left", "hid.keybind_dpad_left", "4,Shift+Left", "dpleft", "D-pad left"},
    {"Pause", "hid.keybind_start", "X,Return", "start", "Start"},
    {"Memory of the Tribe", "hid.keybind_back", "Z,Tab", "back", "Back"},
    {"Left stick press", "hid.keybind_lstick_press", "F", "leftstick", "Left stick press"},
    {"Right stick press", "hid.keybind_rstick_press", "K", "rightstick", "Right stick press"},
    {"Move up", "hid.keybind_lstick_up", "W", nullptr, nullptr},
    {"Move down", "hid.keybind_lstick_down", "S", nullptr, nullptr},
    {"Move left", "hid.keybind_lstick_left", "A", nullptr, nullptr},
    {"Move right", "hid.keybind_lstick_right", "D", nullptr, nullptr},
    {"Camera up", "hid.keybind_rstick_up", "Up", nullptr, nullptr},
    {"Camera down", "hid.keybind_rstick_down", "Down", nullptr, nullptr},
    {"Camera left", "hid.keybind_rstick_left", "Left", nullptr, nullptr},
    {"Camera right", "hid.keybind_rstick_right", "Right", nullptr, nullptr},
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

// The button on the controller that acts as `pad`, from fromdust.pad_buttons ("a=b,b=a": the buttons
// that are not themselves).
inline std::string Physical(std::string_view map, std::string_view pad) {
  std::string found(pad);
  ForEach(map, [&](std::string_view pair) {
    const size_t at = pair.find('=');
    if (at != std::string_view::npos && pair.substr(0, at) == pad) found = pair.substr(at + 1);
  });
  return found;
}

}  // namespace fromdust_keys
