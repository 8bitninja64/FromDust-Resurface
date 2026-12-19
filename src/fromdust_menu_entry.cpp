// "Recomp Settings" in the game's own menus. The main menu and the pause menu have a
// Leaderboards entry, which on PC only shows "You need to be signed into Xbox LIVE to access this
// functionality." That entry becomes Recomp Settings; src/fromdust_menu_page.cpp opens its page.
//
// All game text goes through sub_8230EB58(text reference) -> UTF-16BE string of the current
// language; the first word of the reference is the text key, the same in every language. The hook
// returns its own string, kept in the guest system heap, for that key: the game data and its
// loaded text stay untouched.
#include "generated/default/fromdust_funcs.h"

#include <rex/kernel/heap.h>
#include <rex/kernel/title_runtime.h>
#include <rex/ppc/hook.h>

#include <cstdint>
#include <mutex>
#include <string_view>

namespace {

constexpr uint32_t kLeaderboardsKey = 0xA9204E7C;  // "Leaderboards" (main menu and pause menu)
constexpr std::u16string_view kEntryText = u"Recomp Settings";

std::once_flag g_once;
uint32_t g_entry = 0;  // guest address of the text, 0 when the heap refused

void PutEntry(uint8_t* base) {
    rex::kernel::TitleRuntime* runtime = REX_RUNTIME();
    if (!runtime) return;
    const uint32_t address = runtime->GetGuestHeap().SystemHeapAlloc(uint32_t(kEntryText.size() + 1) * 2);
    if (!address) return;
    for (size_t i = 0; i <= kEntryText.size(); ++i) {
        const char16_t c = i < kEntryText.size() ? kEntryText[i] : u'\0';
        base[address + 2 * i] = uint8_t(c >> 8);
        base[address + 2 * i + 1] = uint8_t(c);
    }
    g_entry = address;
}

}  // namespace

REX_EXTERN(__imp__sub_8230EB58);
REX_HOOK_RAW(sub_8230EB58) {
    const uint32_t ref = ctx.r3.u32;
    const uint32_t key =
        ref ? uint32_t(base[ref] << 24 | base[ref + 1] << 16 | base[ref + 2] << 8 | base[ref + 3]) : 0;
    __imp__sub_8230EB58(ctx, base);
    if (!ctx.r3.u32 || key != kLeaderboardsKey) return;
    std::call_once(g_once, [base] { PutEntry(base); });
    if (g_entry) ctx.r3.u64 = g_entry;
}
