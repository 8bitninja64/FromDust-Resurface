// Makes a test pack from the textures that gpu.xenos.texture_dump writes: every DXT1/3/5 and RGBA8
// one at `scale` times the size, as RGBA8 with mipmaps, with a 16 pixel grid burned in.
// Usage: texture_pack_test <dump folder> <pack folder> [scale]
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
namespace fs = std::filesystem;
using Pixel = std::array<uint8_t, 4>;

static Pixel From565(uint16_t c) {
    return {uint8_t((c >> 11) * 255 / 31), uint8_t((c >> 5 & 63) * 255 / 63), uint8_t((c & 31) * 255 / 31), 255};
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    const int scale = argc > 3 ? std::atoi(argv[3]) : 2;
    fs::create_directories(argv[2]);
    int made = 0, skipped = 0;
    for (const auto& entry : fs::directory_iterator(argv[1])) {
        std::ifstream in(entry.path(), std::ios::binary);
        std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
        uint32_t h[32];
        if (file.size() < 128) continue;
        std::memcpy(h, file.data(), 128);
        const int width = int(h[4]), height = int(h[3]);
        const uint32_t fourcc = h[21];
        const int alpha = fourcc == 0x31545844 ? 0 : fourcc == 0x33545844 ? 3 : fourcc == 0x35545844 ? 5 : fourcc ? -1 : 8;
        if (alpha < 0) { skipped++; continue; }
        std::vector<Pixel> image(size_t(width) * height);
        const uint8_t* at = file.data() + 128;
        if (alpha == 8) {
            std::memcpy(image.data(), at, image.size() * 4);
        } else {
            for (int by = 0; by < height; by += 4)
                for (int bx = 0; bx < width; bx += 4) {
                    uint8_t a[16];
                    std::memset(a, 255, 16);
                    if (alpha) {
                        uint64_t bits;
                        std::memcpy(&bits, at, 8);
                        for (int i = 0; i < 16; i++) {
                            if (alpha == 3) { a[i] = uint8_t((bits >> (i * 4) & 15) * 17); continue; }
                            const int p = int(bits >> 16 >> (i * 3) & 7), a0 = at[0], a1 = at[1];
                            a[i] = uint8_t(p == 0 ? a0 : p == 1 ? a1 : a0 > a1 ? ((8 - p) * a0 + (p - 1) * a1) / 7
                                           : p == 6 ? 0 : p == 7 ? 255 : ((6 - p) * a0 + (p - 1) * a1) / 5);
                        }
                        at += 8;
                    }
                    uint16_t c0, c1;
                    uint32_t bits;
                    std::memcpy(&c0, at, 2), std::memcpy(&c1, at + 2, 2), std::memcpy(&bits, at + 4, 4);
                    at += 8;
                    Pixel c[4] = {From565(c0), From565(c1)};
                    for (int k = 0; k < 3; k++) {
                        if (alpha || c0 > c1) c[2][k] = uint8_t((2 * c[0][k] + c[1][k]) / 3), c[3][k] = uint8_t((c[0][k] + 2 * c[1][k]) / 3);
                        else c[2][k] = uint8_t((c[0][k] + c[1][k]) / 2), c[3][k] = 0;
                    }
                    c[2][3] = 255, c[3][3] = alpha || c0 > c1 ? 255 : 0;
                    for (int i = 0; i < 16; i++) {
                        const int x = bx + i % 4, y = by + i / 4;
                        Pixel p = c[bits >> (i * 2) & 3];
                        if (alpha) p[3] = a[i];
                        if (x < width && y < height) image[size_t(y) * width + x] = p;
                    }
                }
        }
        int w = width * scale, hgt = height * scale;
        std::vector<Pixel> big(size_t(w) * hgt);
        for (int y = 0; y < hgt; y++)
            for (int x = 0; x < w; x++) {
                Pixel p = image[size_t(y / scale) * width + x / scale];
                if (x % 16 == 0 || y % 16 == 0) p[0] = 255, p[1] = 0, p[2] = 255;
                big[size_t(y) * w + x] = p;
            }
        std::ofstream out(fs::path(argv[2]) / entry.path().filename(), std::ios::binary);
        uint32_t o[32] = {0x20534444, 124, 0x2100F, uint32_t(hgt), uint32_t(w), uint32_t(w) * 4};
        int mips = 1;
        while (std::max(w, hgt) >> mips) mips++;
        o[7] = uint32_t(mips), o[19] = 32, o[20] = 0x41, o[22] = 32, o[23] = 0xFF, o[24] = 0xFF00, o[25] = 0xFF0000, o[26] = 0xFF000000u, o[27] = 0x401008;
        out.write(reinterpret_cast<char*>(o), 128);
        for (int m = 0; m < mips; m++) {
            out.write(reinterpret_cast<char*>(big.data()), std::streamsize(big.size() * 4));
            const int nw = std::max(w / 2, 1), nh = std::max(hgt / 2, 1);
            std::vector<Pixel> next(size_t(nw) * nh);
            for (int y = 0; y < nh; y++)
                for (int x = 0; x < nw; x++)
                    for (int k = 0; k < 4; k++) {
                        const int x1 = std::min(x * 2 + 1, w - 1), y1 = std::min(y * 2 + 1, hgt - 1), x0 = std::min(x * 2, w - 1), y0 = std::min(y * 2, hgt - 1);
                        next[size_t(y) * nw + x][k] = uint8_t((big[size_t(y0) * w + x0][k] + big[size_t(y0) * w + x1][k] +
                                                               big[size_t(y1) * w + x0][k] + big[size_t(y1) * w + x1][k]) / 4);
                    }
            big = std::move(next), w = nw, hgt = nh;
        }
        made++;
    }
    std::printf("%d made, %d other formats skipped\n", made, skipped);
}
