// The Recomp Settings menu: an ImGui overlay (F1 by default, ui.bind.recomp) that edits the
// recomp's settings while the game runs and saves them to the config file. The game's own menus
// open it too (src/fromdust_menu_entry.cpp). Keyboard, mouse and controller navigate it. While it
// shows, the game gets no input; the controller is read here through SDL for the menu.
#include "fromdust_menu.h"

#include "fromdust_settings.h"

#include <imgui.h>
#include <rex/app/app.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace {

// Hiding the overlay with its hotkey removes it without OnClose, so "open" means drawn just now.
std::atomic<int64_t> g_last_draw{0};

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

rex::SettingBase* FindSetting(std::string_view name) {
  auto found = rex::GetSettingsRegistry().Find(name);
  return found ? *found : nullptr;
}

std::string GetText(std::string_view name) {
  rex::SettingBase* setting = FindSetting(name);
  return setting ? setting->GetText() : std::string();
}

struct Choice {
  const char* label;
  const char* value;
};

class RecompMenu final : public rex::ui::DialogBase {
 public:
  bool Draw(ImGuiIO& io) override {
    if (first_) {
      first_ = false;
      saved_flags_ = io.ConfigFlags;
      io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
      io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    }
    g_last_draw = NowMs();
    ReadPad(io);
    const ImVec2 size(std::min(620.0f, io.DisplaySize.x - 20), std::min(640.0f, io.DisplaySize.y - 20));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.94f);
    bool open = true;
    if (ImGui::Begin("Recomp Settings", &open,
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoSavedSettings)) {
      if (focus_) {
        ImGui::SetWindowFocus();
        focus_ = false;
      }
      DrawContents();
    }
    ImGui::End();
    if (dirty_ && !ImGui::IsAnyItemActive()) {
      dirty_ = false;
      auto saved = rex::app::SaveSettings();
      status_ = saved ? "Saved to the config file." : "Could not save the config file.";
    }
    if (close_ || !open || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      close_ = false;
      return false;
    }
    return true;
  }

  // No ImGui context is current here: Draw sets up the IO on its first call.
  void OnShow() override {
    focus_ = true;
    first_ = true;
    status_.clear();
    // Buttons held when the menu opens (A from the game's menu) only count after release.
    held_ = ~0u;
  }

  void OnClose() override {
    if (ImGui::GetCurrentContext()) {
      ReleasePadKeys(ImGui::GetIO());
      ImGui::GetIO().ConfigFlags = saved_flags_;
    }
    if (dirty_) {
      dirty_ = false;
      (void)rex::app::SaveSettings();
    }
  }

  bool WantsExclusiveInput() const override { return true; }

 private:
  void DrawContents() {
    ImGui::TextDisabled("F1 or Esc / B closes. Changes apply at once and are saved.");
    ImGui::Spacing();

    if (Header("Display")) {
      Combo("Frame rate", "fromdust.fps",
            {{{"30 (original)", "30"}, {"60", "60"}, {"120", "120"}, {"144", "144"}, {"165", "165"}, {"240", "240"}}});
      Combo("Aspect ratio", "fromdust.aspect_ratio",
            {{{"Auto (follow the window)", "auto"},
              {"16:9", "16:9"},
              {"16:10", "16:10"},
              {"21:9", "21:9"},
              {"32:9", "32:9"},
              {"4:3", "4:3"},
              {"Original", "original"}}});
      Combo("Antialiasing", "gpu.xenos.swap_post_effect",
            {{{"Off", "none"}, {"FXAA", "fxaa"}, {"FXAA extreme", "fxaa_extreme"}}});
      Combo("Texture filtering", "gpu.anisotropic_override",
            {{{"Game default", "-1"}, {"Off", "0"}, {"2x", "2"}, {"4x", "3"}, {"8x", "4"}, {"16x", "5"}}});
      ResolutionScale();
      Check("V-sync", "gpu.vsync");
      Check("Fullscreen", "ui.fullscreen");
    }
    if (Header("Audio")) {
      Percent("Volume", "apu.gain", 0.0, 2.0);
      Check("Mute when the window is in the background", "apu.mute_unfocused");
    }
    if (Header("Controls")) {
      Check("Mouse moves the Breath", "fromdust.mouse_cursor");
      Slider("Mouse speed", "fromdust.mouse_sensitivity", 0.1, 5.0, "%.1fx");
      Check("Keyboard and mouse", "hid.mnk_mode");
      Check("Vibration", "hid.vibration");
    }
    if (Header("Game")) {
      Check("Skip the intro logos", "fromdust.skip_intro");
      Check("Skip cinematics", "fromdust.skip_cinematics");
      Slider("Fast forward speed (hold F6)", "fromdust.fast_forward_speed", 1.0, 16.0, "%.0fx");
      Check("Unlock all levels", "fromdust.unlock_all_levels");
    }
    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::Button("Close")) close_ = true;
    if (!status_.empty()) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", status_.c_str());
    }
  }

  static bool Header(const char* label) {
    return ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen);
  }

  void Changed(rex::SettingBase* setting, std::string_view text) {
    if (setting->GetText() == text) return;
    auto result = setting->SetText(rex::SettingLayer::kRuntime, text);
    if (!result) {
      status_ = "Not changed: " + setting->GetName() + " is set on the command line or locked.";
      return;
    }
    dirty_ = true;
  }

  static void RestartNote(rex::SettingBase* setting) {
    if (setting->IsRestartPending()) {
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "(after restart)");
    }
  }

  static void Label(const char* label) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.0f + 260.0f);
    ImGui::SetNextItemWidth(-FLT_MIN);
  }

  void Combo(const char* label, std::string_view name, std::span<const Choice> choices) {
    rex::SettingBase* setting = FindSetting(name);
    if (!setting) return;
    const std::string current = setting->GetText();
    const char* shown = current.c_str();
    for (const Choice& choice : choices)
      if (current == choice.value) shown = choice.label;
    ImGui::PushID(label);
    Label(label);
    if (ImGui::BeginCombo("##v", shown)) {
      for (const Choice& choice : choices) {
        const bool selected = current == choice.value;
        if (ImGui::Selectable(choice.label, selected)) Changed(setting, choice.value);
        if (selected) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    ImGui::PopID();
  }

  void Combo(const char* label, std::string_view name, std::initializer_list<Choice> choices) {
    Combo(label, name, std::span<const Choice>(choices.begin(), choices.size()));
  }

  void Check(const char* label, std::string_view name) {
    rex::SettingBase* setting = FindSetting(name);
    if (!setting) return;
    bool value = setting->GetText() == "true";
    ImGui::PushID(label);
    Label(label);
    if (ImGui::Checkbox("##v", &value)) Changed(setting, value ? "true" : "false");
    RestartNote(setting);
    ImGui::PopID();
  }

  void Slider(const char* label, std::string_view name, double low, double high, const char* format) {
    rex::SettingBase* setting = FindSetting(name);
    if (!setting) return;
    float value = float(std::atof(setting->GetText().c_str()));
    ImGui::PushID(label);
    Label(label);
    if (ImGui::SliderFloat("##v", &value, float(low), float(high), format, ImGuiSliderFlags_AlwaysClamp)) {
      char text[32];
      std::snprintf(text, sizeof(text), "%.2f", value);
      Changed(setting, text);
    }
    ImGui::PopID();
  }

  void Percent(const char* label, std::string_view name, double low, double high) {
    rex::SettingBase* setting = FindSetting(name);
    if (!setting) return;
    int value = int(std::lround(std::atof(setting->GetText().c_str()) * 100));
    ImGui::PushID(label);
    Label(label);
    if (ImGui::SliderInt("##v", &value, int(low * 100), int(high * 100), "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
      char text[32];
      std::snprintf(text, sizeof(text), "%.2f", value / 100.0);
      Changed(setting, text);
    }
    ImGui::PopID();
  }

  // gpu.resolution_scale_x and _y together (1x to 4x), applies at the next start.
  void ResolutionScale() {
    rex::SettingBase* x = FindSetting("gpu.resolution_scale_x");
    rex::SettingBase* y = FindSetting("gpu.resolution_scale_y");
    if (!x || !y) return;
    static constexpr Choice kScales[] = {{"1x (720p)", "1"}, {"2x (1440p)", "2"}, {"3x (2160p)", "3"}, {"4x", "4"}};
    const std::string current = x->GetText() == y->GetText() ? x->GetText() : std::string();
    const char* shown = current.empty() ? "Custom" : current.c_str();
    for (const Choice& choice : kScales)
      if (current == choice.value) shown = choice.label;
    ImGui::PushID("scale");
    Label("Internal resolution");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (x->IsRestartPending() || y->IsRestartPending() ? 130 : 0));
    if (ImGui::BeginCombo("##v", shown)) {
      for (const Choice& choice : kScales) {
        const bool selected = current == choice.value;
        if (ImGui::Selectable(choice.label, selected)) {
          Changed(x, choice.value);
          Changed(y, choice.value);
        }
        if (selected) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    RestartNote(x->IsRestartPending() ? x : y);
    ImGui::PopID();
  }

  // The controller, read through SDL (the game's input is blocked while the menu shows).
  void ReadPad(ImGuiIO& io) {
    if (!pad_init_) {
      pad_init_ = true;
      pad_ok_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    }
    if (!pad_ok_) return;
    SDL_UpdateGamepads();
    if (pad_ && !SDL_GamepadConnected(pad_)) {
      SDL_CloseGamepad(pad_);
      pad_ = nullptr;
    }
    if (!pad_) {
      int count = 0;
      if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        if (count > 0) pad_ = SDL_OpenGamepad(ids[0]);
        SDL_free(ids);
      }
      if (!pad_) return;
    }
    struct Map {
      SDL_GamepadButton button;
      ImGuiKey key;
    };
    static constexpr Map kMap[] = {
        {SDL_GAMEPAD_BUTTON_DPAD_UP, ImGuiKey_GamepadDpadUp},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, ImGuiKey_GamepadDpadDown},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, ImGuiKey_GamepadDpadLeft},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, ImGuiKey_GamepadDpadRight},
        {SDL_GAMEPAD_BUTTON_SOUTH, ImGuiKey_GamepadFaceDown},
        {SDL_GAMEPAD_BUTTON_EAST, ImGuiKey_GamepadFaceRight},
        {SDL_GAMEPAD_BUTTON_WEST, ImGuiKey_GamepadFaceLeft},
        {SDL_GAMEPAD_BUTTON_NORTH, ImGuiKey_GamepadFaceUp},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, ImGuiKey_GamepadL1},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, ImGuiKey_GamepadR1},
        {SDL_GAMEPAD_BUTTON_START, ImGuiKey_GamepadStart},
        {SDL_GAMEPAD_BUTTON_BACK, ImGuiKey_GamepadBack},
    };
    uint32_t down = 0;
    for (size_t i = 0; i < std::size(kMap); ++i)
      if (SDL_GetGamepadButton(pad_, kMap[i].button)) down |= 1u << i;
    held_ &= down;  // a button held since the menu opened counts after its release
    for (size_t i = 0; i < std::size(kMap); ++i) {
      const bool now = (down & ~held_) >> i & 1;
      if (now != bool(sent_ >> i & 1)) io.AddKeyEvent(kMap[i].key, now);
    }
    const uint32_t pressed = down & ~held_ & ~sent_;
    sent_ = down & ~held_;
    // B or Start closes the menu when nothing is open inside it.
    if ((pressed & (1u << 5 | 1u << 10)) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) close_ = true;
    // Left stick as the D pad.
    const float lx = SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
    const float ly = SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickLeft, lx < -0.3f, std::max(0.0f, -lx));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, lx > 0.3f, std::max(0.0f, lx));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickUp, ly < -0.3f, std::max(0.0f, -ly));
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickDown, ly > 0.3f, std::max(0.0f, ly));
  }

  void ReleasePadKeys(ImGuiIO& io) {
    static constexpr ImGuiKey kKeys[] = {
        ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight,
        ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadFaceRight, ImGuiKey_GamepadFaceLeft, ImGuiKey_GamepadFaceUp,
        ImGuiKey_GamepadL1, ImGuiKey_GamepadR1, ImGuiKey_GamepadStart, ImGuiKey_GamepadBack,
        ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight, ImGuiKey_GamepadLStickUp,
        ImGuiKey_GamepadLStickDown};
    for (ImGuiKey key : kKeys) io.AddKeyEvent(key, false);
    sent_ = 0;
  }

  bool focus_ = false;
  bool first_ = false;
  bool close_ = false;
  bool dirty_ = false;
  std::string status_;
  ImGuiConfigFlags saved_flags_ = 0;
  bool pad_init_ = false;
  bool pad_ok_ = false;
  SDL_Gamepad* pad_ = nullptr;
  uint32_t held_ = 0;
  uint32_t sent_ = 0;
};

std::unique_ptr<rex::ui::IDialog> MakeRecompMenu(rex::ui::IUISystem&) { return std::make_unique<RecompMenu>(); }

constexpr rex::ui::OverlayConfig kOverlays[] = {
    {kRecompMenuName, {rex::VirtualKey::kF1}, MakeRecompMenu},
};

}  // namespace

rex::Result<void> AddRecompMenu(rex::ui::IUISystem& ui) { return ui.AddOverlays(kOverlays); }

bool RecompMenuOpen() { return NowMs() - g_last_draw.load() < 250; }
