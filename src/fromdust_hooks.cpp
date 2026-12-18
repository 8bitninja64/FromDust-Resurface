// fromdust - ReXGlue Recompiled Project
//
// Title hooks. See docs/REXGLUE_TRIAL.md for how each one was found.

#define _CRT_SECURE_NO_WARNINGS
#include "generated/default/fromdust_funcs.h"
#include "fromdust_settings.h"

#include <rex/ppc/hook.h>

#include <atomic>
#include <chrono>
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

void Store32(uint8_t* base, uint32_t address, uint32_t value) {
    value = _byteswap_ulong(value);
    std::memcpy(base + address, &value, 4);
}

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
