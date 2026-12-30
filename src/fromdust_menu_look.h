// The F1 menu's look: the launcher's palette for this game, its rounded shapes and its steps (popups).
#pragma once

#include <imgui.h>

#include <cstdint>

namespace menu_look {

// 0xRRGGBB: the palette that the launcher makes from [theme] in recomp-hub.toml.
constexpr uint32_t kBg = 0x060D1C, kSurface = 0x141B29, kSurface2 = 0x222936, kFocusSurface = 0x2E3547;
constexpr uint32_t kText = 0xF3F5F8, kMuted = 0xACAFB6, kAccent = 0xE3D8BF, kAccentFocus = 0xFEF2D6;
constexpr uint32_t kOnAccent = 0x10141C, kBorder = 0x353B48;

inline ImVec4 Rgb(uint32_t color, float alpha = 1) {
  return ImVec4(float(color >> 16 & 255) / 255, float(color >> 8 & 255) / 255, float(color & 255) / 255, alpha);
}
inline ImU32 Color(uint32_t color, float alpha = 1) { return ImGui::GetColorU32(Rgb(color, alpha)); }

// A step over the menu, in the middle of the window. Esc and B go back.
inline bool BeginStep(const char* title) {
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  return ImGui::BeginPopupModal(title, nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
}
inline void EndStep(bool back) {
  if (back || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
    ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

}  // namespace menu_look
