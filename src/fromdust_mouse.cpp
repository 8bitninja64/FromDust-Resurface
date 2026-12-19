// fromdust.mouse_cursor: the mouse moves the Breath (the god cursor) in the god view.
//
// The cursor's world position is [0x8A295318] + 1744 (x, y, z; z is up), which the cursor
// update in dustai (sub_8A1F4298) moves every frame by the left stick, then keeps on the map.
// Each frame the script pad object reads the left stick through sub_82592D10 (called from
// 0x8A1FA5F8). In the god view src/main.cpp locks the pointer, so the mouse reports motion. The
// hook projects the cursor to the screen with the main 3D view (view and projection captured in
// the projection hook, src/fromdust_hooks.cpp), moves that point by the mouse motion, casts it
// back onto the horizontal plane at the cursor's height and writes the result into the cursor
// position, so the Breath moves under the hand at screen speed (fromdust.mouse_sensitivity
// scales it). The left stick reads centered while the mouse steers; the game then puts the
// cursor on the terrain and the camera follows it as with the stick. Moving the left stick (or
// WASD) hands control back. An absolute pointer does not work here: the camera keeps
// re-centering on the cursor, so a still pointer away from the center drags both along.
#include "generated/default/fromdust_funcs.h"
#include "fromdust_settings.h"

#include <rex/hid/input_system.h>
#include <rex/ppc/hook.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace {

constexpr uint32_t kCursorObject = 0x8A295318;  // pointer to the object holding the cursor position
constexpr uint32_t kCursorPos = 1744;
constexpr uint32_t kLeftStickReturn = 0x8A1FA5FC;  // the script pad update's left stick read
constexpr double kPush = 0.3;  // stick deflection while the mouse moves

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

uint32_t Load32(const uint8_t* base, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, base + address, 4);
    return _byteswap_ulong(v);
}

using Clock = std::chrono::steady_clock;

std::mutex g_view_mutex;
double g_view_proj[16]{};  // world -> clip, row vectors (clip = [x y z 1] * M)
Clock::time_point g_view_time{};
std::atomic<float> g_present_aspect{16.0f / 9.0f};

bool g_active = false;
std::atomic<bool> g_god_view{false};


bool Invert(const double* m, double* out) {
    double a[4][8];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 8; ++c) a[r][c] = c < 4 ? m[r * 4 + c] : (c - 4 == r ? 1.0 : 0.0);
    for (int col = 0; col < 4; ++col) {
        int pivot = col;
        for (int r = col + 1; r < 4; ++r)
            if (std::fabs(a[r][col]) > std::fabs(a[pivot][col])) pivot = r;
        if (std::fabs(a[pivot][col]) < 1e-12) return false;
        if (pivot != col)
            for (int c = 0; c < 8; ++c) std::swap(a[pivot][c], a[col][c]);
        const double scale = 1.0 / a[col][col];
        for (int c = 0; c < 8; ++c) a[col][c] *= scale;
        for (int r = 0; r < 4; ++r) {
            if (r == col) continue;
            const double f = a[r][col];
            for (int c = 0; c < 8; ++c) a[r][c] -= f * a[col][c];
        }
    }
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) out[r * 4 + c] = a[r][c + 4];
    return true;
}

// [nx ny nz 1] * inv, divided by w.
bool Unproject(const double* inv, double nx, double ny, double nz, double* p) {
    double h[4];
    for (int c = 0; c < 4; ++c) h[c] = nx * inv[c] + ny * inv[4 + c] + nz * inv[8 + c] + inv[12 + c];
    if (std::fabs(h[3]) < 1e-12) return false;
    for (int c = 0; c < 3; ++c) p[c] = h[c] / h[3];
    return true;
}

}  // namespace

// From the projection hook, for the main 3D view: view object (view matrix at +272) and the
// projection the view now holds (+144).
void FromdustMouseCaptureView(uint8_t* base, uint32_t view_object) {
    double view[16], proj[16];
    for (int i = 0; i < 16; ++i) {
        view[i] = LoadFloat(base, view_object + 272 + i * 4);
        proj[i] = LoadFloat(base, view_object + 144 + i * 4);
    }
    // FROMDUST_VIEW_LOG=<file>: every frame the time, the camera position and direction and the cursor.
    static FILE* log = [] {
        const char* path = std::getenv("FROMDUST_VIEW_LOG");
        return path && *path ? std::fopen(path, "w") : nullptr;
    }();
    if (log) {
        static const Clock::time_point start = Clock::now();
        double eye[3];
        for (int i = 0; i < 3; ++i)
            eye[i] = -(view[12] * view[i * 4] + view[13] * view[i * 4 + 1] + view[14] * view[i * 4 + 2]);
        const uint32_t cursor = Load32(base, kCursorObject);
        float at[3]{};
        if (cursor)
            for (int i = 0; i < 3; ++i) at[i] = LoadFloat(base, cursor + kCursorPos + i * 4);
        std::fprintf(log, "%.4f  %.4f %.4f %.4f  %.5f %.5f %.5f  %.4f %.4f %.4f\n",
                     std::chrono::duration<double>(Clock::now() - start).count(), eye[0], eye[1], eye[2], view[2],
                     view[6], view[10], at[0], at[1], at[2]);
    }
    std::lock_guard lock(g_view_mutex);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            double s = 0;
            for (int k = 0; k < 4; ++k) s += view[r * 4 + k] * proj[k * 4 + c];
            g_view_proj[r * 4 + c] = s;
        }
    g_view_time = Clock::now();
}

// The aspect ratio the image is presented at (from src/main.cpp), for the letterbox bars.
void SetFromdustPresentAspect(float aspect) { g_present_aspect = aspect > 0 ? aspect : 16.0f / 9.0f; }

// True while the god view is up (the cursor exists and the main 3D view was drawn just now):
// src/main.cpp then locks the pointer, so mouse motion arrives as deltas.
bool FromdustMouseWantsLock() {
    if (!GetFromdustSettings().mouse_cursor.Get() || !g_god_view) return false;
    std::lock_guard lock(g_view_mutex);
    return Clock::now() - g_view_time < std::chrono::milliseconds(250);
}

REX_EXTERN(__imp__sub_82592D10);
REX_HOOK_RAW(sub_82592D10) {
    const uint32_t stick = ctx.r4.u32, out = ctx.r5.u32, from = uint32_t(ctx.lr);
    __imp__sub_82592D10(ctx, base);
    if (stick != 0 || from != kLeftStickReturn || !out) return;
    const uint32_t cursor = Load32(base, kCursorObject);
    g_god_view = cursor != 0;
    rex::hid::IInputSystem* input = REX_INPUT();
    if (!input || !cursor || !GetFromdustSettings().mouse_cursor.Get()) {
        g_active = false;
        return;
    }
    const rex::PointerDelta motion = input->TakeMotion();
    // The left stick (or WASD) takes over; moving the mouse takes it back.
    if (std::hypot(LoadFloat(base, out), LoadFloat(base, out + 4)) > 0.25f) {
        g_active = false;
        return;
    }
    if (motion.dx == 0 && motion.dy == 0) {
        if (g_active) StoreFloat(base, out, 0.0f), StoreFloat(base, out + 4, 0.0f);
        return;
    }
    g_active = true;
    // A small push in the direction of the motion: with the stick centered the game treats the
    // cursor as idle and pulls it to the nearest point of interest, as it does for the stick.
    {
        const double length = std::hypot(motion.dx, motion.dy);
        StoreFloat(base, out, float(kPush * motion.dx / length));
        StoreFloat(base, out + 4, float(-kPush * motion.dy / length));
    }

    double view_proj[16];
    {
        std::lock_guard lock(g_view_mutex);
        if (Clock::now() - g_view_time > std::chrono::milliseconds(250)) return;
        std::memcpy(view_proj, g_view_proj, sizeof(view_proj));
    }
    double inv[16];
    if (!Invert(view_proj, inv)) return;

    // The cursor on screen now.
    const double pos[3] = {LoadFloat(base, cursor + kCursorPos), LoadFloat(base, cursor + kCursorPos + 4),
                           LoadFloat(base, cursor + kCursorPos + 8)};
    double clip[4];
    for (int c = 0; c < 4; ++c)
        clip[c] = pos[0] * view_proj[c] + pos[1] * view_proj[4 + c] + pos[2] * view_proj[8 + c] + view_proj[12 + c];
    if (clip[3] <= 1e-6) return;
    // Moved by the mouse motion, in the image presented at g_present_aspect inside the window.
    const rex::PointerState pointer = input->GetPointer();
    double ww = pointer.window_width, wh = pointer.window_height;
    if (ww <= 0 || wh <= 0) ww = 1280, wh = 720;
    const double aspect = g_present_aspect.load();
    double rw = ww, rh = wh;
    if (ww / wh > aspect) rw = wh * aspect;
    else rh = ww / aspect;
    const double sensitivity = GetFromdustSettings().mouse_sensitivity.Get();
    const double nx = std::clamp(clip[0] / clip[3] + 2 * motion.dx * sensitivity / rw, -0.98, 0.98);
    const double ny = std::clamp(clip[1] / clip[3] - 2 * motion.dy * sensitivity / rh, -0.98, 0.9);

    double nearp[3], farp[3];
    if (!Unproject(inv, nx, ny, 0.0, nearp) || !Unproject(inv, nx, ny, 0.9, farp)) return;
    const double dir[3] = {farp[0] - nearp[0], farp[1] - nearp[1], farp[2] - nearp[2]};
    if (dir[2] > -1e-6) return;  // at or above the horizon
    const double t = (pos[2] - nearp[2]) / dir[2];
    if (t < 0) return;
    if (static FILE* log = [] { const char* p = std::getenv("FROMDUST_MOUSE_LOG"); return p && *p ? std::fopen(p, "w") : nullptr; }(); log) {
        std::fprintf(log, "motion %.0f %.0f ndc %.3f %.3f -> %.3f %.3f pos %.2f %.2f %.2f -> %.2f %.2f\n", motion.dx, motion.dy, clip[0] / clip[3], clip[1] / clip[3], nx, ny, pos[0], pos[1], pos[2], nearp[0] + t * dir[0], nearp[1] + t * dir[1]);
        std::fflush(log);
    }
    StoreFloat(base, cursor + kCursorPos, float(nearp[0] + t * dir[0]));
    StoreFloat(base, cursor + kCursorPos + 4, float(nearp[1] + t * dir[1]));
}
