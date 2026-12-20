// Remapping of keys and controller buttons, for both menus.
//
// A menu starts a capture by setting fromdust.capture to the keybind setting ("hid.keybind_a") or to
// "pad:" and the button ("pad:a"); it is empty again when the capture is over. Meanwhile the game gets
// no input. A key or button that another action had is swapped, so no action is left without one.
//
// Keys are the SDK's hid.keybind_* settings. Controller buttons are remapped in SDL's mapping of the
// controller, under the SDK's input driver, so the keyboard (which the SDK merges with the pad) keeps
// its own layout. fromdust.pad_buttons holds the remap.
//
// FROMDUST_TEST_PAD=<file> adds a virtual controller; the file lists the buttons it holds (tests).
#define _CRT_SECURE_NO_WARNINGS
#include "fromdust_remap.h"

#include "fromdust_keys.h"
#include "fromdust_settings.h"

#include <rex/app/app.h>
#include <rex/hid/binding.h>
#include <rex/hid/input_system.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace fromdust_keys;

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kPatience = std::chrono::seconds(8);

std::string Get(const char* name) {
  auto found = rex::GetSettingsRegistry().Find(name);
  return found ? (*found)->GetText() : std::string();
}
void Set(const char* name, const std::string& text) {
  (void)rex::GetSettingsRegistry().SetText(rex::SettingLayer::kRuntime, name, text);
}

// --- Keys

void BindKey(const std::string& setting, const std::string& key) {
  std::string old;
  ForEach(Get(setting.c_str()), [&](std::string_view item) { if (old.empty()) old = item; });
  for (const Control& control : kControls) {
    if (setting == control.keybind) continue;
    const std::string text = Get(control.keybind);
    std::string rest;
    bool had = false;
    ForEach(text, [&](std::string_view item) {
      if (item == key) had = true;
      else rest += (rest.empty() ? "" : ",") + std::string(item);
    });
    if (had) Set(control.keybind, rest.empty() ? old : rest);
  }
  Set(setting.c_str(), key);
}

// --- Controller

const Control* PadControl(std::string_view pad) {
  for (const Control& control : kControls)
    if (control.pad && pad == control.pad) return &control;
  return nullptr;
}

void BindPad(const std::string& pad, const std::string& physical) {
  const std::string map = Get("fromdust.pad_buttons"), old = Physical(map, pad);
  std::string next;
  for (const Control& control : kControls) {
    if (!control.pad) continue;
    std::string now = Physical(map, control.pad);
    if (pad == control.pad) now = physical;
    else if (now == physical) now = old;
    if (now != control.pad) next += (next.empty() ? "" : ",") + std::string(control.pad) + "=" + now;
  }
  Set("fromdust.pad_buttons", next);
}

// SDL's mapping is "guid,name,a:b0,b:b1,lefttrigger:a4,...": each button gets the source of the one that
// acts as it.
std::string Remapped(const std::string& original, const std::string& map) {
  std::map<std::string, std::string, std::less<>> sources;
  std::vector<std::string> items;
  ForEach(original, [&](std::string_view item) {
    items.emplace_back(item);
    if (const size_t at = item.find(':'); at != std::string_view::npos) sources[std::string(item.substr(0, at))] = item.substr(at + 1);
  });
  std::string text;
  for (size_t i = 0; i < items.size(); ++i) {
    const size_t at = items[i].find(':');
    const std::string name = items[i].substr(0, at);
    if (i >= 2 && at != std::string::npos && PadControl(name)) continue;  // written below
    text += items[i] + ",";
  }
  for (const Control& control : kControls) {
    if (!control.pad) continue;
    const auto source = sources.find(Physical(map, control.pad));
    if (source != sources.end()) text += std::string(control.pad) + ":" + source->second + ",";
  }
  return text;
}

void ApplyPads() {
  static std::map<std::string, std::string> originals;  // by controller model
  static std::map<SDL_JoystickID, std::string> applied;
  if (!SDL_WasInit(SDL_INIT_GAMEPAD)) return;
  const std::string map = Get("fromdust.pad_buttons");
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  for (int i = 0; ids && i < count; ++i) {
    const auto done = applied.find(ids[i]);
    if (done != applied.end() ? done->second == map : map.empty()) continue;
    char guid[33];
    SDL_GUIDToString(SDL_GetGamepadGUIDForID(ids[i]), guid, sizeof(guid));
    if (!originals.contains(guid)) {
      char* mapping = SDL_GetGamepadMappingForID(ids[i]);
      if (!mapping) continue;
      originals[guid] = mapping;
      SDL_free(mapping);
    }
    if (!SDL_SetGamepadMapping(ids[i], Remapped(originals[guid], map).c_str()))
      std::fprintf(stderr, "controller remap: %s\n", SDL_GetError());
    applied[ids[i]] = map;
  }
  SDL_free(ids);
}

// The buttons held on the controllers, by their own names (before the remap), as kControls bits.
uint32_t HeldPad() {
  static constexpr struct {
    const char* name;
    SDL_GamepadButton button;
  } kButtons[] = {
      {"a", SDL_GAMEPAD_BUTTON_SOUTH},          {"b", SDL_GAMEPAD_BUTTON_EAST},
      {"x", SDL_GAMEPAD_BUTTON_WEST},           {"y", SDL_GAMEPAD_BUTTON_NORTH},
      {"leftshoulder", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {"rightshoulder", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
      {"dpup", SDL_GAMEPAD_BUTTON_DPAD_UP},     {"dpdown", SDL_GAMEPAD_BUTTON_DPAD_DOWN},
      {"dpleft", SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {"dpright", SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
      {"start", SDL_GAMEPAD_BUTTON_START},      {"back", SDL_GAMEPAD_BUTTON_BACK},
      {"leftstick", SDL_GAMEPAD_BUTTON_LEFT_STICK}, {"rightstick", SDL_GAMEPAD_BUTTON_RIGHT_STICK},
  };
  uint32_t held = 0;
  const std::string map = Get("fromdust.pad_buttons");
  const auto add = [&](std::string_view pad) {
    const std::string physical = Physical(map, pad);
    for (size_t i = 0; i < std::size(kControls); ++i)
      if (kControls[i].pad && physical == kControls[i].pad) held |= 1u << i;
  };
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  for (int i = 0; ids && i < count; ++i) {
    SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);  // opened by the SDK's driver
    if (!pad) continue;
    for (const auto& button : kButtons)
      if (SDL_GetGamepadButton(pad, button.button)) add(button.name);
    if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) add("lefttrigger");
    if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) add("righttrigger");
  }
  SDL_free(ids);
  return held;
}

// --- Capture

struct Capture {
  std::string target;  // what fromdust.capture says
  std::unique_ptr<rex::hid::IKeyCapture> keys;
  rex::KeyModifiers modifiers = rex::KeyModifiers::kNone;
  uint32_t held = 0;      // pad buttons at the last look
  uint32_t pressed = 0;   // the one that was chosen, until its release
  Clock::time_point started;
};
std::optional<Capture> g_capture;

void Finish() {
  g_capture.reset();
  if (rex::hid::IInputSystem* input = REX_INPUT()) input->ReleaseUIBlock();
  Set("fromdust.capture", "");
  (void)rex::app::SaveSettings();
}

void Begin(rex::hid::IInputSystem& input, const std::string& target) {
  input.AcquireUIBlock();
  g_capture.emplace();
  g_capture->target = target;
  g_capture->started = Clock::now();
  g_capture->held = ~0u;  // buttons held now count after their release
  g_capture->modifiers = input.GetModifiers();
  if (!target.starts_with("pad:")) {
    g_capture->keys = input.CreateKeyCapture({});
    g_capture->keys->Begin();
  }
}

void StepKeys(rex::hid::IInputSystem& input) {
  Capture& capture = *g_capture;
  if (const auto source = capture.keys->Poll()) {
    if (source->type != rex::InputSourceType::kKey) return capture.keys->Begin();  // the wheel: not for buttons
    rex::InputSource key = *source;
    key.modifiers = rex::KeyModifiers::kNone;
    if (const std::string text = input.InputSourceToString(key); !text.empty()) BindKey(capture.target, text);
    return Finish();
  }
  if (capture.keys->WasCanceled()) return Finish();
  if (capture.keys->IsPending()) return;
  // Shift, Ctrl and Alt on their own: the capture leaves them out.
  const rex::KeyModifiers now = input.GetModifiers();
  if (now == rex::KeyModifiers::kNone && capture.modifiers != now) {
    const char* name = capture.modifiers == rex::KeyModifiers::kShift  ? "Shift"
                       : capture.modifiers == rex::KeyModifiers::kCtrl ? "Ctrl"
                       : capture.modifiers == rex::KeyModifiers::kAlt  ? "Alt"
                                                                       : nullptr;
    if (name && input.ParseInputSource(name)) {
      BindKey(capture.target, name);
      return Finish();
    }
  }
  capture.modifiers = now;
}

void StepPad() {
  Capture& capture = *g_capture;
  const uint32_t now = HeldPad();
  if (capture.pressed) {
    if (now & capture.pressed) return;
    for (size_t i = 0; i < std::size(kControls); ++i)
      if (capture.pressed == 1u << i) BindPad(capture.target.substr(4), kControls[i].pad);
    return Finish();
  }
  const uint32_t fresh = now & ~capture.held;
  capture.pressed = fresh & (~fresh + 1);
  capture.held = now;
}

// --- Test controller

void TestPad() {
  static const char* path = std::getenv("FROMDUST_TEST_PAD");
  static SDL_Joystick* joystick = nullptr;
  if (!path || !*path || !SDL_WasInit(SDL_INIT_GAMEPAD)) return;
  if (!joystick) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "Test Pad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    joystick = id ? SDL_OpenJoystick(id) : nullptr;
    std::fprintf(stderr, "test pad: %s\n", joystick ? "attached" : SDL_GetError());
    if (!joystick) return path = nullptr, void();
  }
  std::string held, word;
  for (std::ifstream file(path); file >> word;) held += " " + word + " ";
  const auto has = [&](const char* name) { return held.find(std::string(" ") + name + " ") != std::string::npos; };
  for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) {
    const char* name = SDL_GetGamepadStringForButton(SDL_GamepadButton(i));
    SDL_SetJoystickVirtualButton(joystick, i, name && has(name));
  }
  SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, has("lefttrigger") ? 32767 : -32768);
  SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, has("righttrigger") ? 32767 : -32768);
}

void Step() {
  TestPad();
  ApplyPads();
  rex::hid::IInputSystem* input = REX_INPUT();
  if (!input) return;
  const std::string target = Get("fromdust.capture");
  if (!g_capture) {
    if (!target.empty()) Begin(*input, target);
    return;
  }
  if (target != g_capture->target || Clock::now() - g_capture->started > kPatience) return Finish();
  if (g_capture->keys) StepKeys(*input);
  else StepPad();
}

}  // namespace

void TickFromdustRemap() {
  static std::atomic<bool> queued{false};
  rex::ui::IUISystem* ui = REX_UI();
  if (!ui || queued.exchange(true)) return;
  ui->PostTask([] {
    queued = false;
    Step();
  });
}
