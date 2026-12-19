// fromdust - ReXGlue Recompiled Project
//
// Fix: the nature sounds (water, lava, sand and wind around the camera) followed changes too fast
// above 30 fps.
//
// sub_8A1BEC88(_, count, sounds, kind) in dustai moves four levels of every sound (84 bytes each)
// toward their targets by a fixed part of the distance per frame (sound + 24). Here that part is
// changed for the length of the frame, so the levels take the same time at every frame rate.
//
// This file is built into the dustai module.

#include "generated/dustai_x360_f/fromdust_funcs.h"

#include <rex/ppc/hook.h>

#include <cmath>
#include <cstdint>
#include <cstring>

REX_EXTERN(__imp__sub_8A1BEC88);

namespace {

constexpr uint32_t kFrameTime = 0x82640744;  // the game's frame time in seconds (default module)
constexpr uint32_t kSoundSize = 84, kPart = 24, kMaxSounds = 64;

float LoadFloat(const uint8_t* base, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, base + address, 4);
    v = _byteswap_ulong(v);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

void StoreFloat(uint8_t* base, uint32_t address, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    v = _byteswap_ulong(v);
    std::memcpy(base + address, &v, 4);
}

}  // namespace

REX_HOOK_RAW(sub_8A1BEC88) {
    const uint32_t count = ctx.r4.u32, sounds = ctx.r5.u32;
    const float frames = LoadFloat(base, kFrameTime) * 30.0f;  // console frames in this one
    if (count > kMaxSounds || !(frames > 0.0f && frames < 0.9f)) {
        __imp__sub_8A1BEC88(ctx, base);
        return;
    }
    float parts[kMaxSounds];
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t address = sounds + i * kSoundSize + kPart;
        parts[i] = LoadFloat(base, address);
        if (parts[i] > 0.0f && parts[i] < 1.0f) StoreFloat(base, address, 1.0f - std::pow(1.0f - parts[i], frames));
    }
    __imp__sub_8A1BEC88(ctx, base);
    for (uint32_t i = 0; i < count; ++i) StoreFloat(base, sounds + i * kSoundSize + kPart, parts[i]);
}
