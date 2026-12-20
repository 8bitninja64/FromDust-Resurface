// fromdust - ReXGlue Recompiled Project
//
// Fix: the god view shook above 30 fps when water rose or fell under the cursor or the camera.
//
// The terrain simulator's result changes 30 times per second (see src/fromdust_hooks.cpp), and the
// god view (sub_8A2027E0 in dustai) takes two heights from it:
//   - the point it looks at: sub_8A1FF3B0 copies the cursor position, which lies on the water, to
//     behaviour + 16 (x, y, z);
//   - the lowest height it may have: ground (sub_8A24FC90) + water (sub_8A04FEB0) + a clearance.
//     The blend between a cinematic and the god view (sub_8A1FE6B8) does the same.
// Above 30 fps the camera then stood still for some frames and jumped on the next, and because the
// engine aims the camera one frame behind its height, every jump also tilted the picture for one
// frame. Here both heights move to each new value over one simulator step. At 30 fps and below
// nothing changes, and everything else in the game still gets the exact heights.
//
// Options fromdust.camera_distance and fromdust.field_of_view. The god view is a blend of a low camera
// (the normal view) and a high one (the global view, RB), each with its own values (see kFields).
// They are scaled while the camera runs, so the ground clearance, the culling and the Breath on the
// screen all follow. The global view keeps its distance: farther back it ends up behind the mountains.
//
// This file is built into the dustai module. FROMDUST_CAMERA_RAW=1 (tests only) turns it off.

#include "generated/dustai_x360_f/fromdust_funcs.h"

#include <rex/ppc/hook.h>
#include <rex/settings_registry.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"  // getenv

REX_EXTERN(__imp__sub_8A2027E0);
REX_EXTERN(__imp__sub_8A1FF3B0);
REX_EXTERN(__imp__sub_8A24FC90);
REX_EXTERN(__imp__sub_8A04FEB0);

namespace {

constexpr uint32_t kFrameTime = 0x82640744;  // the game's frame time in seconds (default module)
constexpr double kStep = 1.0 / 30.0;         // the simulator's step

// Return addresses of the two calls in sub_8A2027E0 and in sub_8A1FE6B8.
constexpr uint32_t kGroundReturns[] = {0x8A202AA0, 0x8A1FE894};
constexpr uint32_t kWaterReturns[] = {0x8A202AAC, 0x8A1FE8A0};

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

// Call once per frame. Only the game's main thread runs the camera.
class HeightFilter {
  public:
    double Follow(double height, double frame) {
        static const bool off = std::getenv("FROMDUST_CAMERA_RAW") != nullptr;
        const auto now = std::chrono::steady_clock::now();
        // After a pause, a cut or a map change there is nothing to follow.
        const bool fresh = now - last_ > std::chrono::milliseconds(100);
        last_ = now;
        if (off || fresh || frame > 0.9 * kStep || frame <= 0) {
            height_ = target_ = height;
            return height;
        }
        if (height != target_) {
            target_ = height;
            speed_ = std::fabs(target_ - height_) / kStep;
        }
        const double move = speed_ * frame;
        height_ += std::clamp(target_ - height_, -move, move);
        return height_;
    }

  private:
    std::chrono::steady_clock::time_point last_{};
    double height_ = 0, target_ = 0, speed_ = 0;
};

HeightFilter g_focus, g_floor;
double g_ground = 0;

bool CalledFrom(const uint32_t (&returns)[2], uint32_t lr) { return lr == returns[0] || lr == returns[1]; }

}  // namespace

REX_HOOK_RAW(sub_8A24FC90) {
    const bool camera = CalledFrom(kGroundReturns, uint32_t(ctx.lr));
    __imp__sub_8A24FC90(ctx, base);
    if (camera) g_ground = ctx.f1.f64;
}

REX_HOOK_RAW(sub_8A04FEB0) {
    const bool camera = CalledFrom(kWaterReturns, uint32_t(ctx.lr));
    __imp__sub_8A04FEB0(ctx, base);
    // The caller adds the ground height to this result.
    if (camera) ctx.f1.f64 = float(g_floor.Follow(g_ground + ctx.f1.f64, LoadFloat(base, kFrameTime)) - g_ground);
}

namespace {

// A number setting of the main program.
class Factor {
  public:
    explicit Factor(const char* name) : name_(name) {}
    float Get() {
        if (!setting_)
            if (auto found = rex::GetSettingsRegistry().Find(name_)) setting_ = *found;
        const double value = setting_ ? std::strtod(setting_->GetText().c_str(), nullptr) : 1.0;
        return value > 0 ? float(value) : 1.0f;
    }

  private:
    const char* name_;
    rex::SettingBase* setting_ = nullptr;
};
Factor g_distance("fromdust.camera_distance");
Factor g_field("fromdust.field_of_view");

// Wider by `factor` on the screen, for a full angle in radians.
float Widen(float angle, float factor) {
    return 2.0f * std::atan(std::tan(std::clamp(angle, 0.01f, 3.0f) * 0.5f) * factor);
}

// Values of the behaviour object, which the game loads from the level every frame.
enum class Scale { kLength, kAngle };
struct Field {
    uint32_t offset;
    Scale scale;
};
constexpr Field kFields[] = {
    {124, Scale::kLength},                        // low camera: distance
    {120, Scale::kAngle}, {252, Scale::kAngle},  // both: field of view
    {72, Scale::kLength},                         // low: height above the ground below it,
    {112, Scale::kLength},                        // and above the point it looks at
};
constexpr int kFieldCount = int(std::size(kFields));
float g_original[kFieldCount], g_changed[kFieldCount];
bool g_god_view = false;  // inside sub_8A2027E0

}  // namespace

REX_HOOK_RAW(sub_8A2027E0) {
    const uint32_t behaviour = ctx.r3.u32;
    g_god_view = true;
    __imp__sub_8A2027E0(ctx, base);
    g_god_view = false;
    for (int i = 0; i < kFieldCount; ++i)
        if (g_changed[i] != g_original[i] && LoadFloat(base, behaviour + kFields[i].offset) == g_changed[i])
            StoreFloat(base, behaviour + kFields[i].offset, g_original[i]);
}

// sub_8A2027E0 calls this right after it has loaded the camera's values for this frame.
REX_HOOK_RAW(sub_8A1FF3B0) {
    const uint32_t behaviour = ctx.r3.u32;
    const float distance = g_distance.Get(), field = g_field.Get();
    for (int i = 0; g_god_view && i < kFieldCount; ++i) {
        g_original[i] = g_changed[i] = LoadFloat(base, behaviour + kFields[i].offset);
        if ((kFields[i].scale == Scale::kAngle ? field : distance) == 1.0f) continue;
        g_changed[i] = kFields[i].scale == Scale::kAngle ? Widen(g_original[i], field) : g_original[i] * distance;
        StoreFloat(base, behaviour + kFields[i].offset, g_changed[i]);
    }
    __imp__sub_8A1FF3B0(ctx, base);
    const double height = LoadFloat(base, behaviour + 24);
    StoreFloat(base, behaviour + 24, float(g_focus.Follow(height, LoadFloat(base, kFrameTime))));
}
