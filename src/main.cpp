// fromdust - ReXGlue Recompiled Project

#define _CRT_SECURE_NO_WARNINGS
#include <rex/app/title_app.h>
#include <rex/gpu/graphics_system.h>
#include <rex/settings_registry.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stop_token>
#include <string>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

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
    // 60 fps by default. The title presents every second vblank (30 fps on a 60 Hz console);
    // 120 Hz vblanks make that 60 fps. Game speed, the terrain/water simulation, controls and
    // videos all follow real time, checked against 30 fps (docs/REXGLUE_TRIAL.md, "Frame rate").
    // gpu.vblank_rate in the config file or on the command line overrides it: 60 = the original
    // 30 fps, 240 = 120 fps. With gpu.vsync=false the vblanks run at 1 kHz and the rate is
    // unlocked.
    return settings.SetText(rex::SettingLayer::kTitle, "gpu.vblank_rate", "120");
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    if (const char* path = std::getenv("FROMDUST_FPS_LOG"); path && *path && !fps_log_.joinable())
      fps_log_ = std::jthread(LogFrameRate, std::string(path));
    return TitleApp::OnTitleLaunch(title);
  }

  void OnStop() override {
    fps_log_ = {};  // requests stop and joins
    TitleApp::OnStop();
  }

 private:
  std::jthread fps_log_;
};

REX_TITLE_APP(FromdustApp)
