// fromdust - ReXGlue Recompiled Project

#include <rex/app/title_app.h>
#include <rex/gpu/graphics_system.h>
#include <rex/chrono.h>
#include <rex/settings_registry.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <numeric>
#include <utility>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "fromdust_code.h"
#include "fromdust_keys.h"
#include "fromdust_launcher.h"
#include "fromdust_launcher_art.h"
#include "fromdust_menu.h"
#include "fromdust_remap.h"
#include "fromdust_saves.h"
#include "fromdust_settings.h"
#include "fromdust_setup.h"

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
    TickFromdustRemap();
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

// The terrain/water simulator modules are built with AVX2 (src/fromdust_code.cpp). They
// load after this check, so a CPU without AVX2 gets a clear message instead of a crash.
bool HasAvx2() {
#ifdef _WIN32
#ifndef PF_AVX2_INSTRUCTIONS_AVAILABLE
#define PF_AVX2_INSTRUCTIONS_AVAILABLE 40
#endif
  // Checks the CPU and that the OS saves the AVX state (clang-cl has no __builtin_cpu_supports).
  return IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE);
#else
  return __builtin_cpu_supports("avx2");
#endif
}
constexpr const char* kNeedsAvx2 = "From Dust needs a CPU with AVX2 (Intel Haswell 2013, AMD Excavator 2015 or newer).";

}  // namespace

class FromdustApp : public rex::app::TitleApp {
 public:
  FromdustApp(rex::kernel::RecompiledModule& code, const std::filesystem::path& game)
      : TitleApp("fromdust", code), game_(game) {}

  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    REX_TRY_VOID(settings.Register(GetFromdustSettings()));
    // One settings file for the menus and the launcher, which edits files called .ini
    // (docs/LAUNCHER.md). It is the SDK's TOML all the same.
    REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "app.config_file", "{app.root}/FromDust.ini"));
    REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "ui.title", "From Dust " FROMDUST_VERSION));
    if (!game_.empty()) {
      const std::u8string game = game_.generic_u8string();
      REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "title.game_root", std::string(game.begin(), game.end())));
    }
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
    REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, "hid.mnk_mode", "true"));
    for (const fromdust_keys::Control& control : fromdust_keys::kControls)
      REX_TRY_VOID(settings.SetText(rex::SettingLayer::kTitle, control.keybind, control.keys));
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
    // fromdust.speakers: read once, before the audio device opens.
    speakers_binding_ = GetFromdustSettings().speakers.Bind([registry](const std::string& speakers) {
      (void)registry->SetText(rex::SettingLayer::kTitle, "apu.force_stereo", speakers == "stereo" ? "true" : "false");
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
    StartFromdustSaves();
    if (!clock_control_.joinable()) clock_control_ = std::jthread(ControlClock);
    if (!launcher_art_.joinable()) launcher_art_ = std::jthread([game = game_] { fromdust_art::Make(game); });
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
    StopFromdustSaves();
  }

 private:
  std::filesystem::path game_;
  rex::ScopeGuard fps_binding_;
  rex::ScopeGuard speakers_binding_;
  std::jthread fps_log_;
  std::jthread fps_file_;
  std::jthread clock_control_;
  std::jthread launcher_art_;
};

namespace {

namespace fs = std::filesystem;

int ShowError(const std::string& message) {
  std::fprintf(stderr, "%s\n", message.c_str());
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "From Dust", message.c_str(), nullptr);
  return 1;
}

// Output for a start by hand: the launcher and the tests give this program pipes of their own.
void OpenConsole([[maybe_unused]] bool new_window) {
#ifdef _WIN32
  if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_UNKNOWN) return;
  if (!AttachConsole(ATTACH_PARENT_PROCESS) && !(new_window && AllocConsole())) return;
  FILE* file = nullptr;
  (void)freopen_s(&file, "CONOUT$", "w", stdout);
  (void)freopen_s(&file, "CONOUT$", "w", stderr);
#endif
}

fs::path PathArgument(const rex::CLIArgList& args, const char* name) {
  const auto value = args.Get(name);
  return value ? fs::path(std::u8string(value->begin(), value->end())) : fs::path();
}

// Without the launcher: which file is the game? Nothing when the player cancels, and an error when it cannot be asked
// (Linux without a desktop portal and zenity).
fs::path AskForGame(std::string& error) {
  if (!SDL_Init(SDL_INIT_VIDEO)) return error = SDL_GetError(), fs::path();
  struct Answer {
    std::atomic<bool> given{false};
    std::string path, error;
  } answer;
  const SDL_PropertiesID ask = SDL_CreateProperties();
  SDL_SetStringProperty(ask, SDL_PROP_FILE_DIALOG_TITLE_STRING, "Choose your copy of From Dust (the Xbox 360 package)");
  SDL_ShowFileDialogWithProperties(
      SDL_FILEDIALOG_OPENFILE,
      [](void* user, const char* const* files, int) {
        auto& answer = *static_cast<Answer*>(user);
        if (!files) answer.error = SDL_GetError();
        else if (*files) answer.path = *files;
        answer.given = true;
      },
      &answer, ask);
  while (!answer.given) {
    SDL_PumpEvents();
    SDL_Delay(20);
  }
  SDL_DestroyProperties(ask);
  SDL_Quit();
  error = answer.error;
  return fs::path(std::u8string(answer.path.begin(), answer.path.end()));
}

// Settings of versions before the launcher are taken over. A file that the launcher made starts with
// INI comments (;), and the SDK ignores the whole file for them: they become TOML ones (#).
void PrepareSettingsFile() {
  const fs::path folder = fromdust_code::GameFolder(), path = folder / "FromDust.ini";
  std::error_code ec;
  if (!fs::exists(path, ec)) {
    fs::copy_file(folder / "fromdust.toml", path, ec);
    return;
  }
  std::string text;
  {
    std::ifstream file(path, std::ios::binary);
    text.assign(std::istreambuf_iterator<char>(file), {});
  }
  bool changed = false;
  for (size_t line = 0; line < text.size();) {
    const size_t first = text.find_first_not_of(" \t", line);
    if (first != std::string::npos && text[first] == ';') {
      text[first] = '#';
      changed = true;
    }
    line = text.find('\n', line);
    if (line == std::string::npos) break;
    ++line;
  }
  if (!changed) return;
  const fs::path next = folder / "FromDust.ini.new";
  std::ofstream file(next, std::ios::binary | std::ios::trunc);
  file << text;
  file.close();
  if (file) fs::rename(next, path, ec);
}

// FromDust.exe [--game=<package or folder>] [settings]   plays; opens the launcher when started bare
// FromDust.exe --prepare --game=<...>                    makes the game modules once
// FromDust.exe --version
int FromdustMain(const rex::CLIArgList& args) {
  if (args.Has("version")) {
    OpenConsole(false);
    std::printf("From Dust %s\n", FROMDUST_VERSION);
    return 0;
  }
  if (args.Has("prepare")) {
    OpenConsole(false);
    if (!HasAvx2()) {
      std::printf("error: %s\n", kNeedsAvx2);
      return 1;
    }
    return fromdust_setup::Prepare(PathArgument(args, "game"));
  }
  if (args.GetOptions().empty() && args.GetPositionals().empty() && fromdust_launcher::OpenInsteadOfGame()) return 0;

  if (!HasAvx2()) return ShowError(kNeedsAvx2);
  // --title.game_root (tests) goes to the SDK as it is.
  fs::path game;
  if (const fs::path given = PathArgument(args, "game"); !given.empty()) {
    game = fromdust_setup::FindGame(given);
    if (game.empty()) return ShowError("From Dust for Xbox 360 was not found in the chosen folder.");
  } else if (!args.Has("title.game_root")) {
    game = fromdust_setup::RememberedGame();
    if (game.empty()) {
      std::string error;
      const fs::path chosen = AskForGame(error);
      if (!error.empty())
        return ShowError("Start the program once with --game=<your copy of From Dust>: it cannot ask for it here (" + error + ").");
      if (chosen.empty()) return 0;
      game = fromdust_setup::FindGame(chosen);
      if (game.empty()) return ShowError("That file is not From Dust for Xbox 360.");
    }
  }
  if (!fromdust_code::Ready()) {
    OpenConsole(true);
    std::printf("The first start makes the game's code from your copy. This takes a few minutes, once.\n");
    if (fromdust_setup::Prepare(game.empty() ? PathArgument(args, "title.game_root") : game) != 0)
      return ShowError("The game's code could not be made. The console output tells why.");
#ifdef _WIN32
    FreeConsole();
#endif
  } else if (!game.empty() && args.Has("game")) {
    fromdust_setup::RememberGame(game);
  }

  std::string error;
  rex::kernel::RecompiledModule* code = fromdust_code::Load(error);
  if (!code) return ShowError(error);
  PrepareSettingsFile();

  // The app would report --game as an unknown setting.
  std::vector<std::string> rest;
  const auto all = args.GetAll();
  for (size_t i = 0; i < all.size(); ++i) {
    if (all[i] == "--game") ++i;
    else if (!all[i].starts_with("--game=")) rest.push_back(all[i]);
  }
  FromdustApp app(*code, game);
  if (app.Init(rex::CLIArgList::Parse(rest)) && app.LaunchTitle()) app.Run();
  return app.Shutdown();
}

}  // namespace

REX_DETAIL_ENTRY_POINTS(FromdustMain)
