// fromdust - ReXGlue Recompiled Project
//
// Title hooks. See docs/REXGLUE_TRIAL.md for how each one was found.

#define _CRT_SECURE_NO_WARNINGS
#include "generated/default/fromdust_funcs.h"

#include <rex/ppc/hook.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace {

uint32_t Load32(uint8_t* base, uint32_t address) {
    uint32_t v;
    std::memcpy(&v, base + address, 4);
    return _byteswap_ulong(v);
}

// FROMDUST_SAVE_LOG=<file> appends a line for every save request and every save file load.
FILE* SaveLog() {
    static FILE* file = [] {
        char* value = nullptr;
        size_t length = 0;
        FILE* f = nullptr;
        if (!_dupenv_s(&value, &length, "FROMDUST_SAVE_LOG") && value && value[0]) f = std::fopen(value, "a");
        std::free(value);
        return f;
    }();
    return file;
}

}  // namespace

// Fix: "The selected storage device contains a file that is corrupted" at the title.
//
// The profile save manager keeps a state per user at manager + 384 * (user + 5):
// 0 not loaded, 1 loading, 2 loaded, 3 failed. Its request method (this function, vtable +52)
// copies the save out when the state is 2, queues a load when it is 0 or 3, and returns 0
// (refused) when it is 1. The save file loader (sub_825772F8) treats a refusal as error 21,
// which the title screen reports as a corrupted file.
//
// At boot one thread loads the profile (sub_82599A30) while another asks for the save. When the
// asking thread gets in while the load is still running, the request is refused. On the console
// the load finishes first; on a PC it loses the race in roughly one boot in three. Waiting here
// for the running load to finish gives the result the console gets. The wait is bounded, and
// after it the original method runs unchanged.
REX_EXTERN(__imp__sub_8257EE50);

REX_HOOK_RAW(sub_8257EE50) {
    uint32_t manager = ctx.r3.u32, user = ctx.r4.u32;
    uint32_t state_address = manager + 384 * (user + 5);
    int waited_ms = 0;
    while (user < 4 && Load32(base, state_address) == 1 && waited_ms < 5000) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        waited_ms += 2;
    }
    if (FILE* log = SaveLog()) {
        std::fprintf(log, "save request: user %u state %u after waiting %d ms\n", user, Load32(base, state_address),
                     waited_ms);
        std::fflush(log);
    }
    __imp__sub_8257EE50(ctx, base);
}

// Logging only: the save file loader's result (0 = success, 21/22 = refused or failed).
REX_EXTERN(__imp__sub_825772F8);

REX_HOOK_RAW(sub_825772F8) {
    __imp__sub_825772F8(ctx, base);
    if (FILE* log = SaveLog()) {
        std::fprintf(log, "save file load result %d\n", static_cast<int32_t>(ctx.r3.u32));
        std::fflush(log);
    }
}
