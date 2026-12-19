// motion: compares how fast things move on screen at two frame rates.
//
// Usage: motion <exe name> <fps file> <fps A> <fps B> [rounds] [lag ms] [picture prefix]
//
// The game must run with FROMDUST_FPS_FILE=<fps file> (src/main.cpp). This switches between the two
// rates every 1.5 s, captures the window every <lag> ms and, for each 16x16 pixel block, measures how much the
// picture changes per lag. What follows real time changes equally at both rates; what runs per frame
// changes more at the higher one. Prints the overall ratio B/A and a map of the block ratios:
//   . no motion   = same speed within the noise   + faster at B   # more than twice   - slower at B
// A picture prefix also writes <prefix>A.bmp and <prefix>B.bmp: the mean change of every pixel, x30.
// Leave the scene and the window alone while it runs.
//
// Build: clang-cl /O2 /std:c++20 /EHsc tools/motion.cpp /Fe:out/tools/motion.exe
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
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

namespace {

constexpr int kBlock = 16;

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

struct Search { DWORD process; HWND window; };

BOOL CALLBACK Match(HWND window, LPARAM data) {
    auto* search = reinterpret_cast<Search*>(data);
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    RECT r;
    if (process != search->process || !IsWindowVisible(window) || !GetClientRect(window, &r) || r.right < 320) return TRUE;
    search->window = window;
    return FALSE;
}

struct Capture {
    HWND window;
    int width = 0, height = 0;
    HDC memory = nullptr;
    uint32_t* bits = nullptr;

    explicit Capture(HWND w) : window(w) {
        RECT r;
        GetClientRect(window, &r);
        width = r.right, height = r.bottom;
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
        memory = CreateCompatibleDC(nullptr);
        void* data = nullptr;
        SelectObject(memory, CreateDIBSection(memory, &info, DIB_RGB_COLORS, &data, nullptr, 0));
        bits = static_cast<uint32_t*>(data);
    }
    std::vector<float> Grab() {
        PrintWindow(window, memory, 0x1 | 0x2);
        GdiFlush();
        std::vector<float> grey(size_t(width) * height);
        for (size_t i = 0; i < grey.size(); ++i) {
            const uint32_t p = bits[i];
            grey[i] = 0.114f * (p & 255) + 0.587f * (p >> 8 & 255) + 0.299f * (p >> 16 & 255);
        }
        return grey;
    }
};

void SetRate(const char* path, int fps) {
    if (FILE* f = std::fopen(path, "w")) {
        std::fprintf(f, "%d\n", fps);
        std::fclose(f);
    }
}

}  // namespace

// Writes grey values as a 24-bit BMP.
void WriteBmp(const std::string& path, const std::vector<double>& grey, int width, int height, double scale) {
    const int stride = (width * 3 + 3) / 4 * 4;
    BITMAPFILEHEADER file{0x4D42, DWORD(54 + stride * height), 0, 0, 54};
    BITMAPINFOHEADER info{sizeof(info), width, -height, 1, 24, BI_RGB};
    std::vector<uint8_t> row(stride);
    if (FILE* f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(&file, sizeof(file), 1, f);
        std::fwrite(&info, sizeof(info), 1, f);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width * 3; ++x)
                row[x] = uint8_t(std::min(255.0, grey[size_t(y) * width + x / 3] * scale));
            std::fwrite(row.data(), 1, stride, f);
        }
        std::fclose(f);
    }
}

int main(int argc, char** argv) {
    if (argc < 5) return std::puts("usage: motion <exe name> <fps file> <A> <B> [rounds] [lag ms]"), 2;
    const int rates[2] = {std::atoi(argv[3]), std::atoi(argv[4])};
    const int rounds = argc > 5 ? std::atoi(argv[5]) : 4;
    const auto lag = std::chrono::milliseconds(argc > 6 ? std::atoi(argv[6]) : 100);
    SetProcessDPIAware();
    Search search{FindProcess(argv[1]), nullptr};
    if (search.process) EnumWindows(Match, reinterpret_cast<LPARAM>(&search));
    if (!search.window) return std::puts("game window not found"), 1;

    Capture capture(search.window);
    const int columns = capture.width / kBlock, rows = capture.height / kBlock;
    const size_t blocks = size_t(columns) * rows;
    constexpr int kSamples = 10;
    // Per block: the sum over the rounds of the change at each rate, and the log ratio of every round.
    std::vector<double> sum[2] = {std::vector<double>(blocks), std::vector<double>(blocks)};
    std::vector<std::vector<double>> logs(blocks);
    std::vector<double> picture[2];
    for (auto& p : picture) p.assign(size_t(capture.width) * capture.height, 0);
    std::vector<double> total_logs;

    for (int round = 0; round < rounds; ++round) {
        std::vector<double> change[2] = {std::vector<double>(blocks), std::vector<double>(blocks)};
        for (int turn = 0; turn < 2; ++turn) {
            const int side = turn ^ (round & 1);  // A B B A: a scene that changes slowly favors neither
            SetRate(argv[2], rates[side]);
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            auto next = std::chrono::steady_clock::now();
            std::vector<float> before = capture.Grab();
            for (int i = 0; i < kSamples; ++i) {
                next += lag;
                std::this_thread::sleep_until(next);
                std::vector<float> now = capture.Grab();
                for (int y = 0; y < rows * kBlock; ++y)
                    for (int x = 0; x < columns * kBlock; ++x) {
                        const size_t p = size_t(y) * capture.width + x;
                        picture[side][p] += std::fabs(now[p] - before[p]) / (kSamples * rounds);
                        change[side][size_t(y / kBlock) * columns + x / kBlock] +=
                            std::fabs(now[p] - before[p]) / (kSamples * kBlock * kBlock);
                    }
                before = std::move(now);
            }
        }
        // The 0.05 keeps a block without motion from deciding the ratio.
        double total[2] = {};
        for (size_t b = 0; b < blocks; ++b) {
            const double ratio = std::log((change[1][b] + 0.05) / (change[0][b] + 0.05));
            logs[b].push_back(ratio);
            for (int side = 0; side < 2; ++side) sum[side][b] += change[side][b], total[side] += change[side][b];
        }
        total_logs.push_back(std::log(total[1] / total[0]));
    }

    if (argc > 7) {
        WriteBmp(std::string(argv[7]) + "A.bmp", picture[0], capture.width, capture.height, 30);
        WriteBmp(std::string(argv[7]) + "B.bmp", picture[1], capture.width, capture.height, 30);
    }

    // The median round with a 95% interval from the order of the rounds, so one event in the scene (an
    // earthquake, an explosion) does not decide the result.
    struct Middle { double low, median, high; };
    auto middle = [](std::vector<double> values) {
        std::sort(values.begin(), values.end());
        const int n = int(values.size());
        const int skip = std::clamp(int(std::floor(n / 2.0 - 0.98 * std::sqrt(double(n)))), 0, (n - 1) / 2);
        return Middle{values[skip], (values[(n - 1) / 2] + values[n / 2]) / 2, values[n - 1 - skip]};
    };
    const Middle all = middle(total_logs);
    std::printf("%d vs %d fps, %d rounds: picture change ratio %.2f (%.2f - %.2f)\n", rates[0], rates[1], rounds,
                std::exp(all.median), std::exp(all.low), std::exp(all.high));
    std::vector<double> ratios;
    int faster = 0, slower = 0;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            const size_t b = size_t(y) * columns + x;
            char mark = '.';
            if (std::max(sum[0][b], sum[1][b]) / rounds >= 0.4) {
                const Middle block = middle(logs[b]);
                const double ratio = std::exp(block.median);
                ratios.push_back(ratio);
                mark = '=';
                if (block.low > 0 && ratio > 1.3) mark = ratio > 2 ? '#' : '+', ++faster;
                if (block.high < 0 && ratio < 1 / 1.3) mark = '-', ++slower;
            }
            std::putchar(mark);
        }
        std::putchar('\n');
    }
    std::sort(ratios.begin(), ratios.end());
    if (!ratios.empty())
        std::printf("%zu moving blocks: median %.2f, %d clearly faster, %d clearly slower\n", ratios.size(),
                    ratios[ratios.size() / 2], faster, slower);
}
