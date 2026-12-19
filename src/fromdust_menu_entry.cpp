// "Recomp Settings" in the game's own menus. The main menu and the pause menu have a
// Leaderboards entry, which on PC only shows "You need to be signed into Xbox LIVE to access this
// functionality." That entry becomes Recomp Settings and opens the Recomp Settings menu
// (src/fromdust_menu.cpp); the popup behind it says the settings are saved.
//
// All game text goes through sub_8230EB58(text reference) -> UTF-16BE string of the current
// language; the first word of the reference is the text key, the same in every language. The hook
// returns its own strings, kept in the guest system heap, for the two keys: the game data and its
// loaded text stay untouched.
#include "generated/default/fromdust_funcs.h"
#include "fromdust_menu.h"

#include <rex/kernel/heap.h>
#include <rex/kernel/title_runtime.h>
#include <rex/ppc/hook.h>
#include <rex/ui/ui_system.h>

#include <cstdint>
#include <mutex>
#include <string_view>

namespace {

constexpr uint32_t kLeaderboardsKey = 0xA9204E7C;  // "Leaderboards" (main menu and pause menu)
constexpr uint32_t kNotSignedInKey = 0x0780153F;   // "You need to be signed into Xbox LIVE to ..."

constexpr std::u16string_view kEntryText = u"Recomp Settings";
constexpr std::u16string_view kPopupText = u"Recomp Settings saved.";

std::once_flag g_strings_once;
uint32_t g_entry = 0;  // guest addresses of the strings, 0 when the heap refused
uint32_t g_popup = 0;

uint32_t PutString(uint8_t* base, rex::kernel::ISystemHeap& heap, std::u16string_view text) {
    const uint32_t address = heap.SystemHeapAlloc(uint32_t(text.size() + 1) * 2);
    if (!address) return 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char16_t c = i < text.size() ? text[i] : u'\0';
        base[address + 2 * i] = uint8_t(c >> 8);
        base[address + 2 * i + 1] = uint8_t(c);
    }
    return address;
}

}  // namespace

REX_EXTERN(__imp__sub_8230EB58);
REX_HOOK_RAW(sub_8230EB58) {
    const uint32_t ref = ctx.r3.u32;
    const uint32_t key =
        ref ? uint32_t(base[ref] << 24 | base[ref + 1] << 16 | base[ref + 2] << 8 | base[ref + 3]) : 0;
    __imp__sub_8230EB58(ctx, base);
    if (!ctx.r3.u32 || (key != kLeaderboardsKey && key != kNotSignedInKey)) return;
    std::call_once(g_strings_once, [base] {
        if (rex::kernel::TitleRuntime* runtime = REX_RUNTIME()) {
            g_entry = PutString(base, runtime->GetGuestHeap(), kEntryText);
            g_popup = PutString(base, runtime->GetGuestHeap(), kPopupText);
        }
    });
    if (!g_entry || !g_popup) return;
    if (key == kLeaderboardsKey) {
        ctx.r3.u64 = g_entry;
        return;
    }
    // The entry was chosen: open the menu (on the UI thread) over the game's popup.
    ctx.r3.u64 = g_popup;
    if (rex::ui::IUISystem* ui = REX_UI())
        ui->PostTask([] {
            if (rex::ui::IUISystem* ui = REX_UI()) ui->ShowOverlay(kRecompMenuName, true);
        });
}
