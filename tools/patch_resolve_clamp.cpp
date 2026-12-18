// patch_resolve_clamp: widens the k_16_16 / k_16_16_16_16 EDRAM unpack clamp in ReXGlue's
// prebuilt D3D12 resolve shaders from -1 to -32 (Xenos' real range is -32..32), the change
// Xenia Canary made in commit 2eea146b. ReXGlue ships these shaders only as DXBC bytecode in
// C headers, so this edits the bytecode and recomputes the DXBC checksum.
//
// Every -1.0f immediate in the resolve_full_* shaders belongs to that clamp (their count
// equals the count of the 32/32767 scale constants, and Canary's fix turned all of them into
// -32.0f). The tool still refuses a file where the two counts differ.
//
// Usage: patch_resolve_clamp <rexglue-sdk-src>/src/gpu/xenos/shaders/bytecode/d3d12_5_1
// Build: clang-cl /nologo /O2 /EHsc /std:c++20 tools/patch_resolve_clamp.cpp
//          <sdk-src>/thirdparty/dxbc/DXBCChecksum.cpp /I<sdk-src>/thirdparty/dxbc
//          /Fe:out/tools/patch_resolve_clamp.exe /Fo:out/tools/
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "DXBCChecksum.h"

namespace fs = std::filesystem;

constexpr uint32_t kMinusOne = 0xBF800000u;        // -1.0f
constexpr uint32_t kMinusThirtyTwo = 0xC2000000u;  // -32.0f
constexpr uint32_t kScale = 0x3A800100u;           // 32.0f / 32767.0f

uint32_t readU32(const std::vector<uint8_t>& b, size_t at) {
    return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16) | (uint32_t(b[at + 3]) << 24);
}

void writeU32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + i] = uint8_t(v >> (8 * i));
}

// Returns 0 when patched, 1 when the file had nothing to patch, -1 on error.
int patchFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), {});
    size_t open = text.find('{'), close = text.rfind('}');
    if (open == std::string::npos || close == std::string::npos || close < open) return -1;

    std::vector<uint8_t> bytes;
    for (size_t i = open + 1; i < close;) {
        if (!std::isdigit(uint8_t(text[i]))) { ++i; continue; }
        unsigned value = 0;
        while (i < close && std::isdigit(uint8_t(text[i]))) value = value * 10 + (text[i++] - '0');
        bytes.push_back(uint8_t(value));
    }
    if (bytes.size() < 32 || std::memcmp(bytes.data(), "DXBC", 4) != 0 || readU32(bytes, 24) != bytes.size()) {
        std::printf("%s: not a DXBC container\n", path.filename().string().c_str());
        return -1;
    }

    // Refuse if our checksum does not reproduce the stored one.
    {
        unsigned int hash[4];
        CalculateDXBCChecksum(bytes.data(), unsigned(bytes.size()), hash);
        for (int i = 0; i < 4; ++i)
            if (readU32(bytes, 4 + 4 * i) != hash[i]) {
                std::printf("%s: stored checksum does not match\n", path.filename().string().c_str());
                return -1;
            }
    }

    // Only touch the shader code chunk (SHEX or SHDR).
    uint32_t chunkCount = readU32(bytes, 28);
    size_t codeStart = 0, codeEnd = 0;
    for (uint32_t c = 0; c < chunkCount; ++c) {
        uint32_t offset = readU32(bytes, 32 + 4 * c);
        if (!std::memcmp(&bytes[offset], "SHEX", 4) || !std::memcmp(&bytes[offset], "SHDR", 4)) {
            codeStart = offset + 8;
            codeEnd = codeStart + readU32(bytes, offset + 4);
        }
    }
    if (!codeStart) return -1;

    int minusOne = 0, scale = 0;
    for (size_t at = codeStart; at + 4 <= codeEnd; at += 4) {
        uint32_t v = readU32(bytes, at);
        minusOne += v == kMinusOne;
        scale += v == kScale;
    }
    if (!minusOne) {
        std::printf("%s: no -1.0f immediates (already patched?)\n", path.filename().string().c_str());
        return 1;
    }
    if (minusOne != scale) {
        std::printf("%s: %d x -1.0f but %d x 32/32767, refusing\n", path.filename().string().c_str(), minusOne, scale);
        return -1;
    }
    for (size_t at = codeStart; at + 4 <= codeEnd; at += 4)
        if (readU32(bytes, at) == kMinusOne) writeU32(bytes, at, kMinusThirtyTwo);

    unsigned int hash[4];
    CalculateDXBCChecksum(bytes.data(), unsigned(bytes.size()), hash);
    for (int i = 0; i < 4; ++i) writeU32(bytes, 4 + 4 * i, hash[i]);

    std::ostringstream body;
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (i % 19 == 0) body << "\n   ";
        std::string n = std::to_string(bytes[i]) + ",";
        body << " " << n << std::string(n.size() < 4 ? 4 - n.size() : 0, ' ');
    }
    std::string out = text.substr(0, open + 1) + body.str() + "\n" + text.substr(close);
    std::ofstream(path, std::ios::binary) << out;
    std::printf("%s: %d immediates -1.0f -> -32.0f\n", path.filename().string().c_str(), minusOne);
    return 0;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::printf("usage: patch_resolve_clamp <.../shaders/bytecode/d3d12_5_1>\n");
        return 2;
    }
    int patched = 0, failed = 0;
    for (const auto& entry : fs::directory_iterator(argv[1])) {
        std::string name = entry.path().filename().string();
        if (name.rfind("resolve_full_", 0) != 0 || entry.path().extension() != ".h") continue;
        int r = patchFile(entry.path());
        patched += r == 0;
        failed += r < 0;
    }
    std::printf("patched %d files, %d errors\n", patched, failed);
    return failed ? 1 : 0;
}
