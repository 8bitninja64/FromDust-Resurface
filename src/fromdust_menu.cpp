// The Recomp Settings menu: an ImGui overlay (F1 by default, ui.bind.recomp) that edits the
// recomp's settings while the game runs and saves them to the config file. The same settings are in
// the game's own menus (src/fromdust_menu_page.cpp); both list src/fromdust_menu_items.h. Keyboard,
// mouse and controller navigate it. While it shows, the game gets no input; the controller is read
// here through SDL for the menu.
#include "fromdust_menu.h"

#include "fromdust_launcher_art.h"
#include "fromdust_menu_items.h"
#include "fromdust_menu_links.h"
#include "fromdust_menu_look.h"
#include "fromdust_pad_picture.h"
#include "fromdust_remap.h"

#include <imgui.h>
#include <imgui_internal.h>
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
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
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
namespace look = menu_look;

// Windows' own font, as the launcher uses. Null keeps the SDK's.
ImFont* g_font = nullptr;
ImFont* g_font_title = nullptr;

void LoadFonts(ImFontAtlas& atlas) {
  const auto load = [&](std::initializer_list<const char*> files) -> ImFont* {
    const char* windows = std::getenv("SystemRoot");
    for (const char* file : files) {
      const std::string path = std::string(windows ? windows : "C:\\Windows") + "\\Fonts\\" + file;
      std::error_code ec;
      if (!std::filesystem::exists(path, ec)) continue;
      if (ImFont* font = atlas.AddFontFromFileTTF(path.c_str())) return font;
    }
    return nullptr;
  };
  g_font = load({"segoeui.ttf"});
  g_font_title = load({"seguibl.ttf", "segoeuib.ttf"});
  if (!g_font_title) g_font_title = g_font;
}

// The launcher's look ([theme] in recomp-hub.toml) for as long as it lives; the SDK's own windows keep
// theirs. `u` is the launcher's unit, 1 in a window 800 high.
class LauncherLook {
 public:
  explicit LauncherLook(float u) : saved_(ImGui::GetStyle()) {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = style.ChildRounding = 24 * u;
    style.FrameRounding = 16 * u;
    style.PopupRounding = 14 * u;
    style.GrabRounding = 10 * u;
    style.ScrollbarRounding = 5 * u;
    style.WindowBorderSize = 0;
    style.ChildBorderSize = style.PopupBorderSize = style.FrameBorderSize = 1;
    style.WindowPadding = ImVec2(20 * u, 18 * u);
    style.FramePadding = ImVec2(14 * u, 7 * u);
    style.ItemSpacing = ImVec2(10 * u, 9 * u);
    style.ItemInnerSpacing = ImVec2(8 * u, 6 * u);
    style.ScrollbarSize = std::max(8.0f, 10 * u);
    style.GrabMinSize = 16 * u;
    using namespace look;
    ImVec4* colors = style.Colors;
    const auto set = [&](std::initializer_list<int> which, uint32_t color, float alpha = 1) {
      for (const int i : which) colors[i] = Rgb(color, alpha);
    };
    set({ImGuiCol_Text}, kText);
    set({ImGuiCol_TextDisabled, ImGuiCol_ScrollbarGrabHovered, ImGuiCol_ScrollbarGrabActive}, kMuted);
    set({ImGuiCol_WindowBg}, kBg, 0.94f);
    set({ImGuiCol_ChildBg, ImGuiCol_ScrollbarBg}, 0, 0);
    set({ImGuiCol_PopupBg}, kSurface);
    set({ImGuiCol_ModalWindowDimBg}, kBg, 0.6f);
    set({ImGuiCol_Border, ImGuiCol_Separator}, kBorder);
    set({ImGuiCol_TitleBg, ImGuiCol_TitleBgActive, ImGuiCol_TitleBgCollapsed, ImGuiCol_FrameBg, ImGuiCol_Button, ImGuiCol_Header},
        kSurface2);
    set({ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_HeaderHovered,
         ImGuiCol_HeaderActive, ImGuiCol_ScrollbarGrab},
        kFocusSurface);
    set({ImGuiCol_CheckMark, ImGuiCol_SliderGrab}, kAccent);
    set({ImGuiCol_SliderGrabActive}, kAccentFocus);
    set({ImGuiCol_NavCursor}, 0xFFFFFF);  // the launcher's white focus ring
    ImGui::PushFont(g_font, std::clamp(22 * u, 14.0f, 72.0f));
  }
  ~LauncherLook() {
    ImGui::PopFont();
    ImGui::GetStyle() = saved_;
  }

 private:
  ImGuiStyle saved_;
};

struct About {
  const char* category;
  const char* text;
};
constexpr About kAbout[] = {
    {"Display", "Frame rate, picture shape and resolution."},
    {"Graphics", "Camera, shadows, upscaling and HDR."},
    {"Audio", "Volume and speakers."},
    {"Controls", "Mouse, keyboard and vibration."},
    {"Keyboard", "Choose an action, then press its new key. Esc cancels."},
    {"Controller", "Choose an action, then press its new button. Two actions swap when it was taken."},
    {"Game", "Intro, cinematics and fast forward."},
    {"Saves", "Save slots and automatic backups."},
    {"Cheats", "They stay as you set them."},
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
    // What was open or being changed in the last frame takes Esc and B before the menu does.
    const bool busy = busy_ || menu::Capturing() || NowMs() - captured_ < 250;
    if (!busy) PadShortcuts();
    {
      const float u = io.DisplaySize.y / 800;
      const LauncherLook look(u);
      DrawMenu(io, u);
    }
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
      after_capture_ = true;
      return true;
    }
    if (after_capture_) ImGui::SetNavCursorVisible(true);  // the row stays outlined
    after_capture_ = false;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    if (close_ || f1 || (!busy && ImGui::IsKeyPressed(ImGuiKey_Escape, false))) {
      close_ = false;
      return false;
    }
    return true;
  }

  // No ImGui context is current here: Draw sets up the IO on its first call.
  void OnShow() override {
    SetFromdustMenuOpen(true);
    first_ = true;
    pane_ = Pane::kSections;
    focus_to_ = Pane::kSections;
    busy_ = false;
    shown_ = NowMs();
    status_.clear();
    sure_ = nullptr;
    // Buttons held when the menu opens (A from the game's menu) only count after release.
    held_ = ~0u;
  }

  void OnClose() override {
    SetFromdustMenuOpen(false);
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
  enum class Pane { kNone, kSections, kPage };
  static constexpr int kSections = int(std::size(menu::kCategories));

  // Buttons that mean something to the menu itself. LB/RB: another section. B: from the page to the
  // sections, from there out of the menu. Start: out of the menu.
  void PadShortcuts() {
    constexpr uint32_t kB = 1u << 5, kLeft = 1u << 8, kRight = 1u << 9, kStart = 1u << 10;
    if (pressed_) ImGui::SetNavCursorVisible(true);  // A only works where the cursor shows
    if (pressed_ & (kLeft | kRight)) {
      section_ = (section_ + (pressed_ & kLeft ? kSections - 1 : 1)) % kSections;
      focus_to_ = Pane::kSections;
    }
    const bool back = (pressed_ & kB) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false);
    if (back && pane_ == Pane::kPage) focus_to_ = Pane::kSections;
    else if (back || (pressed_ & kStart)) close_ = true;
  }

  // Focuses the next control, when the page was just chosen.
  void FocusFirst() {
    if (focus_to_ != Pane::kPage) return;
    ImGui::SetKeyboardFocusHere();
    focus_to_ = Pane::kNone;
  }

  // Laid out like the launcher: the game under a scrim, the logo at the top left, a column with Resume and the
  // sections, the page in a card, and the prompt bar with the two links at the bottom.
  void DrawMenu(ImGuiIO& io, float u) {
    using namespace look;
    if (!logo_tried_) logo_.Load(fromdust_art::Folder() / "logo.png");
    logo_tried_ = true;
    const ImVec2 screen = io.DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(screen, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##recomp", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    // Never without a focused window (a click outside drops it): keys and the controller would do nothing.
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)) ImGui::SetWindowFocus();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilledMultiColor(ImVec2(0, 0), screen, Color(kBg, 0.62f), Color(kBg, 0.80f), Color(kBg, 0.94f), Color(kBg, 0.90f));
    // As wide as the launcher's pages at most: on ultrawide the menu stays in the middle.
    const float margin = std::max(std::min(56 * u, screen.x * 0.05f), (screen.x - 1600 * u) / 2), right = screen.x - margin;
    const float prompts = 56 * u;

    float y = 24 * u;
    const float logo = 84 * u;
    if (logo_) {
      draw->AddImage(logo_.Ref(), ImVec2(margin, y), ImVec2(margin + logo * logo_.Aspect(), y + logo));
      y += logo + 4 * u;
    } else {
      ImGui::SetCursorScreenPos(ImVec2(margin, y));
      ImGui::PushFont(g_font_title, ImGui::GetFontSize() * 1.6f);
      ImGui::TextUnformatted("From Dust");
      ImGui::PopFont();
      y = ImGui::GetCursorScreenPos().y;
    }
    ImGui::SetCursorScreenPos(ImVec2(margin, y));
    ImGui::TextDisabled("Recomp Settings  -  %s", status_.empty() ? "changes apply at once and are saved" : status_.c_str());
    const float top = ImGui::GetCursorScreenPos().y + 8 * u, bottom = screen.y - prompts - 8 * u;
    const float column = std::clamp(screen.x * 0.24f, 200 * u, 400 * u);

    ImGui::SetCursorScreenPos(ImVec2(margin, top));
    const bool to_links = DrawSections(ImVec2(column, bottom - top), u);
    const float card = margin + column + 32 * u;
    DrawPage(ImVec2(card, top), ImVec2(right, bottom), u);

    // The prompt bar: key caps as the launcher draws them.
    draw = ImGui::GetWindowDrawList();
    const float middle = screen.y - prompts * 0.5f;
    float x = margin;
    const auto prompt = [&](const char* cap, const char* action) {
      const ImVec2 text = ImGui::CalcTextSize(cap), pad(9 * u, 5 * u);
      const ImVec2 a(x, middle - text.y * 0.5f - pad.y), z(x + text.x + pad.x * 2, middle + text.y * 0.5f + pad.y);
      draw->AddRectFilled(a, z, Color(kText), 5 * u);
      draw->AddText(ImVec2(a.x + pad.x, a.y + pad.y), Color(kOnAccent), cap);
      draw->AddText(ImVec2(z.x + 8 * u, middle - text.y * 0.5f), Color(kText), action);
      x = z.x + 8 * u + ImGui::CalcTextSize(action).x + 26 * u;
    };
    prompt("A", "Select");
    prompt("B", "Back");
    prompt("LB / RB", "Section");
    prompt("F1 / Esc", "Close");
    if (to_links) {
      ImGui::GetCurrentContext()->NavId = 0;
      ImGui::SetKeyboardFocusHere();
    }
    const float links = links_.Draw(x, right, middle, u) - 24 * u;
    const ImVec2 version = ImGui::CalcTextSize("Version " FROMDUST_VERSION);
    if (links - version.x >= x)
      draw->AddText(ImVec2(links - version.x, middle - version.y * 0.5f), Color(kMuted), "Version " FROMDUST_VERSION);
    busy_ = ImGui::IsAnyItemActive() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    ImGui::End();
  }

  // Resume, the sections, the launcher and Quit. True when the focus goes down from the last one.
  bool DrawSections(ImVec2 size, float u) {
    using namespace look;
    ImGui::BeginChild("##sections", size, ImGuiChildFlags_NavFlattened);
    if (ImGui::IsWindowFocused()) pane_ = Pane::kSections;
    ImGui::PushStyleColor(ImGuiCol_Button, Rgb(kAccent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Rgb(kAccentFocus));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Rgb(kAccentFocus));
    ImGui::PushStyleColor(ImGuiCol_Text, Rgb(kOnAccent));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 24 * u);  // a pill, as the launcher's Play
    ImGui::PushFont(g_font_title, ImGui::GetFontSize() * 1.15f);
    if (ImGui::Button("Resume", ImVec2(-1, 46 * u))) close_ = true;
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
    ImGui::Dummy(ImVec2(0, 0));

    // The launcher's entries: the chosen one lighter with an accent border, the one in focus outlined in white.
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 4 * u));
    for (const ImGuiCol color : {ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive, ImGuiCol_NavCursor})
      ImGui::PushStyleColor(color, ImVec4(0, 0, 0, 0));  // drawn here, rounded
    const float height = 36 * u, width = ImGui::GetContentRegionAvail().x, inset = 18 * u;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->ChannelsSplit(2);  // the fills go under the words
    for (int i = 0; i < kSections; ++i) {
      draw->ChannelsSetCurrent(1);
      const bool chosen = section_ == i;
      if (chosen && focus_to_ == Pane::kSections) {
        // Forget the page's focused control: drawn later in this frame, it would take the focus back.
        ImGui::GetCurrentContext()->NavId = 0;
        ImGui::SetKeyboardFocusHere();
        focus_to_ = Pane::kNone;
      }
      const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + width, at.y + height);
      ImGui::SetCursorScreenPos(ImVec2(at.x + inset, at.y));
      ImGui::PushStyleColor(ImGuiCol_Text, Rgb(chosen ? kText : kMuted));
      if (ImGui::Selectable(menu::kCategories[i].label, chosen, 0, ImVec2(width - inset, height))) {
        section_ = i;
        focus_to_ = Pane::kPage;
      }
      ImGui::PopStyleColor();
      const bool outlined = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
      const bool lit = outlined || chosen || ImGui::IsItemHovered();
      draw->ChannelsSetCurrent(0);
      const float line = outlined ? 2.5f * u : std::max(1.0f, 1.2f * u), round = 16 * u;
      draw->AddRectFilled(at, end, lit ? Color(kFocusSurface) : Color(kSurface, 0.92f), round);
      draw->AddRect(ImVec2(at.x + line / 2, at.y + line / 2), ImVec2(end.x - line / 2, end.y - line / 2),
                    Color(outlined ? 0xFFFFFF : chosen ? kAccent : kBorder), round, 0, line);
    }
    draw->ChannelsMerge();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    ImGui::Dummy(ImVec2(0, 0));

    if (fromdust_launcher::Available() && ImGui::Button("Open the launcher", ImVec2(-1, 0))) {
      launcher_failed_ = false;
      ImGui::OpenPopup("Open the launcher?###launcher");
    }
    if (ImGui::Button("Quit game", ImVec2(-1, 0))) ImGui::OpenPopup("Quit From Dust?###quit");
    const bool down = ImGui::IsItemFocused() && !busy_ &&
                      (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) ||
                       ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown));
    if (BeginStep("Open the launcher?###launcher")) {
      if (Confirm(launcher_failed_ ? "The launcher could not be opened." : "This closes the game.", "Open the launcher", u)) {
        (void)rex::app::SaveSettings();
        if (fromdust_launcher::Open()) rex::app::RequestShutdown(0);
        else launcher_failed_ = true;
      }
    }
    if (BeginStep("Quit From Dust?###quit")) {
      if (Confirm("This closes the game.", "Quit", u)) {
        (void)rex::app::SaveSettings();
        rex::app::RequestShutdown(0);
      }
    }
    ImGui::EndChild();
    return down;
  }

  // The rest of a step that ends the game. True when the player goes on.
  static bool Confirm(const char* text, const char* yes, float u) {
    ImGui::TextUnformatted(text);
    ImGui::TextDisabled("Progress since your last save is lost.");
    ImGui::Spacing();
    const bool go = ImGui::Button(yes);
    ImGui::SameLine();
    const bool back = ImGui::Button("Cancel", ImVec2(140 * u, 0));
    ImGui::SetItemDefaultFocus();
    look::EndStep(back);
    return go;
  }

  // The page of the chosen section, in a card. It scrolls inside, clear of the round corners.
  void DrawPage(ImVec2 at, ImVec2 end, float u) {
    using namespace look;
    const menu::Category& category = menu::kCategories[section_];
    const float round = ImGui::GetStyle().ChildRounding, inset = 14 * u;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, end, Color(kSurface), round);
    draw->AddRect(at, end, Color(kBorder), round);
    ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + inset));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28 * u, 8 * u));
    ImGui::PushID(category.label);  // each page keeps its own scroll position
    ImGui::BeginChild("##page", ImVec2(end.x - at.x - 8 * u, end.y - at.y - inset * 2),
                      ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    ImGui::PopStyleVar();
    if (ImGui::IsWindowFocused()) pane_ = Pane::kPage;
    ImGui::PushFont(g_font_title, ImGui::GetFontSize() * 1.4f);
    ImGui::TextUnformatted(category.label);
    ImGui::PopFont();
    for (const About& about : kAbout)
      if (std::string_view(about.category) == category.label) {
        ImGui::PushStyleColor(ImGuiCol_Text, Rgb(kMuted));
        ImGui::TextWrapped("%s", about.text);
        ImGui::PopStyleColor();
      }
    ImGui::Dummy(ImVec2(0, 4 * u));
    // The labels of the picture are the controller's rows; a second action on a button gets one of its own.
    const bool pads = category.items.data() == menu::kPads.data();
    if (pads) DrawController(category.items);
    for (const menu::Item& item : category.items) {
      if (item.setting && !menu::Find(item.setting)) continue;
      if (item.run == menu::RunLauncher || (pads && item.kind == menu::kPad && FirstOnButton(item))) continue;
      ImGui::PushID(item.label);
      DrawItem(item);
      ImGui::PopID();
    }
    if (focus_to_ == Pane::kPage) focus_to_ = Pane::kNone;
    ImGui::EndChild();
    ImGui::PopID();
  }

  // Several actions may share a button (the launcher allows it).
  static bool FirstOnButton(const menu::Item& item) {
    const auto layout = fromdust_keys::ReadLayout([](const char* name) { return menu::SettingText(name); });
    for (const menu::Item& other : menu::kPads)
      if (other.kind == menu::kPad && layout[menu::Action(other)] == layout[menu::Action(item)]) return &other == &item;
    return true;
  }

  // The controller with the actions of each button, like the launcher's Controller buttons page. The button
  // under the mouse or the focus is lit. A press on a label gives its first action a new button.
  void DrawController(std::span<const menu::Item> items) {
    namespace keys = fromdust_keys;
    using namespace pad_picture;
    static constexpr const char* kNames[Count] = {"a",     "b",    "x",  "y",  "lb",      "rb",        "lt",        "rt",
                                                  "start", "back", "ls", "rs", "dpad_up", "dpad_down", "dpad_left", "dpad_right"};
    static constexpr int kSides[2][8] = {{LT, LB, Back, LS, Up, Left, Right, Down}, {RT, RB, Start, Y, X, B, A, RS}};
    const keys::Layout layout = keys::ReadLayout([](const char* name) { return menu::SettingText(name); });
    const float em = ImGui::GetFontSize(), gap = ImGui::GetStyle().ItemSpacing.x, height = em * 1.5f, step = height * 1.18f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool roomy = width > em * 32;  // a narrow window: the two lists only
    const float side = roomy ? std::max(width * 0.31f, em * 11) : (width - gap) / 2;
    int lit = -1;
    ImVec2 from;
    for (int column = 0; column < 2; ++column)
      for (int row = 0; row < 8; ++row) {
        const int button = kSides[column][row];
        size_t index = 0;
        while (std::string_view(keys::kControls[index].name) != kNames[button]) ++index;
        std::string actions;
        const menu::Item* first = nullptr;
        bool waiting = false;
        for (const menu::Item& item : items) {
          if (item.kind != menu::kPad || layout[menu::Action(item)] != index) continue;
          if (!first) first = &item;
          waiting = waiting || menu::Capturing(item);
          actions += (actions.empty() ? "" : ", ") + std::string(item.label);
        }
        if (waiting) actions = "press a button...";
        else if (!first) actions = "nothing";
        const ImVec2 corner(column ? at.x + width - side : at.x, at.y + step * float(row));
        ImGui::SetCursorScreenPos(corner);
        ImGui::PushID(button);
        if (!column && !row) FocusFirst();
        if (ImGui::Button("##change", ImVec2(side, height)) && first && !menu::Capturing())
          menu::SetSetting("fromdust.capture", menu::CaptureName(*first));
        ImGui::PopID();
        // The button's name, then what it does, cut off where the row ends.
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float text_y = corner.y + (height - em) / 2, name_end = corner.x + em * 3.4f, end = corner.x + side - em * 0.5f;
        draw->AddText(ImVec2(corner.x + em * 0.6f, text_y), look::Color(look::kAccent), shortName(button));
        const ImVec4 clip(name_end, corner.y, end, corner.y + height);
        draw->AddText(nullptr, 0, ImVec2(name_end, text_y), look::Color(first ? look::kText : look::kMuted), actions.c_str(), nullptr, 0,
                      &clip);
        // The controller's or keyboard's choice counts before the mouse's.
        const bool focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible, hovered = ImGui::IsItemHovered();
        if (waiting || (!menu::Capturing() && (focused || (lit < 0 && hovered)))) {
          lit = button;
          from = ImVec2(column ? corner.x : corner.x + side, corner.y + height / 2);
        }
        if ((focused || hovered) && name_end + ImGui::CalcTextSize(actions.c_str()).x > end)
          ImGui::SetTooltip("%s: %s", keys::kControls[index].button, actions.c_str());
      }
    if (roomy) {
      const float space = width - (side + em * 0.9f) * 2, picture = std::min(space, step * 8 / kHeight);
      pad_picture::draw(ImGui::GetWindowDrawList(),
                        ImVec2(at.x + (width - picture) / 2, at.y + (step * 8 - picture * kHeight) / 2), picture, lit, from);
    }
    ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + step * 8));
    ImGui::Dummy(ImVec2(0, em * 0.3f));
  }

  void Changed(const menu::Item& item, bool changed) {
    if (changed) dirty_ = true;
    else status_ = std::string("Not changed: ") + item.label + " is set on the command line.";
  }

  void DrawItem(const menu::Item& item) {
    const float width = ImGui::GetContentRegionAvail().x, left = ImGui::GetCursorPosX(), control = width * 0.45f;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(item.label);
    if (menu::RestartPending(item)) {
      ImGui::SameLine();
      ImGui::TextColored(look::Rgb(look::kAccent), "after restart");
    }
    ImGui::SameLine(left + width - control);
    ImGui::SetNextItemWidth(control);
    FocusFirst();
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
        if (waiting) ImGui::PushStyleColor(ImGuiCol_Text, look::Rgb(look::kAccent));
        if (ImGui::Button((menu::Shown(item) + "##v").c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0)) &&
            !menu::Capturing())
          menu::SetSetting("fromdust.capture", menu::CaptureName(item));
        if (waiting) ImGui::PopStyleColor();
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
        // The value stands beside the slider: on it, the handle would cover it.
        const float value = ImGui::GetFontSize() * 4;
        ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - value);
        if (ImGui::SliderInt("##v", &step, low, high, "",
                             ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput) &&
            step != int(std::lround(menu::Number(item) / item.step)))
          Changed(item, menu::SetNumber(item, step * item.step));
        ImGui::SameLine();
        ImGui::TextUnformatted(menu::NumberText(item, menu::Number(item)).c_str());
        break;
      }
    }
  }

  // The controller, read through SDL (the game's input is blocked while the menu shows).
  void ReadPad(ImGuiIO& io) {
    pressed_ = 0;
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
    pressed_ = down & ~held_ & ~sent_;
    sent_ = down & ~held_;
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

  bool first_ = false;
  bool close_ = false;
  int64_t shown_ = 0;
  int64_t captured_ = -1000;
  const menu::Item* sure_ = nullptr;  // a command pressed once
  int section_ = 0;  // index in kCategories
  Pane pane_ = Pane::kSections;  // has the focus
  Pane focus_to_ = Pane::kNone;  // gets it in this frame
  bool busy_ = false;            // a step or list is open, or a value is being changed
  bool launcher_failed_ = false;
  bool after_capture_ = false;
  bool logo_tried_ = false;
  uint32_t pressed_ = 0;  // controller buttons, new in this frame
  menu_links::Texture logo_;
  menu_links::Buttons links_;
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

rex::Result<void> AddRecompMenu(rex::ui::IUISystem& ui) {
  LoadFonts(ui.GetFonts());
  return ui.AddOverlays(kOverlays);
}
