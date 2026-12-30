// The launcher's background and logo, and the logo in the F1 menu, made on the player's PC from the
// player's own copy: no picture of the game is in a release. Both are textures in the game's largest
// archive: the key art (the wave and the drummer) and the sheet of symbols with the logo. They are saved
// to <data folder>/launcher as background.png and logo.png (recomp-hub.toml, [artwork.prepared]).
#include "fromdust_launcher_art.h"

#include "fromdust_code.h"

#include <rex/filesystem/file_system_factory.h>
#include <rex/filesystem/stfs.h>
#include <rex/platform/dynlib.h>

#include <SDL3/SDL_surface.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace fromdust_art {
namespace {

constexpr const char* kArchive = "data/BinX360/Gen_Common.lin.bf";

// A texture in the archive: DXT blocks in rows, the picture upside down. The checksum makes sure that it is
// the picture meant here; another version of the game gets none.
struct Texture {
  uint64_t offset;
  int width, height;
  bool dxt5;
  uint64_t checksum;
};
constexpr Texture kSymbols{0x1D48C18, 1024, 1024, true, 0x90F5B15B3C4DC642};
constexpr Texture kKeyArt{0x1E9E2C6, 2048, 1024, false, 0xE8A006E1E22097E5};

struct Area {
  int x, y, width, height;
};
constexpr Area kLogo{0, 0, 512, 252};           // in kSymbols
constexpr Area kBackground{500, 270, 780, 438};  // in kKeyArt, without the logo and photos painted on it
constexpr int kBackgroundWidth = 1560, kBackgroundHeight = 876;

struct Picture {
  int width = 0, height = 0;
  std::vector<uint8_t> pixels;  // B, G, R, A, top row first
};

// The SDK's reader of Xbox packages. In the setup no app runs that serves it: then straight from its library.
rex::filesystem::IFileSystemFactory* Files() {
  using rex::filesystem::IFileSystemFactory;
  if (IFileSystemFactory* files = REX_FILES()) return files;
  static rex::platform::DynamicLibrary library;  // stays loaded
  const auto create = library.LoadNamed("rexfilesystem", rex::platform::SymbolResolution::kImmediate)
                          ? library.GetSymbol<rex::CreateInterfaceFn>(rex::kCreateInterfaceSymbol)
                          : nullptr;
  const rex::InterfaceType type = IFileSystemFactory::kInterface;
  return create ? static_cast<IFileSystemFactory*>(create(std::string(type.name).c_str(), type.version)) : nullptr;
}

bool ReadAt(const fs::path& game, uint64_t offset, std::vector<uint8_t>& bytes) {
  std::error_code ec;
  if (fs::is_directory(game, ec)) {
    std::ifstream file(game / kArchive, std::ios::binary);
    file.seekg(std::streamoff(offset));
    return bool(file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size())));
  }
  rex::filesystem::IFileSystemFactory* files = Files();
  if (!files) return false;
  auto package = files->OpenContainer(game);
  if (!package) return false;
  const rex::filesystem::ContainerNode* node = (*package)->Find(kArchive);
  if (!node) return false;
  const auto read = (*package)->Read(*node, offset, bytes);
  return read && *read == bytes.size();
}

uint64_t Checksum(const std::vector<uint8_t>& bytes) {  // FNV-1a
  uint64_t sum = 0xCBF29CE484222325;
  for (const uint8_t byte : bytes) sum = (sum ^ byte) * 0x100000001B3;
  return sum;
}

void DecodeBlock(const uint8_t* block, bool dxt5, uint8_t (&out)[16][4]) {
  const uint8_t* color = dxt5 ? block + 8 : block;
  const uint16_t c0 = uint16_t(color[0] | color[1] << 8), c1 = uint16_t(color[2] | color[3] << 8);
  int palette[4][4];
  for (int i = 0; i < 2; ++i) {
    const uint16_t c = i ? c1 : c0;
    palette[i][0] = (c & 31) * 255 / 31;
    palette[i][1] = (c >> 5 & 63) * 255 / 63;
    palette[i][2] = (c >> 11) * 255 / 31;
    palette[i][3] = 255;
  }
  const bool four = dxt5 || c0 > c1;
  for (int k = 0; k < 4; ++k) {
    palette[2][k] = four ? (2 * palette[0][k] + palette[1][k]) / 3 : (palette[0][k] + palette[1][k]) / 2;
    palette[3][k] = four ? (palette[0][k] + 2 * palette[1][k]) / 3 : 0;
  }
  const uint32_t indices = color[4] | color[5] << 8 | color[6] << 16 | uint32_t(color[7]) << 24;
  int alpha[8] = {block[0], block[1]};
  uint64_t alphas = 0;
  if (dxt5) {
    for (int i = 0; i < 6; ++i) alphas |= uint64_t(block[2 + i]) << (8 * i);
    const bool eight = alpha[0] > alpha[1];
    for (int i = 2; i < 8; ++i)
      alpha[i] = eight ? ((8 - i) * alpha[0] + (i - 1) * alpha[1]) / 7
                 : i < 6 ? ((6 - i) * alpha[0] + (i - 1) * alpha[1]) / 5 : i == 6 ? 0 : 255;
  }
  for (int i = 0; i < 16; ++i) {
    for (int k = 0; k < 4; ++k) out[i][k] = uint8_t(palette[indices >> (2 * i) & 3][k]);
    if (dxt5) out[i][3] = uint8_t(alpha[alphas >> (3 * i) & 7]);
  }
}

// An area of a texture, the right way up. Empty when the texture is not there.
Picture Cut(const fs::path& game, const Texture& texture, const Area& area) {
  const int blocks = texture.width / 4, size = texture.dxt5 ? 16 : 8;
  std::vector<uint8_t> bytes(size_t(blocks) * (texture.height / 4) * size);
  if (!ReadAt(game, texture.offset, bytes)) return {};
  if (Checksum(bytes) != texture.checksum) return {};
  Picture picture{area.width, area.height, std::vector<uint8_t>(size_t(area.width) * area.height * 4)};
  for (int by = 0; by < texture.height / 4; ++by)
    for (int bx = 0; bx < blocks; ++bx) {
      const int left = bx * 4 - area.x, bottom = texture.height - 1 - by * 4 - area.y;
      if (left + 3 < 0 || left >= area.width || bottom < 0 || bottom - 3 >= area.height) continue;
      uint8_t texels[16][4];
      DecodeBlock(&bytes[size_t(by * blocks + bx) * size], texture.dxt5, texels);
      for (int i = 0; i < 16; ++i) {
        const int x = left + i % 4, y = bottom - i / 4;
        if (x >= 0 && x < area.width && y >= 0 && y < area.height)
          std::memcpy(&picture.pixels[size_t(y * area.width + x) * 4], texels[i], 4);
      }
    }
  return picture;
}

// Without the empty border, so that the logo stands at the edge it is placed at.
Picture Trimmed(const Picture& picture) {
  int left = picture.width, top = picture.height, right = -1, bottom = -1;
  for (int y = 0; y < picture.height; ++y)
    for (int x = 0; x < picture.width; ++x)
      if (picture.pixels[size_t(y * picture.width + x) * 4 + 3] > 24)
        left = std::min(left, x), right = std::max(right, x), top = std::min(top, y), bottom = std::max(bottom, y);
  if (right < 0) return {};
  Picture cut{right - left + 1, bottom - top + 1, {}};
  for (int y = top; y <= bottom; ++y) {
    const uint8_t* row = &picture.pixels[size_t(y * picture.width + left) * 4];
    cut.pixels.insert(cut.pixels.end(), row, row + size_t(cut.width) * 4);
  }
  return cut;
}

// Enlarged with a cubic filter (Catmull-Rom), which keeps the painting sharp.
Picture Scaled(const Picture& from, int width, int height) {
  if (!from.width) return {};
  struct Tap {
    int at[4];
    float weight[4];
  };
  const auto taps = [](int size, int count) {
    std::vector<Tap> all(count);
    for (int i = 0; i < count; ++i) {
      const float center = (float(i) + 0.5f) * float(size) / float(count) - 0.5f;
      const int first = int(std::floor(center));
      const float t = center - float(first);
      const float weight[4] = {((-t + 2) * t - 1) * t / 2, ((3 * t - 5) * t * t + 2) / 2, ((-3 * t + 4) * t + 1) * t / 2, (t - 1) * t * t / 2};
      for (int k = 0; k < 4; ++k) all[i].at[k] = std::clamp(first - 1 + k, 0, size - 1), all[i].weight[k] = weight[k];
    }
    return all;
  };
  const std::vector<Tap> across = taps(from.width, width), down = taps(from.height, height);
  std::vector<float> rows(size_t(width) * from.height * 4);
  for (int y = 0; y < from.height; ++y)
    for (int x = 0; x < width; ++x)
      for (int c = 0; c < 4; ++c)
        for (int k = 0; k < 4; ++k)
          rows[size_t(y * width + x) * 4 + c] += across[x].weight[k] * from.pixels[size_t(y * from.width + across[x].at[k]) * 4 + c];
  Picture to{width, height, std::vector<uint8_t>(size_t(width) * height * 4)};
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x)
      for (int c = 0; c < 4; ++c) {
        float sum = 0.5f;
        for (int k = 0; k < 4; ++k) sum += down[y].weight[k] * rows[size_t(down[y].at[k] * width + x) * 4 + c];
        to.pixels[size_t(y * width + x) * 4 + c] = uint8_t(std::clamp(sum, 0.0f, 255.0f));
      }
  return to;
}

// Written beside the target first, so that a stopped setup leaves no half picture.
bool Save(const Picture& picture, const fs::path& path, bool alpha) {
  if (!picture.width) return false;
  const fs::path part = fs::path(path) += ".part";
  SDL_Surface* surface =
      SDL_CreateSurfaceFrom(picture.width, picture.height, alpha ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_BGRX32,
                            const_cast<uint8_t*>(picture.pixels.data()), picture.width * 4);
  const std::u8string name = part.u8string();
  const bool saved = surface && SDL_SavePNG(surface, reinterpret_cast<const char*>(name.c_str()));
  SDL_DestroySurface(surface);
  if (!saved) return false;
  std::error_code ec;
  fs::rename(part, path, ec);
  return !ec;
}

}  // namespace

fs::path Folder() { return fromdust_code::DataFolder() / "launcher"; }

bool Make(const fs::path& game) {
  const fs::path logo = Folder() / "logo.png", background = Folder() / "background.png";
  std::error_code ec;
  if (fs::exists(logo, ec) && fs::exists(background, ec)) return true;
  if (game.empty()) return false;
  fs::create_directories(Folder(), ec);
  const Picture painting = Scaled(Cut(game, kKeyArt, kBackground), kBackgroundWidth, kBackgroundHeight);
  return Save(painting, background, false) && Save(Trimmed(Cut(game, kSymbols, kLogo)), logo, true);
}

}  // namespace fromdust_art
