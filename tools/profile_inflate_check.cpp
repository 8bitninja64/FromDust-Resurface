// profile_inflate_check: decodes the zlib stream in From Dust's title profile blob with the real
// zlib (strict: checks codes, distances and the Adler-32 trailer), unlike stb's lenient decoder.
// Tells a broken stream (the game's compressor) from a valid one the game fails to decode.
//
// Usage: profile_inflate_check <blob>...
// Build (MSYS2 MinGW64 g++ and zlib): g++ -O2 -std=c++20 tools/profile_inflate_check.cpp -lz -static
//          -o out/tools/profile_inflate_check.exe
#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    int bad = 0;
    for (int i = 1; i < argc; ++i) {
        std::ifstream in(argv[i], std::ios::binary);
        std::vector<uint8_t> blob((std::istreambuf_iterator<char>(in)), {});
        if (blob.size() < 20) continue;
        uint32_t packed = (uint32_t(blob[16]) << 24) | (blob[17] << 16) | (blob[18] << 8) | blob[19];
        std::vector<uint8_t> out(65536);
        z_stream z{};
        inflateInit(&z);
        z.next_in = &blob[20];
        z.avail_in = packed;
        z.next_out = out.data();
        z.avail_out = uInt(out.size());
        int r = inflate(&z, Z_FINISH);
        std::printf("%s: inflate %s (%d), %lu bytes out, %u input bytes left%s%s\n", argv[i],
                    r == Z_STREAM_END ? "ok" : "FAILED", r, z.total_out, z.avail_in, z.msg ? ", " : "",
                    z.msg ? z.msg : "");
        bad += r != Z_STREAM_END;
        inflateEnd(&z);
    }
    return bad ? 1 : 0;
}
