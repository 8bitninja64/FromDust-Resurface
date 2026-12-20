// Surround sound. The game always mixes six channels; sub_8254E288 (its XAudio render thread) hands
// each frame of 6 x 256 big endian floats (front left and right, center, bass, rear left and right)
// to its limiter sub_8254E040 and then to the system, which plays all six on a 5.1 device and folds
// them down on a stereo one.
//
// In play the game leaves the bass channel silent (only the boot logos use it), so on a 5.1 device the
// subwoofer gets the low end of the other channels, below about 90 Hz (fromdust.subwoofer_bass).
//
// FROMDUST_AUDIO_LOG=<file> appends each channel's level once a second.
#define _CRT_SECURE_NO_WARNINGS
#include "generated/default/fromdust_funcs.h"
#include "fromdust_settings.h"

#include <rex/apu/audio_system.h>
#include <rex/ppc/hook.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int kChannels = 6, kSamples = 256, kFramesPerSecond = 48000 / kSamples;

float LoadFloat(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    v = _byteswap_ulong(v);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

void StoreFloat(uint8_t* p, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    v = _byteswap_ulong(v);
    std::memcpy(p, &v, 4);
}

// Two Butterworth low passes in a row (24 dB per octave).
struct LowPass {
    static constexpr double kFrequency = 90;
    double z[2][2]{};
    double b0, a1, a2;
    LowPass() {
        const double k = std::tan(3.14159265358979 * kFrequency / 48000), norm = 1 / (1 + std::sqrt(2.0) * k + k * k);
        b0 = k * k * norm;
        a1 = 2 * (k * k - 1) * norm;
        a2 = (1 - std::sqrt(2.0) * k + k * k) * norm;
    }
    double Step(double x) {
        for (auto& s : z) {
            const double y = b0 * x + s[0];
            s[0] = 2 * b0 * x - a1 * y + s[1];
            s[1] = b0 * x - a2 * y;
            x = y;
        }
        return x;
    }
};

// Only the game's render thread comes here and below.
void AddBass(uint8_t* frame) {
    constexpr double kLevel = 0.3;  // devices play the bass channel 10 dB louder than the others
    static LowPass low_pass;
    rex::apu::IAudioSystem* audio = REX_AUDIO();
    const double gain = kLevel * GetFromdustSettings().subwoofer_bass.Get();
    if (gain <= 0 || !audio || audio->GetOutputChannels() != kChannels) return;
    const auto at = [frame](int channel, int n) { return frame + 4 * (channel * kSamples + n); };
    for (int n = 0; n < kSamples; ++n) {
        double sum = 0;
        for (int c : {0, 1, 2, 4, 5}) sum += LoadFloat(at(c, n));
        StoreFloat(at(3, n), float(LoadFloat(at(3, n)) + gain * low_pass.Step(sum)));
    }
}

void LogLevels(const uint8_t* frame) {
    static FILE* file = [] {
        const char* path = std::getenv("FROMDUST_AUDIO_LOG");
        return path && *path ? std::fopen(path, "a") : nullptr;
    }();
    if (!file) return;
    static double sum[kChannels];
    static int frames = 0, second = 0;
    for (int c = 0; c < kChannels; ++c)
        for (int n = 0; n < kSamples; ++n) {
            const double s = LoadFloat(frame + 4 * (c * kSamples + n));
            sum[c] += s * s;
        }
    if (++frames < kFramesPerSecond) return;
    std::fprintf(file, "%4d", ++second);
    for (double& s : sum) {
        std::fprintf(file, " %8.5f", std::sqrt(s / (double(frames) * kSamples)));
        s = 0;
    }
    std::fputc('\n', file);
    std::fflush(file);
    frames = 0;
}

}  // namespace

REX_EXTERN(__imp__sub_8254E040);
REX_HOOK_RAW(sub_8254E040) {
    const uint32_t frame = ctx.r4.u32;
    __imp__sub_8254E040(ctx, base);
    AddBass(base + frame);
    LogLevels(base + frame);
}
