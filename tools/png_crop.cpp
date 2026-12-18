// png_crop: cut a rectangle out of a PNG and enlarge it with nearest-neighbour sampling, so
// small differences (aliasing, texture detail) between screenshots are easy to see.
//
// Usage: png_crop <in.png> <out.png> <x> <y> <width> <height> [zoom]
// Build: clang-cl /O2 /std:c++20 /EHsc /I../_Tools/rexglue-sdk-src/thirdparty/stb
//        /I../_Tools/xenia_ref/third_party/stb tools/png_crop.cpp /Fe:out/tools/png_crop.exe
#define _CRT_SECURE_NO_WARNINGS
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 7) {
        std::fprintf(stderr, "usage: png_crop <in.png> <out.png> <x> <y> <width> <height> [zoom]\n");
        return 64;
    }
    int width = 0, height = 0, channels = 0;
    unsigned char* image = stbi_load(argv[1], &width, &height, &channels, 3);
    if (!image) {
        std::fprintf(stderr, "cannot read %s\n", argv[1]);
        return 1;
    }
    const int x = std::atoi(argv[3]), y = std::atoi(argv[4]);
    const int cropWidth = std::atoi(argv[5]), cropHeight = std::atoi(argv[6]);
    const int zoom = argc > 7 ? std::atoi(argv[7]) : 4;
    if (x < 0 || y < 0 || cropWidth <= 0 || cropHeight <= 0 || zoom <= 0 || x + cropWidth > width ||
        y + cropHeight > height) {
        std::fprintf(stderr, "rectangle outside the %dx%d image\n", width, height);
        stbi_image_free(image);
        return 1;
    }
    const int outWidth = cropWidth * zoom, outHeight = cropHeight * zoom;
    std::vector<unsigned char> out(size_t(outWidth) * outHeight * 3);
    for (int row = 0; row < outHeight; ++row)
        for (int column = 0; column < outWidth; ++column) {
            const unsigned char* source = image + (size_t(y + row / zoom) * width + (x + column / zoom)) * 3;
            unsigned char* target = out.data() + (size_t(row) * outWidth + column) * 3;
            target[0] = source[0];
            target[1] = source[1];
            target[2] = source[2];
        }
    stbi_image_free(image);
    if (!stbi_write_png(argv[2], outWidth, outHeight, 3, out.data(), outWidth * 3)) {
        std::fprintf(stderr, "cannot write %s\n", argv[2]);
        return 1;
    }
    return 0;
}
