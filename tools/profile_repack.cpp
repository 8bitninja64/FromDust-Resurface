// profile_repack: unpacks From Dust's title profile blob (setting 0x63E83FFF) and packs the same
// bytes again with stb's zlib compressor, keeping the header layout (see profile_dump.cpp) and
// the 1000-byte setting size. Used to tell a bad blob from a bad decompression of a good one.
//
// Usage: profile_repack <in blob> <out blob>
// Build: clang-cl /nologo /O2 /EHsc /std:c++20 tools/profile_repack.cpp /I<sdk-src>/thirdparty/stb
//          /I<xenia>/third_party/stb /Fe:out/tools/profile_repack.exe /Fo:out/tools/
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#define _CRT_SECURE_NO_WARNINGS
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

uint32_t be32(const std::vector<uint8_t>& b, size_t at) {
    return (uint32_t(b[at]) << 24) | (b[at + 1] << 16) | (b[at + 2] << 8) | b[at + 3];
}

void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + i] = uint8_t(v >> (24 - 8 * i));
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::printf("usage: profile_repack <in blob> <out blob>\n");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<uint8_t> blob((std::istreambuf_iterator<char>(in)), {});
    if (blob.size() < 20) return 1;
    uint32_t packed = be32(blob, 16), unpacked_hint = be32(blob, 8);
    int length = 0;
    char* data = stbi_zlib_decode_malloc_guesssize_headerflag(reinterpret_cast<const char*>(&blob[20]), int(packed),
                                                              int(unpacked_hint), &length, 1);
    if (!data) {
        std::printf("cannot unpack\n");
        return 1;
    }
    int out_length = 0;
    unsigned char* zlib = stbi_zlib_compress(reinterpret_cast<unsigned char*>(data), length, &out_length, 8);
    STBI_FREE(data);
    if (!zlib || 20 + out_length > int(blob.size())) {
        std::printf("packed %d bytes, does not fit\n", out_length);
        return 1;
    }
    std::vector<uint8_t> out(blob.size(), 0);
    std::copy(blob.begin(), blob.begin() + 20, out.begin());
    put32(out, 0, uint32_t(out_length + 16));
    put32(out, 16, uint32_t(out_length));
    std::copy(zlib, zlib + out_length, out.begin() + 20);
    STBIW_FREE(zlib);
    std::ofstream(argv[2], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), out.size());
    std::printf("unpacked %d bytes, packed again to %d (was %u)\n", length, out_length, packed);
    return 0;
}
