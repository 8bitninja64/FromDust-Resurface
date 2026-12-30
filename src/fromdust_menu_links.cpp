// Discord and Buy me a coffee in the F1 menu, like the launcher's buttons: a speech bubble (drawn here, not
// Discord's logo) and Ko-fi's mug (assets/ko-fi/README.md). Both show the address with its QR code before
// anything opens.
#include "fromdust_menu_links.h"

#include "fromdust_menu_look.h"

#include <imgui_internal.h>

#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

extern const unsigned char kCoffeeMugPng[];  // made by CMakeLists.txt from assets/ko-fi/rainbow-mug.png
extern const size_t kCoffeeMugPngSize;

namespace menu_links {
namespace {

constexpr int kMugFrames = 29, kMugColumns = 6, kMugFrame = 72, kMugFrameMs = 40;
constexpr int kQrSide = 29;

struct Link {
  const char* label;        // the button and the title of its step
  const char* short_label;  // where the label does not fit
  const char* url;
  const char* note;
  uint32_t qr[kQrSide];  // the address as a QR code: one row per value, the leftmost module in the highest of kQrSide bits
};
constexpr Link kCoffee = {
    "Buy me a coffee", "Coffee", "https://ko-fi.com/8bitninja64", "Voluntary: the game is complete\nwithout it.",
    {0x1FD0E47F, 0x1051EB41, 0x1753C75D, 0x1744685D, 0x1754A65D, 0x1047CD41, 0x1FD5557F, 0x00014300, 0x13F5F897, 0x180E4E36,
     0x065641E4, 0x1BB46ED9, 0x07D3C3E1, 0x002C0C7F, 0x12E36E35, 0x06B2D525, 0x0F632228, 0x1A810E36, 0x1AF0DEC9, 0x180AB0EC,
     0x1DC78DFE, 0x001C9118, 0x1FD0B358, 0x10539D13, 0x1751B7F8, 0x175F5182, 0x174D11B7, 0x1047A4AD, 0x1FDE4F60}};
constexpr Link kDiscord = {
    "Join 8bitninja64 on Discord", "Discord", "https://discord.gg/sQuA4pDQE3", "The developer's Discord server.",
    {0x1FDAEE7F, 0x10492141, 0x175B8A5D, 0x174C395D, 0x1749385D, 0x1053D541, 0x1FD5557F, 0x00008000, 0x1462B225, 0x0A2A1563,
     0x01D2DE0D, 0x112B72C8, 0x0367CA61, 0x062BC3E3, 0x10CE2AC1, 0x0D0E8340, 0x114FB941, 0x06071667, 0x1B5ADE59, 0x04137710,
     0x195ECBFA, 0x0014C11D, 0x1FDB2951, 0x104D8712, 0x174AB7F8, 0x1747171E, 0x175F1593, 0x104575C8, 0x1FD19D99}};

void DrawBubble(ImVec2 at, float side) {
  const float k = side / 32;
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const ImU32 fill = menu_look::Color(0x5865F2);
  draw->AddRectFilled(ImVec2(at.x + 3 * k, at.y + 4 * k), ImVec2(at.x + 29 * k, at.y + 23 * k), fill, 6 * k);
  draw->AddTriangleFilled(ImVec2(at.x + 9 * k, at.y + 22 * k), ImVec2(at.x + 9 * k, at.y + 28.5f * k),
                          ImVec2(at.x + 17 * k, at.y + 22 * k), fill);
  for (int i = 0; i < 3; ++i)
    draw->AddCircleFilled(ImVec2(at.x + (10 + 6 * i) * k, at.y + 13.5f * k), 1.7f * k, IM_COL32_WHITE);
}

void DrawMug(const Texture& mug, ImVec2 at, float side) {
  if (!mug) return;
  const int frame = int(SDL_GetTicks() / kMugFrameMs % kMugFrames);
  const float w = float(kMugColumns * kMugFrame), h = float((kMugFrames + kMugColumns - 1) / kMugColumns * kMugFrame);
  const float x = float(frame % kMugColumns * kMugFrame), y = float(frame / kMugColumns * kMugFrame);
  ImGui::GetWindowDrawList()->AddImage(mug.Ref(), at, ImVec2(at.x + side, at.y + side), ImVec2((x + 0.5f) / w, (y + 0.5f) / h),
                                       ImVec2((x + kMugFrame - 0.5f) / w, (y + kMugFrame - 0.5f) / h));
}

float Width(const char* label, float u) { return (*label ? 64 : 52) * u + ImGui::CalcTextSize(label).x; }

// Black on white with the standard's border of four modules, on whole pixels: phone cameras read that best.
void DrawCode(const Link& link, float u) {
  const float module = std::max(2.0f, std::floor(150 * u / (kQrSide + 8))), code = module * (kQrSide + 8);
  const ImVec2 at = ImGui::GetCursorScreenPos(), corner(std::floor(at.x), std::floor(at.y));
  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(corner, ImVec2(corner.x + code, corner.y + code), IM_COL32_WHITE);
  for (int row = 0; row < kQrSide; ++row)
    for (int column = 0; column < kQrSide; ++column)
      if (link.qr[row] >> (kQrSide - 1 - column) & 1) {
        const ImVec2 p(corner.x + module * float(column + 4), corner.y + module * float(row + 4));
        draw->AddRectFilled(p, ImVec2(p.x + module, p.y + module), IM_COL32_BLACK);
      }
  ImGui::Dummy(ImVec2(code, code));
}

// The button at `x` and the step behind it. Returns the corner for its picture.
ImVec2 DrawLink(const Link& link, const char* label, float x, float middle, float u) {
  const float height = 44 * u, side = 32 * u;
  ImGui::PushID(link.url);
  ImGui::SetCursorScreenPos(ImVec2(x, middle - height * 0.5f));
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(50 * u, 0));
  const std::string title = std::string(link.label) + "###" + link.url;
  if (ImGui::Button((std::string(label) + "##link").c_str(), ImVec2(Width(label, u), height))) ImGui::OpenPopup(title.c_str());
  ImGui::PopStyleVar(2);
  if (menu_look::BeginStep(title.c_str())) {
    ImGui::TextUnformatted("This opens the following address in your web browser:");
    ImGui::TextColored(menu_look::Rgb(menu_look::kAccent), "%s", link.url);
    ImGui::Spacing();
    DrawCode(link, u);
    ImGui::SameLine(0, 16 * u);
    ImGui::BeginGroup();
    ImGui::TextDisabled("Or scan this code with your phone\nto open the page there.");
    ImGui::Spacing();
    ImGui::TextDisabled("%s", link.note);
    ImGui::EndGroup();
    ImGui::Spacing();
    if (ImGui::Button("Open in your browser")) {
      SDL_OpenURL(link.url);
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    const bool back = ImGui::Button("Back", ImVec2(140 * u, 0));
    ImGui::SetItemDefaultFocus();  // opening the page takes a deliberate move, as in the launcher
    menu_look::EndStep(back);
  }
  ImGui::PopID();
  return ImVec2(x + 10 * u, middle - side * 0.5f);
}

}  // namespace

Texture::~Texture() {
  if (data_ && ImGui::GetCurrentContext()) ImGui::UnregisterUserTexture(data_.get());
}

bool Texture::Load(const std::filesystem::path& png) {
  const std::u8string path = png.u8string();
  return Take(SDL_LoadPNG(reinterpret_cast<const char*>(path.c_str())));
}
bool Texture::Load(std::span<const unsigned char> png) {
  return Take(SDL_LoadPNG_IO(SDL_IOFromConstMem(png.data(), png.size()), true));
}

bool Texture::Take(SDL_Surface* surface) {
  SDL_Surface* rgba = surface ? SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ABGR8888) : nullptr;  // bytes R, G, B, A
  SDL_DestroySurface(surface);
  if (!rgba) return false;
  data_ = std::make_unique<ImTextureData>();
  data_->Create(ImTextureFormat_RGBA32, rgba->w, rgba->h);
  for (int y = 0; y < rgba->h; ++y)
    std::memcpy(data_->GetPixelsAt(0, y), static_cast<const uint8_t*>(rgba->pixels) + size_t(y) * size_t(rgba->pitch),
                size_t(rgba->w) * 4);
  data_->UseColors = true;
  ImGui::RegisterUserTexture(data_.get());
  SDL_DestroySurface(rgba);
  return true;
}

float Buttons::Draw(float from, float right, float middle, float u) {
  if (!tried_) mug_.Load(std::span(kCoffeeMugPng, kCoffeeMugPngSize));
  tried_ = true;
  // A narrow window shortens Discord's label, then both, then shows only the pictures.
  const float gap = 10 * u;
  const char* labels[][2] = {{kDiscord.label, kCoffee.label}, {kDiscord.short_label, kCoffee.label},
                             {kDiscord.short_label, kCoffee.short_label}, {"", ""}};
  float coffee = 0, discord = 0;
  for (const auto& label : labels) {
    coffee = right - Width(label[1], u);
    discord = coffee - gap - Width(label[0], u);
    if (discord < from && *label[0]) continue;
    DrawBubble(DrawLink(kDiscord, label[0], discord, middle, u), 32 * u);
    DrawMug(mug_, DrawLink(kCoffee, label[1], coffee, middle, u), 32 * u);
    break;
  }
  return discord;
}

}  // namespace menu_links
