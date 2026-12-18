// sampler: a small sampling profiler for a running Windows process (x64).
//
// Usage: sampler <exe name or pid> <seconds> <report.txt> [rate per second] [start delay seconds]
//
// Every 1/rate seconds each thread of the target that has run since the last pass (its cycle
// count went up) is suspended, its stack is walked (DbgHelp, up to 48 frames) and resumed.
// The report lists every thread's CPU use over the window, then for the busiest threads the
// functions with the most samples: "self" counts the leaf frame, "total" counts a function once
// per sample anywhere in the stack. Symbols come from the PDBs next to each module.
//
// Build: clang-cl /O2 /std:c++20 /EHsc tools/sampler.cpp /Fe:out/tools/sampler.exe /link dbghelp.lib winmm.lib
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

struct ThreadState {
    HANDLE handle = nullptr;
    std::string name;
    ULONG64 lastCycles = 0;
    ULONG64 startCpu100ns = 0;  // kernel + user at the start of the window
    ULONG64 endCpu100ns = 0;
    uint64_t samples = 0;
    std::unordered_map<DWORD64, uint64_t> self;   // leaf address -> samples
    std::vector<std::vector<DWORD64>> stacks;      // every sampled stack, for totals
};

ULONG64 CpuTime(HANDLE thread) {
    FILETIME created, exited, kernel, user;
    if (!GetThreadTimes(thread, &created, &exited, &kernel, &user)) return 0;
    auto value = [](FILETIME t) { return (ULONG64(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return value(kernel) + value(user);
}

std::string ThreadName(HANDLE thread) {
    PWSTR wide = nullptr;
    std::string name;
    if (SUCCEEDED(GetThreadDescription(thread, &wide)) && wide) {
        int length = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
        if (length > 1) {
            name.resize(size_t(length - 1));
            WideCharToMultiByte(CP_UTF8, 0, wide, -1, name.data(), length, nullptr, nullptr);
        }
        LocalFree(wide);
    }
    return name;
}

DWORD FindProcess(const std::string& target) {
    if (!target.empty() && std::all_of(target.begin(), target.end(), ::isdigit)) return DWORD(std::stoul(target));
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 entry{sizeof(entry)};
    DWORD pid = 0;
    for (BOOL ok = Process32First(snapshot, &entry); ok; ok = Process32Next(snapshot, &entry))
        if (_stricmp(entry.szExeFile, target.c_str()) == 0) pid = entry.th32ProcessID;
    CloseHandle(snapshot);
    return pid;
}

void RefreshThreads(DWORD pid, std::map<DWORD, ThreadState>& threads, bool atStart) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 entry{sizeof(entry)};
    for (BOOL ok = Thread32First(snapshot, &entry); ok; ok = Thread32Next(snapshot, &entry)) {
        if (entry.th32OwnerProcessID != pid || threads.count(entry.th32ThreadID)) continue;
        HANDLE handle = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE,
                                   entry.th32ThreadID);
        if (!handle) continue;
        ThreadState& state = threads[entry.th32ThreadID];
        state.handle = handle;
        state.name = ThreadName(handle);
        QueryThreadCycleTime(handle, &state.lastCycles);
        state.startCpu100ns = atStart ? CpuTime(handle) : 0;  // threads born later count from 0
    }
    CloseHandle(snapshot);
}

void Sample(HANDLE process, ThreadState& state) {
    ULONG64 cycles = 0;
    if (!QueryThreadCycleTime(state.handle, &cycles) || cycles == state.lastCycles) return;  // idle
    state.lastCycles = cycles;
    if (SuspendThread(state.handle) == DWORD(-1)) return;
    alignas(16) CONTEXT context{};
    context.ContextFlags = CONTEXT_FULL;
    std::vector<DWORD64> stack;
    if (GetThreadContext(state.handle, &context)) {
        STACKFRAME64 frame{};
        frame.AddrPC.Offset = context.Rip;
        frame.AddrPC.Mode = AddrModeFlat;
        frame.AddrFrame.Offset = context.Rbp;
        frame.AddrFrame.Mode = AddrModeFlat;
        frame.AddrStack.Offset = context.Rsp;
        frame.AddrStack.Mode = AddrModeFlat;
        for (int depth = 0; depth < 48; ++depth) {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, state.handle, &frame, &context, nullptr,
                             SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
                break;
            if (!frame.AddrPC.Offset) break;
            stack.push_back(frame.AddrPC.Offset);
        }
    }
    ResumeThread(state.handle);
    if (stack.empty()) return;
    ++state.samples;
    ++state.self[stack.front()];
    state.stacks.push_back(std::move(stack));
}

struct Symbol {
    std::string text;  // module!function
};

std::string Describe(HANDLE process, DWORD64 address, std::unordered_map<DWORD64, std::string>& cache) {
    if (auto it = cache.find(address); it != cache.end()) return it->second;
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512]{};
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    IMAGEHLP_MODULE64 module{sizeof(module)};
    std::string moduleName = SymGetModuleInfo64(process, address, &module) ? module.ModuleName : "?";
    DWORD64 displacement = 0;
    std::string text = SymFromAddr(process, address, &displacement, symbol)
                           ? moduleName + "!" + symbol->Name
                           : moduleName + "!0x" + [&] {
                                 char hex[32];
                                 std::snprintf(hex, sizeof(hex), "%llX", (unsigned long long)(address - module.BaseOfImage));
                                 return std::string(hex);
                             }();
    cache[address] = text;
    return text;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: sampler <exe name or pid> <seconds> <report.txt> [rate] [start delay]\n");
        return 64;
    }
    const double seconds = std::atof(argv[2]);
    const int rate = argc > 4 ? std::atoi(argv[4]) : 1000;
    const double delay = argc > 5 ? std::atof(argv[5]) : 0;
    std::this_thread::sleep_for(std::chrono::duration<double>(delay));
    const DWORD pid = FindProcess(argv[1]);
    HANDLE process = pid ? OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid) : nullptr;
    if (!process) {
        std::fprintf(stderr, "cannot open process %s\n", argv[1]);
        return 1;
    }
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME | SYMOPT_FAIL_CRITICAL_ERRORS);
    if (!SymInitialize(process, nullptr, TRUE)) {
        std::fprintf(stderr, "SymInitialize failed (%lu)\n", GetLastError());
        return 1;
    }
    timeBeginPeriod(1);
    std::map<DWORD, ThreadState> threads;
    RefreshThreads(pid, threads, true);
    const auto start = std::chrono::steady_clock::now();
    const auto period = std::chrono::duration<double>(1.0 / rate);
    auto next = start, refresh = start;
    uint64_t passes = 0;
    while (std::chrono::steady_clock::now() - start < std::chrono::duration<double>(seconds)) {
        if (std::chrono::steady_clock::now() >= refresh) {
            RefreshThreads(pid, threads, false);
            refresh += std::chrono::milliseconds(500);
        }
        for (auto& [id, state] : threads) Sample(process, state);
        ++passes;
        next += std::chrono::duration_cast<std::chrono::steady_clock::duration>(period);
        std::this_thread::sleep_until(next);
    }
    const double window = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    timeEndPeriod(1);
    for (auto& [id, state] : threads) state.endCpu100ns = CpuTime(state.handle);

    FILE* out = std::fopen(argv[3], "w");
    if (!out) return 1;
    std::fprintf(out, "pid %lu, %.1f s, %llu passes (%.0f per second)\n\n", pid, window, (unsigned long long)passes,
                 passes / window);
    std::vector<std::pair<double, DWORD>> order;
    for (auto& [id, state] : threads) {
        const double cpu = (state.endCpu100ns - state.startCpu100ns) / 1e7 / window * 100.0;
        order.push_back({cpu, id});
    }
    std::sort(order.rbegin(), order.rend());
    std::fprintf(out, "Threads by CPU (%% of one core over the window):\n");
    for (auto& [cpu, id] : order) {
        if (cpu < 0.5) continue;
        std::fprintf(out, "  %6.1f%%  tid %-6lu %-28s %llu samples\n", cpu, id, threads[id].name.c_str(),
                     (unsigned long long)threads[id].samples);
    }
    std::unordered_map<DWORD64, std::string> cache;
    int shown = 0;
    for (auto& [cpu, id] : order) {
        ThreadState& state = threads[id];
        if (cpu < 5.0 || shown++ >= 8 || !state.samples) continue;
        std::fprintf(out, "\n=== tid %lu %s: %.1f%% CPU, %llu samples\n", id, state.name.c_str(), cpu,
                     (unsigned long long)state.samples);
        // Self: by function (several addresses map to one function).
        std::map<std::string, uint64_t> self, total;
        for (auto& [address, count] : state.self) self[Describe(process, address, cache)] += count;
        for (auto& stack : state.stacks) {
            std::set<std::string> seen;
            for (DWORD64 address : stack) seen.insert(Describe(process, address, cache));
            for (auto& name : seen) ++total[name];
        }
        auto print = [&](const char* title, std::map<std::string, uint64_t>& counts, int limit) {
            std::vector<std::pair<uint64_t, std::string>> sorted;
            for (auto& [name, count] : counts) sorted.push_back({count, name});
            std::sort(sorted.rbegin(), sorted.rend());
            std::fprintf(out, "  %s:\n", title);
            for (int i = 0; i < int(sorted.size()) && i < limit; ++i)
                std::fprintf(out, "    %5.1f%%  %s\n", 100.0 * sorted[i].first / state.samples, sorted[i].second.c_str());
        };
        print("self", self, 25);
        print("total", total, 30);
    }
    std::fclose(out);
    SymCleanup(process);
    return 0;
}
