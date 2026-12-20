// fromdust - ReXGlue Recompiled Project

#define _CRT_SECURE_NO_WARNINGS
#include <rex/app/title_app.h>
#include <rex/gpu/graphics_system.h>
#include <rex/chrono.h>
#include <rex/settings_registry.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <numeric>
#include <utility>
#include <stop_token>
#include <string>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "fromdust_menu.h"
#include "fromdust_settings.h"
#include "generated/default/fromdust_init.h"

namespace {

// FROMDUST_FPS_LOG=<file>: once a second, append the title's frame rate (new game frames, as
// ReXGlue counts them) to <file>. For test runs; off by default.
void LogFrameRate(std::stop_token stop, std::string path) {
  const auto start = std::chrono::steady_clock::now();
  while (!stop.stop_requested()) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    rex::gpu::IGraphicsSystem* graphics = REX_GRAPHICS();
    if (!graphics) continue;
    const rex::gpu::FrameStats stats = graphics->GetFrameStats();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (FILE* file = std::fopen(path.c_str(), "a")) {
      std::fprintf(file, "%7.1f s  %6.1f fps  %6.2f ms  %llu frames\n", seconds, stats.fps,
                   stats.frame_time_ms, static_cast<unsigned long long>(stats.frame_count));
      std::fclose(file);
    }
  }
}

// FROMDUST_FPS_FILE=<file>: the number in <file> is the frame rate target, read again when it changes, so
// one running game can be compared at two rates (tools/ratescan.cpp). For test runs; off by default.
void FollowFpsFile(std::stop_token stop, std::string path, rex::SettingsRegistry& registry) {
  int applied = 0;
  while (!stop.stop_requested()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    int fps = 0;
    if (FILE* file = std::fopen(path.c_str(), "r")) {
      if (std::fscanf(file, "%d", &fps) != 1) fps = 0;
      std::fclose(file);
    }
    if (fps < 10 || fps == applied) continue;
    (void)registry.SetText(rex::SettingLayer::kTitle, "gpu.vblank_rate", std::to_string(2 * fps));
    applied = fps;
  }
}

// Guest clock control: boot straight to the title (fromdust.skip_intro) and the fast forward
// key (fromdust.fast_forward_key / fast_forward_speed). Both use the SDK's guest time scale, which
// the game's timers, video playback and its per-frame elapsed time all follow.
//
// Boot: the rating and Bink screens are timed pictures shown before and after the two logo
// videos (which the video hook cuts to one frame). The clock runs 16x from launch until the
// title asks for the save, or 1.5 s after the second video opened (by then the Bink screen is
// over), or 30 s at most.
rex::SettingsRegistry* g_registry = nullptr;

// fromdust.aspect_ratio: "auto" follows the window, "W:H" is fixed, "original" (or empty) keeps the
// game's own projection, which shows the 1024x600 image 4% stretched on a 16:9 screen. The
// projection hook (sub_8210B038, src/fromdust_hooks.cpp) gets the ratio; the image is presented
// at it, but at 16:9 while a video is open (videos fill the 16:9 frame, not the projection).
void UpdateAspect(std::string& presented) {
  const std::string& setting = GetFromdustSettings().aspect_ratio.Get();
  unsigned w = 0, h = 0;
  if (setting == "auto") {
    static SDL_Window* window = nullptr;
    if (!window) {
      int count = 0;
      if (SDL_Window** windows = SDL_GetWindows(&count)) {
        if (count > 0) window = windows[0];
        SDL_free(windows);
      }
    }
    int pw = 0, ph = 0;
    if (window && SDL_GetWindowSizeInPixels(window, &pw, &ph) && pw > 0 && ph > 0) {
      w = unsigned(pw);
      h = unsigned(ph);
    } else {
      w = 16;
      h = 9;
    }
  } else if (std::sscanf(setting.c_str(), "%u:%u", &w, &h) != 2) {
    w = h = 0;
  }
  // Reduce to the presenter's limits: terms up to 4095, at most 4:1 either way here.
  if (w && h) {
    const unsigned g = std::gcd(w, h);
    w /= g;
    h /= g;
    while (w > 4095 || h > 4095) {
      w = (w + 1) / 2;
      h = (h + 1) / 2;
    }
    if (!w || !h || w > 4 * h || h > 4 * w) w = h = 0;
  }
  SetFromdustAspect(w && h ? float(w) / float(h) : 0.0f);
  std::string want = w && h ? std::to_string(w) + ":" + std::to_string(h) : std::string();
  if (!want.empty() && FromdustVideoOpen()) want = "16:9";
  // Empty presents at the game's own 16:9.
  SetFromdustPresentAspect(w && h && !FromdustVideoOpen() ? float(w) / float(h) : 16.0f / 9.0f);
  if (want != presented && g_registry) {
    (void)g_registry->SetText(rex::SettingLayer::kTitle, "gpu.xenos.present_aspect", want);
    presented = want;
  }
}

void ControlClock(std::stop_token stop) {
  const FromdustSettings& settings = GetFromdustSettings();
  const auto start = std::chrono::steady_clock::now();
  bool booting = settings.skip_intro.Get();
  double applied = 1.0;
  std::string key_name;
  std::string present_aspect = "?";
  bool pointer_locked = false;
  SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
  while (!stop.stop_requested()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    if (booting) {
      const FromdustBootProgress boot = GetFromdustBootProgress();
      const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
      if (boot.title_reached || (boot.boot_videos >= 2 && boot.seconds_since_boot_video > 1.5) || seconds > 30)
        booting = false;
    }
    if (settings.fast_forward_key.Get() != key_name) {
      key_name = settings.fast_forward_key.Get();
      key = key_name.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(key_name.c_str());
    }
    bool held = false;
    if (key != SDL_SCANCODE_UNKNOWN && SDL_GetKeyboardFocus()) {
      int count = 0;
      const bool* keys = SDL_GetKeyboardState(&count);
      held = keys && key < count && keys[key];
    }
    if (!held) {
      const std::string& button = settings.fast_forward_button.Get();
      const uint16_t mask = button == "LS" ? rex::hid::kPadLeftThumb
                            : button == "RS" ? rex::hid::kPadRightThumb
                            : button == "Back" ? rex::hid::kPadBack
                                               : 0;
      if (rex::hid::IInputSystem* input = mask ? REX_INPUT() : nullptr) {
        if (auto reading = input->GetState(0)) held = (reading->state.buttons & mask) != 0;
      }
    }
    UpdateAspect(present_aspect);
    // fromdust.mouse_cursor: lock the pointer in the god view, so the mouse moves the Breath by
    // motion (src/fromdust_mouse.cpp); free it everywhere else.
    {
      const bool lock = FromdustMouseWantsLock();
      if (lock != pointer_locked) {
        if (rex::hid::IInputSystem* input = REX_INPUT()) {
          input->SetPointerMode(lock ? rex::PointerMode::kLocked : rex::PointerMode::kFree);
          pointer_locked = lock;
        }
      }
    }
    const double scale = booting ? 16.0 : held ? settings.fast_forward_speed.Get() : 1.0;
    if (scale != applied) {
      rex::Clock::SetGuestTimeScalar(scale);
      applied = scale;
    }
  }
  if (applied != 1.0) rex::Clock::SetGuestTimeScalar(1.0);
}

#if FROMDUST_SIM_AVX2
// The terrain/water simulator DLLs are built with AVX2 (CMakeLists.txt, FROMDUST_SIM_AVX2). They
// load after this check, so a CPU without AVX2 gets a clear message instead of a crash.
void RequireAvx2() {
#ifdef _WIN32
#ifndef PF_AVX2_INSTRUCTIONS_AVAILABLE
#define PF_AVX2_INSTRUCTIONS_AVAILABLE 40
#endif
  // Checks the CPU and that the OS saves the AVX state (clang-cl has no __builtin_cpu_supports).
  if (IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE)) return;
#else
  if (__builtin_cpu_supports("avx2")) return;
#endif
  const char* message =
      "From Dust needs a CPU with AVX2 (Intel Haswell 2013, AMD Excavator 2015 or newer).\n"
      "Build with -DFROMDUST_SIM_AVX2=OFF for older CPUs.";
#ifdef _WIN32
  MessageBoxA(nullptr, message, "From Dust", MB_OK | MB_ICONERROR);
#else
  std::fprintf(stderr, "%s\n", message);
#endif
  std::exit(1);
}
#endif

}  // namespace

class FromdustApp : public rex::app::TitleApp {
 public:
  FromdustApp() : TitleApp("fromdust", GetRecompiledModule()) {}

  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
#if FROMDUST_SIM_AVX2
    RequireAvx2();
#endif
    REX_TRY_VOID(settings.Register(GetFromdustSettings()));
    // The player's package is the full game: with the default mask 0 the title runs as its
    // trial ("Unlock full game" in the main menu). Title layer: the config file and the
    // command line can still change it.
    REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "kernel.license_mask", "1"));
    // 16x anisotropic filtering (the SDK default is 4x): sharper terrain at grazing angles, the
    // god view looks across the ground all the time. gpu.anisotropic_override changes it.
    REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "gpu.anisotropic_override", "5"));
    // Hide the mouse cursor after 2 s without movement (the SDK default never hides it).
    REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "ui.cursor_timeout", "2"));
    // Keyboard and mouse play by default (the SDK has it off), laid out for From Dust's controls
    // (Help & Options > Controls): WASD move the Breath, left mouse absorbs (LT), right mouse
    // releases (RT), Q zooms on the selected man (LB), E switches to the global view (RB), Shift
    // speeds up the cursor (X), 1-4 pick a power (D pad), arrows move the camera, Space sends a
    // man (A), Backspace cancels (B), Tab opens the Memory of the Tribe (Back), Return pauses.
    // A controller keeps working alongside. Title layer, so the config file still wins.
    for (const auto& [name, value] : {std::pair{"hid.mnk_mode", "true"},
                                      {"hid.keybind_left_trigger", "LMB,I"},
                                      {"hid.keybind_right_trigger", "RMB,O"},
                                      {"hid.keybind_left_shoulder", "Q"},
                                      {"hid.keybind_right_shoulder", "E"},
                                      {"hid.keybind_x", "Shift,L"},
                                      {"hid.keybind_dpad_up", "1,Shift+Up"},
                                      {"hid.keybind_dpad_right", "2,Shift+Right"},
                                      {"hid.keybind_dpad_down", "3,Shift+Down"},
                                      {"hid.keybind_dpad_left", "4,Shift+Left"}}) {
      REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, name, value));
    }
    // fromdust.fps (60 by default). The title presents every second vblank (30 fps on a 60 Hz
    // console), so the guest vblank rate is twice the target. Controls, animation
    // and videos follow real time by themselves; src/fromdust_hooks.cpp holds the terrain and water
    // simulation to 30 steps per second (docs/REXGLUE_TRIAL.md, "Frame rate"). Written at the title
    // layer, so an explicit gpu.vblank_rate in the config file or on the command line still wins.
    // Applies at once when the setting changes, also from the settings overlay.
    rex::SettingsRegistry* registry = &settings;
    g_registry = registry;
    fps_binding_ = GetFromdustSettings().fps.Bind([registry](const int32_t& fps) {
      (void)registry->SetText(rex::SettingLayer::kTitle, "gpu.vblank_rate", std::to_string(2 * fps));
    });
    return {};
  }

  rex::Result<void> OnInit() override {
    REX_TRY_VOID(TitleApp::OnInit());
    // The Recomp Settings menu, F1 (ui.bind.recomp); a window is needed for it.
    if (auto added = AddRecompMenu(GetUI()); !added)
      std::fprintf(stderr, "Recomp Settings menu unavailable: %s\n", added.error().message.c_str());
    return {};
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    if (!clock_control_.joinable()) clock_control_ = std::jthread(ControlClock);
    if (const char* path = std::getenv("FROMDUST_FPS_LOG"); path && *path && !fps_log_.joinable())
      fps_log_ = std::jthread(LogFrameRate, std::string(path));
    if (const char* path = std::getenv("FROMDUST_FPS_FILE"); path && *path && g_registry && !fps_file_.joinable())
      fps_file_ = std::jthread(FollowFpsFile, std::string(path), std::ref(*g_registry));
    return TitleApp::OnTitleLaunch(title);
  }

  // "Exit game" has already asked "Are you sure you want to quit the game?" on the game's own page,
  // so Yes closes the program. The SDK's default shows a second box (Restart / Exit) that needs a
  // mouse; it stays for errors only, where it tells what went wrong.
  void OnTitleExit(rex::kernel::TitleExitReason reason) override {
    using Reason = rex::kernel::TitleExitReason;
    if (reason == Reason::kNormalExit || reason == Reason::kHardExit) {
      rex::app::RequestShutdown(0);
      return;
    }
    TitleApp::OnTitleExit(reason);
  }

  void OnStop() override {
    fps_file_ = {};
    fps_log_ = {};  // requests stop and joins
    clock_control_ = {};
    TitleApp::OnStop();
  }

 private:
  rex::ScopeGuard fps_binding_;
  std::jthread fps_log_;
  std::jthread fps_file_;
  std::jthread clock_control_;
};

REX_TITLE_APP(FromdustApp)
