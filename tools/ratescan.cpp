// ratescan: finds what runs per frame instead of per second.
//
// Usage: ratescan <exe name> <fps file> <fps A> <fps B> <report.txt> [settle seconds]
//
// The game must run with FROMDUST_FPS_FILE=<fps file> (src/main.cpp): the number in that file is its
// frame rate target, read again whenever it changes. For each of the two rates this takes four
// snapshots of the guest memory, half a second apart, and keeps every big-endian float and integer
// that moves by the same step each time (one step may differ: a value that wraps). A value that
// follows real time moves equally fast at both rates; one that moves B/A times as fast counts
// frames. Leave the scene alone while it runs.
//
// Build: clang-cl /O2 /std:c++20 /EHsc tools/ratescan.cpp /Fe:out/tools/ratescan.exe
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

constexpr uint64_t kGuest = 0x100000000ull;
constexpr int kShots = 4;

struct Region {
    uint32_t address = 0;
    std::vector<uint32_t> words[kShots];
    double time[kShots]{};
};

double Now() {
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) / double(f.QuadPart);
}

DWORD FindProcess(const char* name) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    DWORD pid = 0;
    for (BOOL ok = Process32First(snapshot, &entry); ok; ok = Process32Next(snapshot, &entry))
        if (_stricmp(entry.szExeFile, name) == 0) pid = entry.th32ProcessID;
    CloseHandle(snapshot);
    return pid;
}

// Writable guest memory: the virtual heaps, the images and one view of physical memory (the
// 0xC0000000 and 0xE0000000 views show the same pages again).
std::vector<Region> Regions(HANDLE process) {
    std::vector<Region> regions;
    for (uint64_t a = kGuest; a < kGuest + 0xC0000000ull;) {
        MEMORY_BASIC_INFORMATION info;
        if (!VirtualQueryEx(process, reinterpret_cast<void*>(a), &info, sizeof(info))) break;
        const uint64_t start = std::max<uint64_t>(a, reinterpret_cast<uint64_t>(info.BaseAddress));
        const uint64_t end = std::min(reinterpret_cast<uint64_t>(info.BaseAddress) + info.RegionSize, kGuest + 0xC0000000ull);
        if (info.State == MEM_COMMIT && (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) &&
            !(info.Protect & PAGE_GUARD)) {
            for (uint64_t p = start; p < end; p += 0x400000) {
                Region region;
                region.address = uint32_t(p - kGuest);
                for (auto& words : region.words) words.resize(size_t(std::min<uint64_t>(end - p, 0x400000) / 4));
                regions.push_back(std::move(region));
            }
        }
        a = end;
    }
    return regions;
}

struct Rates {
    std::unordered_map<uint32_t, float> floats, integers;
};

// The common step of three, when at least two agree within 15% (a wrap spoils one).
bool CommonRate(const double (&step)[3], const double (&seconds)[3], double& rate) {
    double r[3];
    for (int i = 0; i < 3; ++i) r[i] = step[i] / seconds[i];
    for (auto [i, j] : {std::pair{0, 1}, {1, 2}, {0, 2}}) {
        if (r[i] == 0 || r[i] * r[j] <= 0) continue;
        if (std::fabs(r[i] - r[j]) > 0.15 * std::max(std::fabs(r[i]), std::fabs(r[j]))) continue;
        const int k = 3 - i - j;
        const bool all = std::fabs(r[k] - r[i]) <= 0.15 * std::fabs(r[i]);
        rate = all ? (step[0] + step[1] + step[2]) / (seconds[0] + seconds[1] + seconds[2]) : (r[i] + r[j]) / 2;
        return true;
    }
    return false;
}

Rates Measure(HANDLE process, std::vector<Region>& regions) {
    double next = Now();
    for (int shot = 0; shot < kShots; ++shot) {
        while (Now() < next) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        next += 0.5;
        for (Region& region : regions) {
            SIZE_T read = 0;
            region.time[shot] = Now();
            auto& words = region.words[shot];
            if (!ReadProcessMemory(process, reinterpret_cast<void*>(kGuest + region.address), words.data(),
                                   words.size() * 4, &read))
                std::fill(words.begin(), words.end(), 0u);
        }
    }
    Rates rates;
    for (const Region& region : regions) {
        double seconds[3];
        for (int i = 0; i < 3; ++i) seconds[i] = region.time[i + 1] - region.time[i];
        for (size_t w = 0; w < region.words[0].size(); ++w) {
            const uint32_t first = region.words[0][w];
            if (first == region.words[1][w] && first == region.words[2][w]) continue;
            uint32_t v[kShots];
            float f[kShots];
            bool finite = true;
            for (int i = 0; i < kShots; ++i) {
                v[i] = _byteswap_ulong(region.words[i][w]);
                std::memcpy(&f[i], &v[i], 4);
                const uint32_t exponent = (v[i] >> 23) & 0xFF;
                finite = finite && (v[i] == 0 || (exponent > 90 && exponent < 160));
            }
            const uint32_t address = region.address + uint32_t(w * 4);
            double step[3], rate = 0;
            if (finite) {
                for (int i = 0; i < 3; ++i) step[i] = double(f[i + 1]) - f[i];
                if (CommonRate(step, seconds, rate)) rates.floats[address] = float(rate);
            }
            for (int i = 0; i < 3; ++i) step[i] = double(int32_t(v[i + 1] - v[i]));
            if (std::fabs(step[0]) < 100000 && CommonRate(step, seconds, rate)) rates.integers[address] = float(rate);
        }
    }
    return rates;
}

void Report(FILE* out, const char* kind, const std::unordered_map<uint32_t, float>& a,
            const std::unordered_map<uint32_t, float>& b, double frames) {
    struct Line { uint32_t address; float a, b; };
    std::vector<Line> per_frame, real_time, other;
    for (const auto& [address, rate] : a) {
        auto it = b.find(address);
        if (it == b.end()) continue;
        const double ratio = it->second / rate;
        (std::fabs(ratio / frames - 1) < 0.12 ? per_frame : std::fabs(ratio - 1) < 0.12 ? real_time : other)
            .push_back({address, rate, it->second});
    }
    const auto print = [&](const char* title, std::vector<Line>& lines, size_t limit) {
        std::sort(lines.begin(), lines.end(), [](const Line& x, const Line& y) { return x.address < y.address; });
        std::fprintf(out, "\n== %s, %s: %zu\n", kind, title, lines.size());
        for (size_t i = 0; i < std::min(lines.size(), limit); ++i)
            std::fprintf(out, "%08X  %12.5g /s  %12.5g /s  x%.2f\n", lines[i].address, lines[i].a, lines[i].b,
                         lines[i].b / lines[i].a);
    };
    print("PER FRAME", per_frame, 3000);
    print("other ratio", other, 1500);
    print("real time", real_time, 1500);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 6) return std::fprintf(stderr, "usage: ratescan <exe> <fps file> <A> <B> <report> [settle]\n"), 2;
    HANDLE process = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, FindProcess(argv[1]));
    if (!process) return std::fprintf(stderr, "process not found\n"), 1;
    const double settle = argc > 6 ? std::atof(argv[6]) : 3;
    std::vector<Region> regions = Regions(process);
    size_t bytes = 0;
    for (const Region& region : regions) bytes += region.words[0].size() * 4;
    std::printf("%zu MB in %zu blocks\n", bytes >> 20, regions.size());
    Rates rates[2];
    for (int phase = 0; phase < 2; ++phase) {
        if (FILE* file = std::fopen(argv[2], "w")) std::fputs(argv[3 + phase], file), std::fclose(file);
        std::this_thread::sleep_for(std::chrono::milliseconds(int(settle * 1000)));
        rates[phase] = Measure(process, regions);
        std::printf("%s fps: %zu floats, %zu integers move steadily\n", argv[3 + phase], rates[phase].floats.size(),
                    rates[phase].integers.size());
    }
    FILE* out = std::fopen(argv[5], "w");
    if (!out) return 1;
    const double frames = std::atof(argv[4]) / std::atof(argv[3]);
    Report(out, "floats", rates[0].floats, rates[1].floats, frames);
    Report(out, "integers", rates[0].integers, rates[1].integers, frames);
    std::fclose(out);
    return 0;
}
