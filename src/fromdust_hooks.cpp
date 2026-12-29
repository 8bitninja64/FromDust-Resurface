// fromdust - ReXGlue Recompiled Project
//
// Title hooks. See docs/REXGLUE_TRIAL.md for how each one was found.

#define _CRT_SECURE_NO_WARNINGS
#include "fromdust_guest.h"
#include "fromdust_settings.h"
#include "console_rate.h"

#include <rex/ppc/hook.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {

uint32_t Load32(uint8_t* base, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, base + address, 4);
    return _byteswap_ulong(v);
}

void Store32(uint8_t* base, uint32_t address, uint32_t value) {
    value = _byteswap_ulong(value);
    std::memcpy(base + address, &value, 4);
}

// FROMDUST_SAVE_LOG=<file> appends a line for every save request and every save file load.
// Set at the first save request, which comes from the title screen.
std::atomic<bool> g_title_reached{false};

FILE* SaveLog() {
    static FILE* file = [] {
        char* value = nullptr;
        size_t length = 0;
        FILE* f = nullptr;
        if (!_dupenv_s(&value, &length, "FROMDUST_SAVE_LOG") && value && value[0]) f = std::fopen(value, "a");
        std::free(value);
        return f;
    }();
    return file;
}

}  // namespace

// Fix: "The selected storage device contains a file that is corrupted" at the title.
//
// The profile save manager keeps a state per user at manager + 384 * (user + 5):
// 0 not loaded, 1 loading, 2 loaded, 3 failed. Its request method (this function, vtable +52)
// copies the save out when the state is 2, queues a load when it is 0 or 3, and returns 0
// (refused) when it is 1. The save file loader (sub_825772F8) treats a refusal as error 21,
// which the title screen reports as a corrupted file.
//
// At boot one thread loads the profile (sub_82599A30) while another asks for the save. When the
// asking thread gets in while the load is still running, the request is refused. On the console
// the load finishes first; on a PC it loses the race in roughly one boot in three. Waiting here
// for the running load to finish gives the result the console gets. The wait is bounded, and
// after it the original method runs unchanged.
REX_EXTERN(__imp__sub_8257EE50);

REX_HOOK_RAW(sub_8257EE50) {
    g_title_reached.store(true);
    uint32_t manager = ctx.r3.u32, user = ctx.r4.u32;
    uint32_t state_address = manager + 384 * (user + 5);
    int waited_ms = 0;
    while (user < 4 && Load32(base, state_address) == 1 && waited_ms < 5000) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        waited_ms += 2;
    }
    if (FILE* log = SaveLog()) {
        std::fprintf(log, "save request: user %u state %u after waiting %d ms\n", user, Load32(base, state_address),
                     waited_ms);
        std::fflush(log);
    }
    __imp__sub_8257EE50(ctx, base);
}

// Logging only: the save file loader's result (0 = success, 21/22 = refused or failed).
REX_EXTERN(__imp__sub_825772F8);

REX_HOOK_RAW(sub_825772F8) {
    __imp__sub_825772F8(ctx, base);
    if (FILE* log = SaveLog()) {
        std::fprintf(log, "save file load result %d\n", static_cast<int32_t>(ctx.r3.u32));
        std::fflush(log);
    }
}

FromdustSettings& GetFromdustSettings() {
    static FromdustSettings settings;
    return settings;
}

// Cheat fromdust.unlock_all_levels: unlock every story map and challenge.
//
// The save (title profile setting 0x63E83FFF) is zlib data that unpacks to 2992 bytes. It starts
// with be32 0x12, 0xBAC, 0x12345678 and holds blocks of records, each record
// [0x28, 0x12345678, 0x1C, 0x12345678, flag, ...]. The flag is 1 for an unlocked entry:
// - story maps: 13 records, flags at 0x78 + 0x28 * map (a Map 3 save has maps 1-3 set),
// - challenges: 30 records, flags at 0x290 + 0x28 * challenge.
// The game unpacks it with its own zlib 1.2.3 inflate (sub_825C9B40, z_stream* in r3). After a
// finished inflate of a save, this sets every flag before the game reads the data.
REX_EXTERN(__imp__sub_825C9B40);

namespace {

constexpr uint32_t kSaveSize = 2992;
constexpr uint32_t kMapFlags = 0x78, kMapCount = 13;
constexpr uint32_t kChallengeFlags = 0x290, kChallengeCount = 30;
constexpr uint32_t kRecordSize = 0x28;

bool UnlockBlock(uint8_t* base, uint32_t save, uint32_t first_flag, uint32_t count) {
    // Check every record header first, so an unexpected layout changes nothing.
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t record = save + first_flag - 0x10 + kRecordSize * i;
        if (Load32(base, record) != kRecordSize || Load32(base, record + 4) != 0x12345678 ||
            Load32(base, record + 8) != 0x1C || Load32(base, record + 12) != 0x12345678)
            return false;
    }
    for (uint32_t i = 0; i < count; ++i) Store32(base, save + first_flag + kRecordSize * i, 1);
    return true;
}

}  // namespace

REX_HOOK_RAW(sub_825C9B40) {
    uint32_t stream = ctx.r3.u32;
    __imp__sub_825C9B40(ctx, base);
    if (static_cast<int32_t>(ctx.r3.u32) != 1 /* Z_STREAM_END */ || !GetFromdustSettings().unlock_all_levels.Get())
        return;
    uint32_t total_out = Load32(base, stream + 20), next_out = Load32(base, stream + 12);
    if (total_out != kSaveSize) return;
    uint32_t save = next_out - total_out;
    if (Load32(base, save) != 0x12 || Load32(base, save + 4) != 0xBAC || Load32(base, save + 8) != 0x12345678)
        return;
    bool maps = UnlockBlock(base, save, kMapFlags, kMapCount);
    bool challenges = UnlockBlock(base, save, kChallengeFlags, kChallengeCount);
    if (FILE* log = SaveLog()) {
        std::fprintf(log, "unlock_all_levels: maps %s, challenges %s\n", maps ? "unlocked" : "layout not recognised",
                     challenges ? "unlocked" : "layout not recognised");
        std::fflush(log);
    }
}

// Options fromdust.skip_intro and fromdust.skip_cinematics.
//
// The game opens its videos through BinkOpen (sub_82607B60, from the wrapper sub_822A7380). The
// boot plays two before the title: the Ubisoft logo (179 frames) and the Dolby logo (119), both
// 1280x720. Making the open fail leaves the game on a black screen, so instead a skipped video
// gets a frame count of 1 (HBINK + 8) right after it opens: it shows one frame and the game moves
// on as when a video ends.
// - skip_intro: the first two videos, before the title. The rating and Bink screens are timed
//   pictures; src/main.cpp runs the guest clock fast through them (FromdustBootProgress).
// - skip_cinematics: every later video.
namespace {
std::atomic<int> g_boot_videos{0};
std::atomic<int> g_open_videos{0};
std::atomic<int64_t> g_last_boot_video_ms{0};

int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
}  // namespace

FromdustBootProgress GetFromdustBootProgress() {
    return {g_boot_videos.load(), (NowMs() - g_last_boot_video_ms.load()) / 1000.0, g_title_reached.load()};
}

REX_EXTERN(__imp__sub_82607B60);

REX_HOOK_RAW(sub_82607B60) {
    __imp__sub_82607B60(ctx, base);
    uint32_t bink = ctx.r3.u32;
    if (!bink) return;
    g_open_videos.fetch_add(1);
    const FromdustSettings& settings = GetFromdustSettings();
    bool boot = !g_title_reached.load() && g_boot_videos.load() < 2;
    if (boot) {
        g_boot_videos.fetch_add(1);
        g_last_boot_video_ms.store(NowMs());
    }
    if (boot ? !settings.skip_intro.Get() : !settings.skip_cinematics.Get()) return;
    if (FILE* log = SaveLog()) {
        std::fprintf(log, "%s: video %u x %u, %u frames, skipped\n", boot ? "skip_intro" : "skip_cinematics",
                     Load32(base, bink), Load32(base, bink + 4), Load32(base, bink + 8));
        std::fflush(log);
    }
    Store32(base, bink + 8, 1);
}

// Option fromdust.aspect_ratio: ultrawide (Hor+).
//
// The game builds each view's projection and hands it to sub_8210B038(view, projection, ...),
// which copies it into the view object (the god view's lands at [0x826387DC] + 0x90; found with a
// write watch on the shader-constant copy made by sub_8215C458). The 3D projection uses the
// render size as its aspect: m11 / m00 = 1024 / 600 (K3D display object [0x82638B58] + 0x2C,
// + 0x30). When the option is set, a perspective matrix (m23 = +-1, m33 = 0) with exactly that
// aspect gets m00 = m11 / target before the copy, so the view widens and keeps its height.
// Shadow and other projections have another aspect and stay untouched. The 1024x600 image is
// then presented at the target aspect (gpu.xenos.present_aspect, src/main.cpp).
namespace {
std::atomic<float> g_target_aspect{0.0f};

float LoadFloat(uint8_t* base, uint32_t address) {
    uint32_t v = Load32(base, address);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

void StoreFloat(uint8_t* base, uint32_t address, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    Store32(base, address, v);
}
}  // namespace

std::atomic<bool> g_ui_hidden{false};
void SetFromdustUiHidden(bool hidden) { g_ui_hidden.store(hidden); }

void SetFromdustAspect(float aspect) {
    g_target_aspect.store(aspect);
}

REX_EXTERN(__imp__sub_8210B038);

void FromdustMouseCaptureView(uint8_t* base, uint32_t view_object);

REX_HOOK_RAW(sub_8210B038) {
    const float target = g_target_aspect.load();
    const uint32_t m = ctx.r4.u32;
    const uint32_t k3d = Load32(base, 0x82638B58);
    const uint32_t view_object = ctx.r3.u32;
    bool main_view = false;
    if (m && k3d) {
        const float m00 = LoadFloat(base, m), m11 = LoadFloat(base, m + 20);
        const float m23 = LoadFloat(base, m + 44), m33 = LoadFloat(base, m + 60);
        const uint32_t width = Load32(base, k3d + 0x2C), height = Load32(base, k3d + 0x30);
        if (width && height && m00 > 0 && m33 == 0 && std::fabs(std::fabs(m23) - 1) < 1e-4f) {
            const float screen = float(width) / float(height);
            if (std::fabs(m11 / m00 - screen) < 1e-3f * screen) {
                main_view = true;
                if (target <= 0) {
                    // fromdust.aspect_ratio = original: the game's own view.
                } else if (target >= screen) {
                    // Wider (16:9 too: the game shows its 1024x600 image 4% stretched): Hor+.
                    const float new_m00 = m11 / target;
                    StoreFloat(base, m + 32, LoadFloat(base, m + 32) * (new_m00 / m00));  // m20, off-center
                    StoreFloat(base, m, new_m00);
                } else {
                    // Narrower, such as 16:10 (Steam Deck): keep the width, show more height (Vert+).
                    const float new_m11 = m00 * target;
                    StoreFloat(base, m + 36, LoadFloat(base, m + 36) * (new_m11 / m11));  // m21
                    StoreFloat(base, m + 20, new_m11);
                }
            }
        }
        // The Flash UI (HUD, menus, subtitles) is drawn with an orthographic 1280x720 projection
        // (m00 = 2/1280, m11 = -2/720, m30 = -1, m31 = 1). It is fitted to a centered 16:9 area.
        if (target > 0 && m33 == 1 && m23 == 0 && std::fabs(m00 * 1280 - 2) < 1e-4f && std::fabs(m11 * 720 + 2) < 1e-4f) {
            if (g_ui_hidden.load()) StoreFloat(base, m + 48, 100);  // m30: far to the right
            else if (target > 16.0f / 9.0f) {
                const float scale = (16.0f / 9.0f) / target;
                StoreFloat(base, m, m00 * scale);
                StoreFloat(base, m + 48, LoadFloat(base, m + 48) * scale);  // m30
            } else if (target < 16.0f / 9.0f) {
                const float scale = target / (16.0f / 9.0f);
                StoreFloat(base, m + 20, m11 * scale);
                StoreFloat(base, m + 52, LoadFloat(base, m + 52) * scale);  // m31
            }
        }
    }
    __imp__sub_8210B038(ctx, base);
    if (main_view) FromdustMouseCaptureView(base, view_object);
}

// BinkClose (sub_826083E8): with the open count from the BinkOpen hook, tells src/main.cpp when a
// video is on screen, so fromdust.aspect_ratio presents it at 16:9 instead of stretched.
REX_EXTERN(__imp__sub_826083E8);

REX_HOOK_RAW(sub_826083E8) {
    if (ctx.r3.u32 && g_open_videos.load() > 0) g_open_videos.fetch_sub(1);
    __imp__sub_826083E8(ctx, base);
}

bool FromdustVideoOpen() {
    return g_open_videos.load() > 0;
}

// Fix: water, lava and sand ran too fast above 30 fps.
//
// 1. The terrain simulator (the GalileoSimulatorWater modules) has no step time: every step moves
//    matter by fixed amounts, and the game starts one step per frame (measured: 30 steps/s at 30 fps,
//    117 at 120 fps). sub_823114A8(kernel interface, start) starts the step for this frame. With
//    start = 0, which the game itself uses while paused, the frame runs without a step and keeps the
//    simulator's last result.
// 2. The terrain renderer (sub_8214F888, once per frame) has passes that draw over their own last
//    result by a fixed amount per frame: the streaks that drift along the flow on water and lava
//    (sub_8214D6E0), the smoothed flow map (sub_8214E950) and a third blended map (sub_8214DD28).
//    Two helpers belong to them: sub_8214E168 swaps the two streak textures (object + 496), and
//    sub_8214CC30 raises the one-frame signals that restart the streak noise.
//
// Both now run 30 times per second of game time, and the passes run on the frames that have a step.
// Everything else in the renderer follows the game clock and still runs every frame.
//
// FROMDUST_SIM_LOG=<file> logs the counts per second. FROMDUST_SIM_PER_FRAME=1 or 2 (tests only)
// turns both limits off, or only the second.
REX_EXTERN(__imp__sub_823114A8);
REX_EXTERN(__imp__sub_8214F888);
REX_EXTERN(__imp__sub_8214D6E0);
REX_EXTERN(__imp__sub_8214E950);
REX_EXTERN(__imp__sub_8214DD28);
REX_EXTERN(__imp__sub_8214E168);
REX_EXTERN(__imp__sub_8214CC30);

namespace {

using FrameClock = std::chrono::steady_clock;

int SimulatorTestMode() {
    static const int mode = [] {
        const char* value = std::getenv("FROMDUST_SIM_PER_FRAME");
        return value ? std::atoi(value) : 0;
    }();
    return mode;
}

std::atomic<bool> g_step_requested{false}, g_step_started{false};
std::atomic<uint32_t> g_requests{0}, g_steps{0}, g_surface_frames{0}, g_surface_passes{0};
bool g_surface_due = true;  // only used inside sub_8214F888

}  // namespace

REX_HOOK_RAW(sub_823114A8) {
    static ConsoleRate rate;
    if (ctx.r4.u32) {
        // The game's own frame time, so the simulator keeps up with a fast-forwarded cinematic.
        const bool due = rate.Due(LoadFloat(base, 0x82640744)) || SimulatorTestMode() == 1;
        ++g_requests;
        if (due) {
            ++g_steps;
            g_step_started = true;
        } else {
            ctx.r4.u64 = 0;
        }
        g_step_requested = true;
    }
    __imp__sub_823114A8(ctx, base);
}

REX_HOOK_RAW(sub_8214F888) {
    // Without a request the game is paused; the passes then keep their own time.
    static ConsoleRate paused_rate;
    static FrameClock::time_point last;
    const FrameClock::time_point now = FrameClock::now();
    const bool paused_due = paused_rate.Due(std::chrono::duration<double>(now - last).count());
    last = now;
    const bool started = g_step_started.exchange(false);
    g_surface_due = (g_step_requested.exchange(false) ? started : paused_due) || SimulatorTestMode() != 0;
    ++g_surface_frames;
    if (g_surface_due) ++g_surface_passes;

    static FILE* log = [] {
        const char* path = std::getenv("FROMDUST_SIM_LOG");
        return path && *path ? std::fopen(path, "w") : nullptr;
    }();
    static FrameClock::time_point log_start = FrameClock::now();
    if (log && FrameClock::now() - log_start >= std::chrono::seconds(1)) {
        log_start = FrameClock::now();
        const uint32_t requests = g_requests.exchange(0), steps = g_steps.exchange(0);
        const uint32_t frames = g_surface_frames.exchange(0), passes = g_surface_passes.exchange(0);
        std::fprintf(log, "%u requests, %u steps; %u frames, %u surface passes\n", requests, steps, frames, passes);
        std::fflush(log);
    }
    __imp__sub_8214F888(ctx, base);
    g_surface_due = true;
}

REX_HOOK_RAW(sub_8214E168) {
    // It swaps the streak textures. Without a pass to fill the new one, keep the current one.
    uint8_t& current = base[ctx.r3.u32 + 496];
    const uint8_t previous = current;
    __imp__sub_8214E168(ctx, base);
    if (!g_surface_due) current = previous;
}

REX_HOOK_RAW(sub_8214D6E0) {
    if (g_surface_due) __imp__sub_8214D6E0(ctx, base);
}

REX_HOOK_RAW(sub_8214E950) {
    if (g_surface_due) __imp__sub_8214E950(ctx, base);
}

REX_HOOK_RAW(sub_8214DD28) {
    if (g_surface_due) __imp__sub_8214DD28(ctx, base);
}

REX_HOOK_RAW(sub_8214CC30) {
    if (g_surface_due) __imp__sub_8214CC30(ctx, base);
}
