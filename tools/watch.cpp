// watch: finds which game functions write a guest value (Windows only).
//
// Usage: watch <exe name> find <x> <y> <z>        list the addresses below C0000000 holding this position (z may be off by 6: it moves)
//        watch <exe name> <guest address>...    for 3 s, report the functions that write these (up to 4) words
//
// The second form attaches as a debugger, puts a hardware write breakpoint on every thread and prints
// each different call stack with its count and the last value written. The game keeps running and goes
// on after it detaches. Use the symbol build: ./build.ps1 -Config RelWithDebInfo. In the recompiled
// code a host function carries its guest address in its name (sub_8XXXXXXX).
//
// Build: clang-cl /O2 /std:c++20 /EHsc tools/watch.cpp /Fe:out/tools/watch.exe
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#pragma comment(lib, "dbghelp.lib")

namespace {

constexpr uint64_t kGuestBase = 0x100000000ull;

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

float FromGuest(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    v = _byteswap_ulong(v);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

int Find(HANDLE process, const float* want) {
    MEMORY_BASIC_INFORMATION info;
    for (uint64_t at = kGuestBase; at < kGuestBase + 0xC0000000ull; at = uint64_t(info.BaseAddress) + info.RegionSize) {
        if (!VirtualQueryEx(process, reinterpret_cast<void*>(at), &info, sizeof(info))) break;
        if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD))) continue;
        std::vector<uint8_t> data(info.RegionSize);
        SIZE_T got = 0;
        ReadProcessMemory(process, info.BaseAddress, data.data(), data.size(), &got);
        for (size_t i = 0; i + 12 <= got; i += 4) {
            bool match = true;
            for (int k = 0; k < 3 && match; ++k) match = std::fabs(FromGuest(&data[i + k * 4]) - want[k]) < (k == 2 ? 6.0f : 0.02f);
            if (match) std::printf("%08X\n", uint32_t(uint64_t(info.BaseAddress) + i - kGuestBase));
        }
    }
    return 0;
}

std::vector<uint64_t> g_addresses;  // up to four, one per debug register

void Arm(HANDLE thread, bool on) {
    CONTEXT context{};
    context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (!GetThreadContext(thread, &context)) return;
    DWORD64* registers[4] = {&context.Dr0, &context.Dr1, &context.Dr2, &context.Dr3};
    context.Dr6 = context.Dr7 = 0;
    for (size_t i = 0; on && i < g_addresses.size(); ++i) {
        *registers[i] = g_addresses[i];
        context.Dr7 |= 1ull << (2 * i) | 0xDull << (16 + 4 * i);  // local, write, 4 bytes
    }
    SetThreadContext(thread, &context);
}

// The address that was written, from DR6, then the call stack.
std::string Stack(HANDLE process, HANDLE thread, uint64_t* written) {
    CONTEXT context{};
    context.ContextFlags = CONTEXT_FULL | CONTEXT_DEBUG_REGISTERS;
    GetThreadContext(thread, &context);
    for (size_t i = 0; i < g_addresses.size(); ++i)
        if (context.Dr6 >> i & 1) *written = g_addresses[i];
    STACKFRAME64 frame{};
    frame.AddrPC = {context.Rip, 0, AddrModeFlat};
    frame.AddrFrame = {context.Rbp, 0, AddrModeFlat};
    frame.AddrStack = {context.Rsp, 0, AddrModeFlat};
    std::string text;
    for (int i = 0; i < 14; ++i) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &context, nullptr, SymFunctionTableAccess64,
                         SymGetModuleBase64, nullptr) || !frame.AddrPC.Offset)
            break;
        alignas(SYMBOL_INFO) char storage[sizeof(SYMBOL_INFO) + 256]{};
        auto* symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        DWORD64 displacement = 0;
        if (!text.empty()) text += " < ";
        text += SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol) ? symbol->Name : "?";
    }
    return text;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) return std::puts("usage: watch <exe> find <x> <y> <z> | watch <exe> <guest address>..."), 2;
    const DWORD id = FindProcess(argv[1]);
    HANDLE process = OpenProcess(PROCESS_ALL_ACCESS, FALSE, id);
    if (!id || !process) return std::puts("game not running"), 1;
    if (!std::strcmp(argv[2], "find") && argc >= 6) {
        const float want[3] = {float(std::atof(argv[3])), float(std::atof(argv[4])), float(std::atof(argv[5]))};
        return Find(process, want);
    }

    for (int i = 2; i < argc && i < 6; ++i) g_addresses.push_back(kGuestBase + std::strtoul(argv[i], nullptr, 16));
    const ULONGLONG end = GetTickCount64() + 3000;
    if (!DebugActiveProcess(id)) return std::printf("attach failed (%lu)\n", GetLastError()), 1;
    DebugSetProcessKillOnExit(FALSE);
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
    SymInitialize(process, nullptr, TRUE);
    std::map<DWORD, HANDLE> threads;
    struct Hit { int count = 0; float value = 0; };
    std::map<std::string, Hit> hits;
    bool attached = false;
    while (GetTickCount64() < end) {
        DEBUG_EVENT event;
        if (!WaitForDebugEvent(&event, 50)) continue;
        DWORD status = DBG_CONTINUE;
        if (event.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) {
            threads[event.dwThreadId] = event.u.CreateProcessInfo.hThread;
            Arm(event.u.CreateProcessInfo.hThread, true);
            if (event.u.CreateProcessInfo.hFile) CloseHandle(event.u.CreateProcessInfo.hFile);
        } else if (event.dwDebugEventCode == CREATE_THREAD_DEBUG_EVENT) {
            threads[event.dwThreadId] = event.u.CreateThread.hThread;
            Arm(event.u.CreateThread.hThread, true);
        } else if (event.dwDebugEventCode == EXIT_THREAD_DEBUG_EVENT) {
            threads.erase(event.dwThreadId);
        } else if (event.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) {
            if (event.u.LoadDll.hFile) CloseHandle(event.u.LoadDll.hFile);
        } else if (event.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
            const DWORD code = event.u.Exception.ExceptionRecord.ExceptionCode;
            if (code == EXCEPTION_SINGLE_STEP && threads.count(event.dwThreadId)) {
                uint8_t raw[4]{};
                SIZE_T got;
                uint64_t written = g_addresses[0];
                const std::string stack = Stack(process, threads[event.dwThreadId], &written);
                ReadProcessMemory(process, reinterpret_cast<void*>(written), raw, 4, &got);
                char address[16];
                std::snprintf(address, sizeof(address), "%08X  ", uint32_t(written - kGuestBase));
                Hit& hit = hits[address + stack];
                ++hit.count;
                hit.value = FromGuest(raw);
            } else if (code == EXCEPTION_BREAKPOINT && !attached) {
                attached = true;
            } else {
                status = DBG_EXCEPTION_NOT_HANDLED;
            }
        }
        ContinueDebugEvent(event.dwProcessId, event.dwThreadId, status);
    }
    // Disarm with every thread suspended, then pass on what is still queued (bounded: the game raises
    // exceptions of its own all the time).
    for (auto& [tid, thread] : threads) SuspendThread(thread);
    for (auto& [tid, thread] : threads) Arm(thread, false);
    for (auto& [tid, thread] : threads) ResumeThread(thread);
    DEBUG_EVENT event;
    const ULONGLONG drained = GetTickCount64() + 300;
    while (GetTickCount64() < drained && WaitForDebugEvent(&event, 100)) {
        const bool ours = event.dwDebugEventCode != EXCEPTION_DEBUG_EVENT ||
                          event.u.Exception.ExceptionRecord.ExceptionCode == EXCEPTION_SINGLE_STEP;
        ContinueDebugEvent(event.dwProcessId, event.dwThreadId, ours ? DBG_CONTINUE : DBG_EXCEPTION_NOT_HANDLED);
    }
    DebugActiveProcessStop(id);
    for (const auto& [stack, hit] : hits) std::printf("%6d x  last %g  %s\n", hit.count, hit.value, stack.c_str());
    if (hits.empty()) std::puts("no writes");
}
