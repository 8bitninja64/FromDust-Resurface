// profile_dump: unpacks From Dust's title profile blob (setting 0x63E83FFF) for comparison.
// Layout seen so far (big endian): +0 payload size, +4 ?, +8 unpacked size, +12 ?,
// +16 packed size, +20 zlib stream.
//
// Usage: profile_dump <blob> [<other blob>]   prints the header and the unpacked bytes as hex;
//        with two blobs, prints only the 16-byte rows that differ.
// Build: clang-cl /nologo /O2 /EHsc /std:c++20 tools/profile_dump.cpp /I<sdk-src>/thirdparty/stb
//          /Fe:out/tools/profile_dump.exe /Fo:out/tools/
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

struct Blob {
    std::vector<uint8_t> raw, unpacked;
    uint32_t field[5]{};
};

uint32_t be32(const std::vector<uint8_t>& b, size_t at) {
    return (uint32_t(b[at]) << 24) | (b[at + 1] << 16) | (b[at + 2] << 8) | b[at + 3];
}

bool load(const char* path, Blob& blob) {
    std::ifstream in(path, std::ios::binary);
    blob.raw.assign(std::istreambuf_iterator<char>(in), {});
    if (blob.raw.size() < 20) return false;
    for (int i = 0; i < 5; ++i) blob.field[i] = be32(blob.raw, 4 * i);
    uint32_t packed = blob.field[4];
    if (20 + packed > blob.raw.size()) return false;
    int length = 0;
    char* out = stbi_zlib_decode_malloc_guesssize_headerflag(reinterpret_cast<const char*>(&blob.raw[20]),
                                                             int(packed), int(blob.field[2]), &length, 1);
    if (!out) return false;
    blob.unpacked.assign(out, out + length);
    STBI_FREE(out);
    // zlib trailer: Adler-32 of the unpacked bytes (stb does not check it).
    uint32_t a = 1, s = 0;
    for (uint8_t c : blob.unpacked) {
        a = (a + c) % 65521;
        s = (s + a) % 65521;
    }
    uint32_t adler = (s << 16) | a, stored = be32(blob.raw, 20 + packed - 4);
    std::printf("%s: fields %08X %08X %08X %08X %08X, unpacked %d bytes, adler32 %08X stored %08X%s\n", path,
                blob.field[0], blob.field[1], blob.field[2], blob.field[3], blob.field[4], length, adler, stored,
                adler == stored ? "" : "  MISMATCH");
    return true;
}

void row(const std::vector<uint8_t>& b, size_t at) {
    for (size_t i = at; i < at + 16; ++i) {
        if (i < b.size()) std::printf("%02X ", b[i]);
        else std::printf("   ");
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: profile_dump <blob> [<other blob>]\n");
        return 2;
    }
    Blob a, b;
    if (!load(argv[1], a)) { std::printf("cannot unpack %s\n", argv[1]); return 1; }
    if (argc < 3) {
        for (size_t at = 0; at < a.unpacked.size(); at += 16) {
            std::printf("%04zX  ", at);
            row(a.unpacked, at);
            std::printf("\n");
        }
        return 0;
    }
    if (!load(argv[2], b)) { std::printf("cannot unpack %s\n", argv[2]); return 1; }
    size_t size = std::max(a.unpacked.size(), b.unpacked.size());
    for (size_t at = 0; at < size; at += 16) {
        bool same = true;
        for (size_t i = at; i < at + 16 && i < size; ++i)
            if (i >= a.unpacked.size() || i >= b.unpacked.size() || a.unpacked[i] != b.unpacked[i]) same = false;
        if (same) continue;
        std::printf("%04zX  A ", at);
        row(a.unpacked, at);
        std::printf("\n      B ");
        row(b.unpacked, at);
        std::printf("\n");
    }
    return 0;
}
