// grid: checks that the terrain simulator behaves the same at every frame rate.
//
// Usage: grid <exe name> <fps file> <seconds per window> <fps> [fps...]
//
// The game must run with FROMDUST_FPS_FILE=<fps file> (src/main.cpp). For each fps in turn this reads
// the simulator's cells (galileosimulatorwater: object + 2384 and + 2388, the newest by the parity of the step,
// 16 cells per 512-byte block, eight layers of 64 bytes) and prints per window: the steps per second,
// and per layer the total at the end, the change per step and the movement: the mean absolute change of
// all cells between two samples 0.1 s apart.
//
// Build: clang-cl /O2 /std:c++20 /EHsc tools/grid.cpp /Fe:out/tools/grid.exe
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr uint64_t kGuestBase = 0x100000000ull;
constexpr uint32_t kInterface = 0x8263C050;  // pointer to the simulator interface (default module)
constexpr int kLayers = 8, kCells = 512 * 512;
HANDLE g_process;

bool Read(uint32_t address, void* out, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(g_process, reinterpret_cast<void*>(kGuestBase + address), out, size, &got) && got == size;
}

uint32_t Word(uint32_t address) {
    uint32_t v = 0;
    Read(address, &v, 4);
    return _byteswap_ulong(v);
}

DWORD FindProcess(const char* name) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    DWORD id = 0;
    for (BOOL ok = Process32First(snapshot, &entry); ok; ok = Process32Next(snapshot, &entry))
        if (!_stricmp(entry.szExeFile, name)) id = entry.th32ProcessID;
    CloseHandle(snapshot);
    return id;
}

struct Sample {
    uint32_t step = 0;
    double total[kLayers]{};
    double movement[kLayers]{};  // since the sample before
};

bool Take(uint32_t simulator, Sample& sample) {
    static std::vector<uint32_t> grid(kCells * kLayers);
    static std::vector<float> before(kCells * kLayers);
    sample = {};
    sample.step = Word(simulator + 2348);
    if (!Read(Word(simulator + 2384 + (sample.step & 1) * 4), grid.data(), grid.size() * 4)) return false;
    if (Word(simulator + 2348) != sample.step) return false;  // a step ended while reading
    for (size_t i = 0; i < grid.size(); ++i) {
        const uint32_t v = _byteswap_ulong(grid[i]);
        float value;
        std::memcpy(&value, &v, 4);
        if (!(std::fabs(value) < 1e6f)) value = 0;  // not a height (flags)
        const int layer = int(i / 16 % kLayers);
        sample.total[layer] += value;
        sample.movement[layer] += std::fabs(value - before[i]);
        before[i] = value;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) return std::puts("usage: grid <exe name> <fps file> <seconds per window> <fps> [fps...]"), 2;
    g_process = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, FindProcess(argv[1]));
    if (!g_process) return std::puts("game not running"), 1;
    const uint32_t simulator = Word(Word(kInterface) + 12);
    std::printf("simulator %08X, size 2^%u x 2^%u\n", simulator, Word(simulator + 2336), Word(simulator + 2340));
    for (int arg = 4; arg < argc; ++arg) {
        if (FILE* f = std::fopen(argv[2], "w")) std::fputs(argv[arg], f), std::fclose(f);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        const auto start = std::chrono::steady_clock::now();
        const auto length = std::chrono::duration<double>(std::atof(argv[3]));
        Sample first, last;
        double movement[kLayers]{};
        int samples = 0;
        auto next = start;
        while (std::chrono::steady_clock::now() - start < length) {
            Sample sample;
            if (Take(simulator, sample)) {
                if (!samples) first = sample, sample = {};  // its movement spans the change of rate
                if (samples) last = sample;
                ++samples;
                for (int l = 0; l < kLayers; ++l) movement[l] += sample.movement[l];
            }
            std::this_thread::sleep_until(next += std::chrono::milliseconds(100));
        }
        const double steps = std::max(1u, last.step - first.step);
        std::printf("%3s fps, %.1f steps/s, %d samples\n", argv[arg], steps / length.count(), samples);
        for (int l = 0; l < kLayers; ++l)
            std::printf("   layer %d: total %12.1f  change/step %10.3f  movement %10.2f\n", l, last.total[l],
                        (last.total[l] - first.total[l]) / steps, samples > 1 ? movement[l] / (samples - 1) : 0);
        std::fflush(stdout);
    }
}
