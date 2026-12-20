// fromdust - ReXGlue Recompiled Project
//
// Options for shadows and for the far view.
//
// The sun's shadow is one tall texture with four square tiles (near to far), 512 pixels each. Its shadow
// object (type 3, made by sub_82168D20) holds the size, and the texture is made from it. All the rest of
// the game's code works from the size in the object, except sub_82168C10, which makes the texture the
// shadow is filtered in at a fixed 512.
//
// fromdust.shadow_resolution is the size of a tile, read when the game starts.
// fromdust.shadow_distance scales f_MaxShadowDist of every set of render settings (200 to 300 in the
// levels) as it is loaded, so a change shows on the next map.
// fromdust.distance_blur: the final pass takes a shader with or without depth of field. The effect hands
// it ENABLE_DOF (sub_821C63C0); without that the game uses its own shader without the blur.

#include "fromdust_settings.h"
#include "generated/default/fromdust_funcs.h"

#include <rex/ppc/hook.h>

#include <bit>
#include <cstdint>
#include <cstring>

REX_EXTERN(__imp__sub_82168D20);
REX_EXTERN(__imp__sub_82168C10);
REX_EXTERN(__imp__sub_821689F0);
REX_EXTERN(__imp__sub_8210DAC8);
REX_EXTERN(__imp__sub_821C63C0);

namespace {

constexpr uint32_t kTile = 512;       // the game's own
constexpr uint32_t kSunShadow = 3;    // type of shadow object
constexpr uint32_t kTileSize = 0x68;  // u16 width, u16 height in the shadow object
constexpr uint32_t kShadowFlags = 0x88;
constexpr uint32_t kCascaded = 0x10000;
constexpr uint32_t kSunSettings = 0x414;    // in the render settings
constexpr uint32_t kMaxShadowDist = 0x18;   // f_MaxShadowDist in the sun's
constexpr uint32_t kDofOption = 72;         // the ENABLE_DOF bits, 64-bit

uint32_t Load(const uint8_t* base, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, base + address, 4);
    return _byteswap_ulong(v);
}

void Store(uint8_t* base, uint32_t address, uint32_t v) {
    v = _byteswap_ulong(v);
    std::memcpy(base + address, &v, 4);
}

uint32_t g_filter_tile = 0;  // inside sub_82168C10

}  // namespace

REX_HOOK_RAW(sub_82168D20) {
    const uint32_t type = ctx.r5.u32;
    __imp__sub_82168D20(ctx, base);
    if (type != kSunShadow) return;
    static const uint32_t tile = uint32_t(GetFromdustSettings().shadow_resolution.Get());
    if (tile != kTile) Store(base, ctx.r3.u32 + kTileSize, tile << 16 | tile * 4);
}

// Makes the filter texture when there is none of the right size yet.
REX_HOOK_RAW(sub_82168C10) {
    const uint32_t manager = ctx.r3.u32, shadow = Load(base, manager + 0x80), texture = Load(base, manager + 0x90);
    const uint32_t tile = Load(base, shadow + kTileSize) >> 16;
    if (tile == kTile || !(Load(base, shadow + kShadowFlags) & kCascaded)) return __imp__sub_82168C10(ctx, base);
    if (texture && Load(base, texture + 0xC) >> 16 == tile) return;
    g_filter_tile = tile;
    __imp__sub_82168C10(ctx, base);
    g_filter_tile = 0;
}

REX_HOOK_RAW(sub_821689F0) {
    if (g_filter_tile) ctx.r4.u64 = ctx.r5.u64 = g_filter_tile;
    __imp__sub_821689F0(ctx, base);
}

// Loads one set of render settings.
REX_HOOK_RAW(sub_8210DAC8) {
    const uint32_t distance = ctx.r3.u32 + kSunSettings + kMaxShadowDist;
    __imp__sub_8210DAC8(ctx, base);
    const float factor = float(GetFromdustSettings().shadow_distance.Get());
    if (factor != 1.0f) Store(base, distance, std::bit_cast<uint32_t>(std::bit_cast<float>(Load(base, distance)) * factor));
}

REX_HOOK_RAW(sub_821C63C0) {
    if (GetFromdustSettings().distance_blur.Get()) return __imp__sub_821C63C0(ctx, base);
    const uint32_t option = ctx.r3.u32 + kDofOption;
    const uint32_t high = Load(base, option), low = Load(base, option + 4);
    Store(base, option, 0);
    Store(base, option + 4, 0);
    __imp__sub_821C63C0(ctx, base);
    Store(base, option, high);
    Store(base, option + 4, low);
}
