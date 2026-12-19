// fromdust - ReXGlue Recompiled Project
//
// Fix: springs and drains moved too much water (or lava) above 30 fps.
//
// A source in the map (sub_8A0D4DA8 in dustai: springs, and the drains along the edge of the sea)
// adds or removes a fixed amount of matter on every frame it runs, and its fade-in counts frames.
// The scripted source (sub_8A0A7D20) also adds a fixed amount per frame while it is on. At 120 fps
// that was four times the console's amount. Here each source runs 30 times per second of game time.
// The other things that add matter (absorb and release, tides, waves) use the frame time themselves.
//
// This file is built into the dustai module. FROMDUST_SOURCES_PER_FRAME=1 (tests only) turns it off.

#include "generated/dustai_x360_f/fromdust_funcs.h"

#include "console_rate.h"

#include <rex/ppc/hook.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"  // getenv

REX_EXTERN(__imp__sub_8A0D4DA8);
REX_EXTERN(__imp__sub_8A0A7D20);

namespace {

constexpr uint32_t kFrameTime = 0x82640744;  // the game's frame time in seconds (default module)

struct Source {
    ConsoleRate rate;
    std::chrono::steady_clock::time_point last{};
};

// Only the game's main thread updates the sources.
bool Due(uint32_t object, const uint8_t* base) {
    static const bool off = std::getenv("FROMDUST_SOURCES_PER_FRAME") != nullptr;
    if (off) return true;
    static std::unordered_map<uint32_t, Source> sources;
    const auto now = std::chrono::steady_clock::now();
    if (sources.size() > 4096) sources.clear();  // objects of maps played before
    Source& source = sources[object];
    const bool fresh = now - source.last > std::chrono::milliseconds(100);
    source.last = now;
    if (fresh) {  // new, or switched on again: its first frame counts
        source.rate.Restart();
        return true;
    }
    uint32_t v;
    std::memcpy(&v, base + kFrameTime, 4);
    v = _byteswap_ulong(v);
    float frame;
    std::memcpy(&frame, &v, 4);
    return source.rate.Due(frame);
}

}  // namespace

REX_HOOK_RAW(sub_8A0D4DA8) {
    if (Due(ctx.r3.u32, base)) __imp__sub_8A0D4DA8(ctx, base);
}

REX_HOOK_RAW(sub_8A0A7D20) {
    // The same test as the game's: only while it is on.
    const auto word = [&](uint32_t address) {
        uint32_t v;
        std::memcpy(&v, base + address, 4);
        return _byteswap_ulong(v);
    };
    const bool on = !(word(ctx.r3.u32 + 12) & 1) && (word(ctx.r3.u32 + 24) & 1);
    if (!on || Due(ctx.r3.u32, base)) __imp__sub_8A0A7D20(ctx, base);
}
