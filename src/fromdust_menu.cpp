// The Recomp Settings menu: an ImGui overlay (F1 by default, ui.bind.recomp) that edits the
// recomp's settings while the game runs and saves them to the config file. The same settings are in
// the game's own menus (src/fromdust_menu_page.cpp); both list src/fromdust_menu_items.h. Keyboard,
// mouse and controller navigate it. While it shows, the game gets no input; the controller is read
// here through SDL for the menu.
#include "fromdust_menu.h"

#include "fromdust_menu_items.h"

#include <imgui.h>
#include <rex/app/app.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace {

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

namespace menu = fromdust_menu;

// The launcher's look ([theme] in recomp-hub.toml) for as long as it lives; the SDK's own windows keep theirs.
class LauncherLook {
 public:
  LauncherLook() : saved_(ImGui::GetStyle()) {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 10;
    style.FrameRounding = style.GrabRounding = style.PopupRounding = style.ScrollbarRounding = 6;
    style.WindowPadding = ImVec2(18, 14);
    style.FramePadding = ImVec2(8, 5);
    style.WindowBorderSize = 1;
    style.FrameBorderSize = 0;
    const auto bone = [](float alpha) { return ImVec4(0.89f, 0.85f, 0.75f, alpha); };
    const auto night = [](float light, float alpha) { return ImVec4(0.08f * light, 0.12f * light, 0.21f * light, alpha); };
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = ImVec4(0.95f, 0.96f, 0.98f, 1);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.62f, 0.66f, 0.73f, 1);
    colors[ImGuiCol_WindowBg] = colors[ImGuiCol_PopupBg] = night(0.55f, 0.97f);
    colors[ImGuiCol_Border] = colors[ImGuiCol_Separator] = bone(0.18f);
    colors[ImGuiCol_TitleBg] = colors[ImGuiCol_TitleBgActive] = night(1, 1);
    colors[ImGuiCol_FrameBg] = colors[ImGuiCol_Button] = night(1.3f, 1);
    colors[ImGuiCol_FrameBgHovered] = colors[ImGuiCol_ButtonHovered] = night(1.9f, 1);
    colors[ImGuiCol_FrameBgActive] = colors[ImGuiCol_ButtonActive] = night(2.4f, 1);
    colors[ImGuiCol_Header] = night(1.6f, 1);
    colors[ImGuiCol_HeaderHovered] = night(2.1f, 1);
    colors[ImGuiCol_HeaderActive] = night(2.5f, 1);
    colors[ImGuiCol_CheckMark] = colors[ImGuiCol_SliderGrabActive] = colors[ImGuiCol_NavCursor] = bone(1);
    colors[ImGuiCol_SliderGrab] = bone(0.75f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_ScrollbarGrab] = bone(0.25f);
    colors[ImGuiCol_ScrollbarGrabHovered] = colors[ImGuiCol_ScrollbarGrabActive] = bone(0.5f);
  }
  ~LauncherLook() { ImGui::GetStyle() = saved_; }

 private:
  ImGuiStyle saved_;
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
    ReadPad(io);
    const ImVec2 size(std::min(620.0f, io.DisplaySize.x - 20), std::min(640.0f, io.DisplaySize.y - 20));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    const LauncherLook look;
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
    // Keyboard navigation makes ImGui take every key while the menu is open, so the SDK's hotkey never
    // sees the second F1. The press that opened the menu can still arrive here: not that one.
    const bool f1 = ImGui::IsKeyPressed(ImGuiKey_F1, false) && NowMs() - shown_ > 250;
    // While a control waits for its new key, keys mean nothing to the menu, also just after it.
    if (menu::Capturing()) captured_ = NowMs();
    const bool capturing = NowMs() - captured_ < 250;
    if (capturing) {
      io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
      close_ = false;
      return true;
    }
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    if (close_ || !open || f1 || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      close_ = false;
      return false;
    }
    return true;
  }

  // No ImGui context is current here: Draw sets up the IO on its first call.
  void OnShow() override {
    focus_ = true;
    first_ = true;
    shown_ = NowMs();
    status_.clear();
    sure_ = nullptr;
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
    for (const menu::Category& category : menu::kCategories) {
      if (!ImGui::CollapsingHeader(category.label, ImGuiTreeNodeFlags_DefaultOpen)) continue;
      ImGui::PushID(category.label);
      if (category.items.data() == menu::kPads.data()) DrawController(category.items);
      if (category.items.data() == menu::kPads.data()) lit_ = nullptr;
      for (const menu::Item& item : category.items) {
        if (item.setting && !menu::Find(item.setting)) continue;
        ImGui::PushID(item.label);
        DrawItem(item);
        ImGui::PopID();
      }
      ImGui::PopID();
    }
    lit_shown_ = lit_;
    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::Button("Close")) close_ = true;
    if (!status_.empty()) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", status_.c_str());
    }
  }

  // The controller with the action of each button, like the launcher's Controller buttons page. The
  // button of the row under the mouse or the focus is lit. A press on a label changes its action.
  void DrawController(std::span<const menu::Item> items) {
    namespace keys = fromdust_keys;
    struct Spot {
      const char* name;  // as in kControls
      float x, y;        // on the picture, 0 to 1
      bool left;         // side of its label
      int row;
      float w, h;        // half size; h 0 = round
    };
    static constexpr Spot kSpots[] = {
        {"lt", 0.24f, 0.07f, true, 0, 26, 9},          {"rt", 0.76f, 0.07f, false, 0, 26, 9},
        {"lb", 0.24f, 0.19f, true, 1, 32, 7},          {"rb", 0.76f, 0.19f, false, 1, 32, 7},
        {"back", 0.43f, 0.38f, true, 2, 8, 0},         {"start", 0.57f, 0.38f, false, 2, 8, 0},
        {"ls", 0.25f, 0.41f, true, 3, 19, 0},          {"y", 0.75f, 0.32f, false, 3, 10, 0},
        {"dpad_up", 0.38f, 0.55f, true, 4, 7, 8},      {"x", 0.68f, 0.43f, false, 4, 10, 0},
        {"dpad_left", 0.32f, 0.64f, true, 5, 8, 7},    {"b", 0.82f, 0.43f, false, 5, 10, 0},
        {"dpad_right", 0.44f, 0.64f, true, 6, 8, 7},   {"a", 0.75f, 0.54f, false, 6, 10, 0},
        {"dpad_down", 0.38f, 0.73f, true, 7, 7, 8},    {"rs", 0.62f, 0.64f, false, 7, 19, 0},
    };
    const keys::Layout layout = keys::ReadLayout([](const char* name) { return menu::SettingText(name); });
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, row = ImGui::GetFrameHeight() + 3, height = row * 8;
    const float side = std::min(190.0f, width * 0.32f);  // room for the labels
    const ImVec2 pic(at.x + side, at.y), size(width - side * 2, height);
    const auto point = [&](float x, float y) { return ImVec2(pic.x + size.x * x, pic.y + size.y * y); };
    const ImU32 body = ImGui::GetColorU32(ImVec4(0.15f, 0.20f, 0.32f, 1)), edge = ImGui::GetColorU32(ImVec4(0.89f, 0.85f, 0.75f, 0.45f));
    const ImU32 plain = ImGui::GetColorU32(ImVec4(0.27f, 0.34f, 0.50f, 1)), lit = ImGui::GetColorU32(ImGuiCol_CheckMark);
    const ImU32 line = ImGui::GetColorU32(ImVec4(0.89f, 0.85f, 0.75f, 0.22f));

    // Body: two grips and the middle, as one outline.
    static constexpr float kBody[][2] = {{0.18f, 0.22f}, {0.50f, 0.27f}, {0.82f, 0.22f}, {0.93f, 0.40f}, {0.99f, 0.78f},
                                         {0.95f, 0.98f}, {0.87f, 0.98f}, {0.74f, 0.80f}, {0.50f, 0.82f}, {0.26f, 0.80f},
                                         {0.13f, 0.98f}, {0.05f, 0.98f}, {0.01f, 0.78f}, {0.07f, 0.40f}};
    constexpr int kCorners = int(std::size(kBody));
    for (int i = 0; i < kCorners; ++i) {
      const auto corner = [&](int k) { return point(kBody[(k + kCorners) % kCorners][0], kBody[(k + kCorners) % kCorners][1]); };
      const auto middle = [&](int k) { const ImVec2 a = corner(k), b = corner(k + 1); return ImVec2((a.x + b.x) / 2, (a.y + b.y) / 2); };
      if (i == 0) draw.PathLineTo(middle(-1));
      draw.PathBezierQuadraticCurveTo(corner(i), middle(i), 10);
    }
    const ImVector<ImVec2> outline = draw._Path;
    draw.PathFillConcave(body);
    draw.AddPolyline(outline.Data, outline.Size, edge, ImDrawFlags_Closed, 1.5f);

    for (const Spot& spot : kSpots) {
      size_t button = 0;
      while (std::string_view(keys::kControls[button].name ? keys::kControls[button].name : "") != spot.name) ++button;
      std::string actions;
      const menu::Item* first = nullptr;
      bool on = lit_shown_ && layout[menu::Action(*lit_shown_)] == button;
      for (const menu::Item& item : items) {
        if (item.kind != menu::kPad || layout[menu::Action(item)] != button) continue;
        if (!first) first = &item;
        actions += (actions.empty() ? "" : ", ") + std::string(menu::Capturing(item) ? "press a button..." : item.label);
        if (menu::Capturing(item)) on = true;
      }
      // Label.
      ImGui::SetCursorScreenPos(ImVec2(spot.left ? at.x : at.x + width - side, at.y + row * spot.row));
      const std::string label = actions.empty() ? "(nothing)" : actions;
      ImGui::PushID(spot.name);
      ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(spot.left ? 1.0f : 0.0f, 0.5f));
      if (!first) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
      if (ImGui::Button(label.c_str(), ImVec2(side - 6, 0)) && first && !menu::Capturing())
        menu::SetSetting("fromdust.capture", menu::CaptureName(*first));
      if (!first) ImGui::PopStyleColor();
      ImGui::PopStyleVar();
      const bool pointed = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
      if (pointed && ImGui::CalcTextSize(label.c_str()).x > side - 6 - ImGui::GetStyle().FramePadding.x * 2)
        ImGui::SetTooltip("%s: %s", keys::kControls[button].button, label.c_str());
      ImGui::PopID();
      on = on || pointed;
      // Line from the label, then the button.
      const ImVec2 c = point(spot.x, spot.y);
      const ImVec2 from(spot.left ? pic.x - 4 : pic.x + size.x + 4, at.y + row * spot.row + ImGui::GetFrameHeight() / 2);
      draw.AddLine(from, c, on ? lit : line, on ? 2.0f : 1.0f);
      const ImU32 fill = on ? lit : plain;
      if (spot.h > 0) {
        draw.AddRectFilled(ImVec2(c.x - spot.w, c.y - spot.h), ImVec2(c.x + spot.w, c.y + spot.h), fill, 4);
        draw.AddRect(ImVec2(c.x - spot.w, c.y - spot.h), ImVec2(c.x + spot.w, c.y + spot.h), edge, 4);
      } else {
        draw.AddCircleFilled(c, spot.w, fill);
        draw.AddCircle(c, spot.w, edge);
      }
      const std::string_view name = spot.name;
      const std::string text = name.starts_with("dpad") || name == "back" || name == "start" ? "" : keys::kControls[button].button;
      const std::string shown = name == "ls" ? "LS" : name == "rs" ? "RS" : text;
      const ImVec2 extent = ImGui::CalcTextSize(shown.c_str());
      draw.AddText(ImVec2(c.x - extent.x / 2, c.y - extent.y / 2),
                   on ? ImGui::GetColorU32(ImVec4(0.05f, 0.07f, 0.12f, 1)) : ImGui::GetColorU32(ImGuiCol_Text), shown.c_str());
    }
    ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height + 6));
    ImGui::TextDisabled("Choose an action, then press the new button. Two actions swap when it was taken.");
  }

  void Changed(const menu::Item& item, bool changed) {
    if (changed) dirty_ = true;
    else status_ = std::string("Not changed: ") + item.label + " is set on the command line.";
  }

  void DrawItem(const menu::Item& item) {
    const bool restart = menu::RestartPending(item);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(item.label);
    ImGui::SameLine(260.0f);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (restart ? 130.0f : 0.0f));
    switch (item.kind) {
      case menu::kToggle: {
        bool value = menu::IsOn(item);
        if (ImGui::Checkbox("##v", &value)) Changed(item, menu::Set(item, value ? "true" : "false"));
        break;
      }
      case menu::kList: {
        if (!ImGui::BeginCombo("##v", menu::Shown(item).c_str())) break;
        const int current = menu::Current(item);
        for (int i = 0; i < int(item.choices.size()); ++i) {
          if (ImGui::Selectable(item.choices[size_t(i)].label, i == current) && i != current)
            Changed(item, menu::Set(item, item.choices[size_t(i)].value));
          if (i == current) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
        break;
      }
      case menu::kKey:
      case menu::kPad: {
        const bool waiting = menu::Capturing(item);
        if (waiting) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.3f, 1.0f));
        if (ImGui::Button((menu::Shown(item) + "##v").c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0)) &&
            !menu::Capturing())
          menu::SetSetting("fromdust.capture", menu::CaptureName(item));
        if (waiting) ImGui::PopStyleColor();
        if (item.kind == menu::kPad && (waiting || ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)))
          lit_ = &item;
        break;
      }
      case menu::kChoice: {
        if (ImGui::ArrowButton("##less", ImGuiDir_Left)) item.step_to(-1, false);
        ImGui::SameLine();
        if (ImGui::ArrowButton("##more", ImGuiDir_Right)) item.step_to(1, false);
        ImGui::SameLine();
        ImGui::TextUnformatted(menu::Shown(item).c_str());
        break;
      }
      case menu::kCommand: {
        const bool sure = sure_ == &item;
        if (ImGui::Button(sure ? "Press again to confirm##v" : "Go##v")) {
          sure_ = sure ? nullptr : &item;
          if (sure) item.run();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", menu::Shown(item).c_str());
        break;
      }
      case menu::kNumber: {
        // In steps, like the page in the game.
        int step = int(std::lround(menu::Number(item) / item.step));
        const int low = int(std::lround(item.low / item.step)), high = int(std::lround(item.high / item.step));
        std::string text = menu::NumberText(item, step * item.step);
        for (size_t at = 0; (at = text.find('%', at)) != std::string::npos; at += 2) text.insert(at, 1, '%');
        if (ImGui::SliderInt("##v", &step, low, high, text.c_str(),
                             ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput) &&
            step != int(std::lround(menu::Number(item) / item.step)))
          Changed(item, menu::SetNumber(item, step * item.step));
        break;
      }
    }
    if (restart) {
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "(after restart)");
    }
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
  int64_t shown_ = 0;
  int64_t captured_ = -1000;
  const menu::Item* sure_ = nullptr;  // a command pressed once
  const menu::Item* lit_ = nullptr;        // the controller row under the mouse or the focus
  const menu::Item* lit_shown_ = nullptr;  // the one of the frame before: the picture is above the rows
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
    {"recomp", {rex::VirtualKey::kF1}, MakeRecompMenu},
};

}  // namespace

rex::Result<void> AddRecompMenu(rex::ui::IUISystem& ui) { return ui.AddOverlays(kOverlays); }
