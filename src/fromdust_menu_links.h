// The F1 menu's pictures, and the launcher's two link buttons: Discord and Buy me a coffee.
#pragma once

#include <imgui.h>

#include <filesystem>
#include <memory>
#include <span>

struct SDL_Surface;

namespace menu_links {

// A picture for ImGui, from a PNG. It is released with the object, in ImGui's context.
class Texture {
 public:
  Texture() = default;
  ~Texture();
  Texture(const Texture&) = delete;
  Texture& operator=(const Texture&) = delete;
  bool Load(const std::filesystem::path& png);
  bool Load(std::span<const unsigned char> png);
  explicit operator bool() const { return data_ != nullptr; }
  ImTextureRef Ref() const { return data_->GetTexRef(); }
  float Aspect() const { return data_ ? float(data_->Width) / float(data_->Height) : 1; }

 private:
  bool Take(SDL_Surface* surface);
  std::unique_ptr<ImTextureData> data_;
};

class Buttons {
 public:
  // Right aligned at `right`, centered on `middle`, not further left than `from`; labels are shortened
  // where they do not fit. `u` is the menu's unit. Returns the left edge.
  float Draw(float from, float right, float middle, float u);

 private:
  Texture mug_;
  bool tried_ = false;
};

}  // namespace menu_links
