// fromdust - ReXGlue Recompiled Project
//
// Cheats in the Breath's powers and in picking up matter. Built into the dustai module.
//
// The power manager (game object +80) has four D pad slots of 24 bytes at +1244: power, village
// (entity id), charge, time in use, statue, flags (1 ready, 2 in use). A village that settles at a
// totem fills a slot (sub_8A1DC8A0 -> sub_8A20D330). The last map's creation powers are 14 to 17
// (earth, lava, water, plants). Their X and B actions (sub_8A20EED0 -> sub_8A20DF48) count what was
// made at +1460 against limits at +1384, 19 of each. Bit 2 of +1580 is the game's own
// "NoCooldownMode": powers are charged at once and do not run out.
#include "generated/dustai_x360_f/fromdust_funcs.h"

#include <rex/ppc/hook.h>
#include <rex/settings_registry.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <initializer_list>

REX_EXTERN(__imp__sub_8A210E78);
REX_EXTERN(__imp__sub_8A20D330);
REX_EXTERN(__imp__sub_8A20DF48);
REX_EXTERN(__imp__sub_8A20BC90);
REX_EXTERN(__imp__sub_8A2305C8);
REX_EXTERN(__imp__sub_8A15AF00);
REX_EXTERN(__imp__sub_8A159AB8);
REX_EXTERN(__imp__sub_8A159BE8);
REX_EXTERN(__imp__sub_8A159D80);
REX_EXTERN(__imp__sub_8A159F50);
REX_EXTERN(__imp__sub_8A104A08);
REX_EXTERN(__imp__sub_8A104A48);
REX_EXTERN(__imp__sub_8A191FC0);
REX_EXTERN(__imp__sub_8A10B590);

namespace {

constexpr uint32_t kSlots = 1244, kSlotSize = 24, kSlotCount = 4;
constexpr uint32_t kPower = 0, kVillage = 4, kCharge = 8, kUsed = 12, kFlags = 20;
constexpr uint32_t kInUse = 2;
constexpr uint32_t kLimits = 1384, kCounts = 19, kManagerFlags = 1580, kNoCooldown = 2;
constexpr uint32_t kFirstCreationPower = 14, kNoPower = ~0u;
constexpr uint32_t kHeld = 1616, kHeldBefore = 1620, kGained = 1624;  // cursor: amount in the Breath
constexpr float kCellsPerUnit = 2.0f / 3.0f;          // of the ground
constexpr uint32_t kGamePointer = 0x8A28269C;  // game object: +76 texts, +80 power manager
constexpr uint32_t kNullEntity = 0x8A288C48;  // holds the id that means "no entity"

uint32_t Load(const uint8_t* base, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, base + address, 4);
    return _byteswap_ulong(v);
}
void Store(uint8_t* base, uint32_t address, uint32_t v) {
    v = _byteswap_ulong(v);
    std::memcpy(base + address, &v, 4);
}
float LoadFloat(const uint8_t* base, uint32_t address) { return std::bit_cast<float>(Load(base, address)); }
void StoreFloat(uint8_t* base, uint32_t address, float f) { Store(base, address, std::bit_cast<uint32_t>(f)); }

// A switch of the Cheats page; the setting lives in the main program.
class Switch {
public:
    explicit Switch(const char* name) : name_(name) {}
    bool On() {
        if (!setting_)
            if (auto found = rex::GetSettingsRegistry().Find(name_)) setting_ = *found;
        return setting_ && setting_->GetText() == "true";
    }

private:
    const char* name_;
    rex::SettingBase* setting_ = nullptr;
};
Switch g_all_powers("fromdust.all_powers");
Switch g_no_cooldown("fromdust.no_power_cooldown");
Switch g_instant_pickup("fromdust.instant_pickup");

bool g_given = false;       // the slots hold the cheat's powers
bool g_own_cooldown = false;  // we set the game's no cooldown bit

void EmptySlot(uint8_t* base, uint32_t slot, uint32_t power) {
    Store(base, slot + kPower, power);
    Store(base, slot + kVillage, Load(base, kNullEntity));
    StoreFloat(base, slot + kCharge, power == kNoPower ? -1.0f : 0.0f);
    StoreFloat(base, slot + kUsed, 0.0f);
    Store(base, slot + kFlags, 0);
}

// Puts a power (or none) in each slot; one in use is switched off by the game first.
void FillSlots(PPCContext& ctx, uint8_t* base, uint32_t manager, bool give) {
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        const uint32_t slot = manager + kSlots + i * kSlotSize;
        const uint32_t power = give ? kFirstCreationPower + i : kNoPower;
        if (Load(base, slot + kPower) == power) continue;
        if (Load(base, slot + kFlags) & kInUse) {
            const PPCContext saved = ctx;
            ctx.r3.u64 = manager;
            ctx.r4.u64 = i;
            ctx.r5.u64 = 0;
            sub_8A20EDE8(ctx, base);
            ctx = saved;
        }
        EmptySlot(base, slot, power);
    }
}

}  // namespace

// The power manager's update.
REX_HOOK_RAW(sub_8A210E78) {
    const uint32_t manager = ctx.r3.u32;
    const bool give = g_all_powers.On();
    if (give || g_given) {
        FillSlots(ctx, base, manager, give);
        g_given = give;
    }
    const uint32_t flags = Load(base, manager + kManagerFlags);
    if (give || g_no_cooldown.On()) {
        Store(base, manager + kManagerFlags, flags | kNoCooldown);
        g_own_cooldown = true;
    } else if (g_own_cooldown) {
        Store(base, manager + kManagerFlags, flags & ~kNoCooldown);
        g_own_cooldown = false;
    }
    __imp__sub_8A210E78(ctx, base);
}

// A village gives or loses its power: not while the cheat holds the slots. They are handed back
// empty, and then the villages fill them again.
REX_HOOK_RAW(sub_8A20D330) {
    if (!g_given) __imp__sub_8A20D330(ctx, base);
}

// "Is this the last map?" The creation powers only act (and the cursor only follows them) there.
REX_HOOK_RAW(sub_8A2305C8) {
    const uint32_t lr = uint32_t(ctx.lr);
    __imp__sub_8A2305C8(ctx, base);
    if (!g_given) return;
    const auto in = [&](uint32_t first, uint32_t end) { return lr > first && lr < end; };
    if (in(0x8A107FD8, 0x8A108968) || in(0x8A108C18, 0x8A108F70) ||  // cursor effects and sounds
        in(0x8A20AB40, 0x8A20AEA8) || in(0x8A210E78, 0x8A2114F8))    // power manager
        ctx.r3.u64 = 1;
}

// Create something at the cursor: without the limit on how many.
REX_HOOK_RAW(sub_8A20DF48) {
    if (!g_given) return __imp__sub_8A20DF48(ctx, base);
    const uint32_t limits = ctx.r3.u32 + kLimits;
    std::array<uint32_t, kCounts> saved;
    for (uint32_t i = 0; i < kCounts; ++i) {
        saved[i] = Load(base, limits + i * 4);
        Store(base, limits + i * 4, 0x7FFFFFFF);
    }
    __imp__sub_8A20DF48(ctx, base);
    for (uint32_t i = 0; i < kCounts; ++i) Store(base, limits + i * 4, saved[i]);
}

// Writing the save: without the cheat's powers and the no cooldown bit.
REX_HOOK_RAW(sub_8A20BC90) {
    const uint32_t manager = ctx.r3.u32;
    std::array<uint8_t, kSlotCount * kSlotSize> slots;
    std::memcpy(slots.data(), base + manager + kSlots, slots.size());
    const uint32_t flags = Load(base, manager + kManagerFlags);
    if (g_given)
        for (uint32_t i = 0; i < kSlotCount; ++i) EmptySlot(base, manager + kSlots + i * kSlotSize, kNoPower);
    if (g_own_cooldown) Store(base, manager + kManagerFlags, flags & ~kNoCooldown);
    __imp__sub_8A20BC90(ctx, base);
    if (g_given) std::memcpy(base + manager + kSlots, slots.data(), slots.size());
    if (g_own_cooldown) Store(base, manager + kManagerFlags, flags);
}


// The cursor's own end of step (its ball of matter, +1844, and the trail): once, after the last pass.
static bool g_passes = false;
REX_HOOK_RAW(sub_8A104A08) {
    if (!g_passes) __imp__sub_8A104A08(ctx, base);
}
REX_HOOK_RAW(sub_8A104A48) {
    if (!g_passes) __imp__sub_8A104A48(ctx, base);
}

// Picking up earth, water and lava: r3 = edit object, f1 = step time. The request at +548 has the
// most the Breath holds (+560), the radius (+564), the amount per second (+568), two averages of what
// is held (+572, +576), the strength of the trigger (+580), the amount held (+584) and a power's
// flags (+592); +636 is the cursor, +644 bit 1 "do it". A step takes up to amount * strength * time
// from every cell in the circle, row by row, until the Breath is full. One circle has less loose
// matter than the Breath can hold, so take it in passes: each an even layer, over a circle that grows.
REX_HOOK_RAW(sub_8A191FC0) {
    const uint32_t edit = ctx.r3.u32, cursor = Load(base, edit + 636);
    const float strength = LoadFloat(base, edit + 580), full = LoadFloat(base, edit + 560);
    const float held = LoadFloat(base, edit + 584), radius = LoadFloat(base, edit + 564);
    if (!(Load(base, edit + 644) & 1) || Load(base, edit + 592) || !(ctx.f1.f64 > 0 && strength > 0 && full > held) ||
        !g_instant_pickup.On())
        return __imp__sub_8A191FC0(ctx, base);

    const float rate = LoadFloat(base, edit + 568);
    const PPCContext saved = ctx;
    float gained = 0.0f;
    g_passes = true;
    double time = ctx.f1.f64;
    float now = held;
    for (const float size : {1.0f, 1.0f, 1.5f, 1.5f, 2.0f, 2.0f, 3.0f, 3.0f, 4.0f, 4.0f}) {
        const float cells = std::max(1.0f, radius * size * strength * kCellsPerUnit);
        const double layer = (full - now) / (3.14159 * cells * cells);
        StoreFloat(base, edit + 564, radius * size);
        StoreFloat(base, edit + 568, std::max(rate, float(layer / (strength * time))));
        __imp__sub_8A191FC0(ctx, base);
        now = LoadFloat(base, cursor + kHeld);
        gained = std::max(gained, LoadFloat(base, cursor + kGained));
        if (full - now < 1.0f) break;
        // Again, from what is held now; next to no time, as the step's own time has passed.
        ctx = saved;
        ctx.f1.f64 = time = 1e-5;
        StoreFloat(base, edit + 584, now);
        Store(base, edit + 572, Load(base, cursor + 1628));
        Store(base, edit + 576, Load(base, cursor + 1632));
        Store(base, edit + 644, Load(base, edit + 644) | 1);
    }
    Store(base, edit + 644, Load(base, edit + 644) & ~1u);
    g_passes = false;
    StoreFloat(base, cursor + kHeldBefore, held);
    StoreFloat(base, cursor + kGained, gained);
    // What is held (+1544) is cleared while the Breath is still empty and set again by the next step's
    // request, which never comes when nothing is left here to pick up.
    if (now > 0 && Load(base, cursor + 1544) == 0) {
        const int32_t what = int32_t(Load(base, edit + 548));
        Store(base, cursor + 1544, what == -1 ? 0x10010002 : what == -4 ? 0x10020003 : 0x10020004);
    }
    StoreFloat(base, edit + 564, radius);
    StoreFloat(base, edit + 568, rate);
    for (PPCFunc* end : {sub_8A104A08, sub_8A104A48}) {
        ctx = saved;
        ctx.r3.u64 = cursor;
        end(ctx, base);
    }
    ctx = saved;
}

// Picking up things (trees): r3 = cursor, r4 = what. The thing under the cursor (+1880) has the time
// it takes in its template (+420, +316); none means at once.
REX_HOOK_RAW(sub_8A10B590) {
    const uint32_t what = ctx.r4.u32;
    const uint32_t thing = Load(base, ctx.r3.u32 + 1880);
    const bool object = what == 2 || what == 3 || what == 8 || what == 9;
    const uint32_t kind = object && thing ? Load(base, thing + 420) : 0;
    if (!kind || !g_instant_pickup.On()) return __imp__sub_8A10B590(ctx, base);
    const uint32_t time = Load(base, kind + 316);
    Store(base, kind + 316, 0);
    __imp__sub_8A10B590(ctx, base);
    Store(base, kind + 316, time);
}

// The power icons at the top left. Each of the four (44 bytes: +28 the village's state, 1 = settled
// and connected, +32 shown) follows a village's totem; the cheat's powers have none.
static void ChangeIcon(uint8_t* base, uint32_t icon, uint32_t shown) {
    Store(base, icon + 32, shown);
    Store(base, icon + 28, ~0u);
}

REX_HOOK_RAW(sub_8A159AB8) {
    static std::array<bool, kSlotCount> ours{};
    const uint32_t hud = ctx.r3.u32, slot = ctx.r4.u32;
    const uint32_t icon = hud + slot * 44;
    if (slot >= kSlotCount) return __imp__sub_8A159AB8(ctx, base);
    if (ours[slot] != g_given) ChangeIcon(base, icon, 2);  // neither shown nor hidden: the game sends it again
    ours[slot] = g_given;
    if (!g_given) return __imp__sub_8A159AB8(ctx, base);
    if (Load(base, icon + 32) == 1) return;
    Store(base, icon + 32, 1);

    const uint32_t game = Load(base, kGamePointer);
    const uint32_t power = kFirstCreationPower + slot;
    const uint32_t statue = Load(base, Load(base, game + 80) + kSlots + slot * kSlotSize + 16);
    const PPCContext saved = ctx;
    const uint32_t frame = saved.r1.u32 - 256, text = frame + 128, id = frame + 132;
    Store(base, frame, saved.r1.u32);
    const auto call = [&](PPCFunc* function, std::initializer_list<uint32_t> args) {
        PPCRegister* registers[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8};
        ctx.r1.u64 = frame;
        size_t i = 0;
        for (uint32_t arg : args) registers[i++]->u64 = arg;
        function(ctx, base);
        return ctx.r3.u32;
    };
    Store(base, text, 0);
    Store(base, id, power);
    call(sub_8A230238, {id, id});
    if (const uint32_t name = call(sub_8A208CC0, {Load(base, game + 76), 6, Load(base, id), ~0u}))
        call(sub_8A042508, {text, name});
    call(sub_8A158E40, {hud, slot, statue + 1, 1, 1, text});
    call(sub_8A042370, {text});
    ctx = saved;
}

REX_HOOK_RAW(sub_8A159BE8) {
    if (!g_given || ctx.r4.u32 >= kSlotCount) return __imp__sub_8A159BE8(ctx, base);
    const uint32_t icon = ctx.r3.u32 + ctx.r4.u32 * 44;
    if (Load(base, icon + 32) != 1 || Load(base, icon + 28) == 1) return;
    Store(base, icon + 28, 1);
    ctx.r5.u64 = 1;
    ctx.r7.u64 = 1;
    sub_8A1581C8(ctx, base);
}

// The badges next to an icon: what that village knows (repel water, repel lava). No village, none.
REX_HOOK_RAW(sub_8A159D80) {
    if (!g_given) __imp__sub_8A159D80(ctx, base);
}
REX_HOOK_RAW(sub_8A159F50) {
    if (!g_given) __imp__sub_8A159F50(ctx, base);
}

// The panel with the icons: the game hides it until a village has settled at a totem (counts at
// +452 to +464 of the object at +0). With the cheat's powers it shows as if one had.
REX_HOOK_RAW(sub_8A15AF00) {
    if (!g_given) return __imp__sub_8A15AF00(ctx, base);
    const uint32_t count = Load(base, ctx.r3.u32) + 452;
    const uint32_t settled = Load(base, count);
    Store(base, count, std::max(settled, 1u));
    __imp__sub_8A15AF00(ctx, base);
    Store(base, count, settled);
}
