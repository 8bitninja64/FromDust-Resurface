// The launcher's background is a picture of the player's own title screen: no picture of the game is
// in a release. The first time the title screen is up, the text over it is hidden for a moment and the
// window is saved to <data folder>/launcher/background.jpg (recomp-hub.toml, [artwork.prepared]).
#include "fromdust_launcher_art.h"

#include "fromdust_code.h"
#include "fromdust_settings.h"

#include <rex/app/app.h>

#include <windows.h>
#include <wincodec.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kWidest = 1920;

struct Picture {
  int width = 0, height = 0;
  std::vector<uint8_t> pixels;  // BGR0, top row first
};

// Only the game's window, never the screen: another window may cover it.
Picture TakePicture(HWND window) {
  Picture picture;
  RECT client{};
  if (!window || IsIconic(window) || !GetClientRect(window, &client) || client.right < 320 || client.bottom < 180) return picture;
  const int width = std::min<int>(client.right, kWidest);
  const int height = MulDiv(client.bottom, width, client.right);
  HDC screen = GetDC(nullptr);
  HDC full = CreateCompatibleDC(screen), scaled = CreateCompatibleDC(screen);
  HBITMAP full_bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
  HBITMAP scaled_bitmap = CreateCompatibleBitmap(screen, width, height);
  HGDIOBJ old_full = SelectObject(full, full_bitmap), old_scaled = SelectObject(scaled, scaled_bitmap);
  bool ok = PrintWindow(window, full, 0x1 | 0x2);  // PW_CLIENTONLY | PW_RENDERFULLCONTENT
  SetStretchBltMode(scaled, HALFTONE);
  ok = ok && StretchBlt(scaled, 0, 0, width, height, full, 0, 0, client.right, client.bottom, SRCCOPY);
  SelectObject(scaled, old_scaled);
  if (ok) {
    BITMAPINFOHEADER header{sizeof(header), width, -height, 1, 32, BI_RGB};
    picture.pixels.resize(size_t(width) * height * 4);
    if (GetDIBits(screen, scaled_bitmap, 0, height, picture.pixels.data(), reinterpret_cast<BITMAPINFO*>(&header),
                  DIB_RGB_COLORS) == height)
      picture.width = width, picture.height = height;
  }
  SelectObject(full, old_full);
  DeleteObject(scaled_bitmap);
  DeleteObject(full_bitmap);
  DeleteDC(scaled);
  DeleteDC(full);
  ReleaseDC(nullptr, screen);
  return picture;
}

// Not black, not still fading in: the title screen's sky is bright blue.
bool ShowsSomething(const Picture& picture) {
  uint64_t blue = 0;
  for (size_t i = 0; i < picture.pixels.size(); i += 4) blue += picture.pixels[i];
  return picture.width && blue / (picture.pixels.size() / 4) > 35;
}

bool SaveJpeg(const Picture& picture, const fs::path& path) {
  IWICImagingFactory* factory = nullptr;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return false;
  IWICStream* stream = nullptr;
  IWICBitmap* bitmap = nullptr;
  IWICBitmapEncoder* encoder = nullptr;
  IWICBitmapFrameEncode* frame = nullptr;
  const UINT width = UINT(picture.width), height = UINT(picture.height);
  const bool ok =
      SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
      SUCCEEDED(factory->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppBGR, width * 4,
                                                UINT(picture.pixels.size()), const_cast<BYTE*>(picture.pixels.data()), &bitmap)) &&
      SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder)) &&
      SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
      SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->WriteSource(bitmap, nullptr)) && SUCCEEDED(frame->Commit()) &&
      SUCCEEDED(encoder->Commit());
  if (frame) frame->Release();
  if (encoder) encoder->Release();
  if (bitmap) bitmap->Release();
  if (stream) stream->Release();
  factory->Release();
  return ok;
}

}  // namespace

void MakeLauncherPicture(std::stop_token stop, void* (*find_window)()) {
  using namespace std::chrono_literals;
  if (rex::SettingBase* hdr = rex::GetSettingsRegistry().Find("gpu.xenos.present_hdr").value_or(nullptr);
      hdr && hdr->GetText() != "off")
    return;  // Windows gives a washed out picture of an HDR window
  const fs::path folder = fromdust_code::DataFolder() / "launcher";
  std::error_code ec;
  if (fs::exists(folder / "background.jpg", ec)) return;
  while (!GetFromdustBootProgress().title_reached) {
    std::this_thread::sleep_for(100ms);
    if (stop.stop_requested()) return;
  }
  // The menus are over the same scene, so it does not matter when the player presses Start.
  std::this_thread::sleep_for(2s);
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  for (int i = 0; i < 4 && !stop.stop_requested(); ++i) {
    SetFromdustUiHidden(true);
    std::this_thread::sleep_for(150ms);  // until such a frame is on the screen, also at 30 fps
    const Picture picture = TakePicture(static_cast<HWND>(find_window()));
    SetFromdustUiHidden(false);
    if (ShowsSomething(picture)) {
      fs::create_directories(folder, ec);
      if (SaveJpeg(picture, folder / "new.jpg")) fs::rename(folder / "new.jpg", folder / "background.jpg", ec);
      break;
    }
    std::this_thread::sleep_for(1s);
  }
  CoUninitialize();
}
