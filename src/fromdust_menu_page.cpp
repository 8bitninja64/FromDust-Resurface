// Recomp Settings inside the game's own menus: the entry that was Leaderboards
// (src/fromdust_menu_entry.cpp) opens the game's side panel with our categories, and a category
// opens the game's Settings page with our rows on it. Both are drawn and driven by the game (its
// Flash pages, fonts, highlight, sounds and buttons).
//
// This file is built into the dustai module, whose code is the menus. A menu object is a state
// machine (update sub_8A0609A0 calls one input handler per state, every frame, with
// r3 = object, r4 = the selection moved, r5 = A pressed, r6 = B pressed):
//   +0 vtable (+16 builds the main list), +12 previous and +20 last and +24 selected row,
//   +40 previous and +44 current state, +48 state after a popup, +52 Flash movie, +100 flags
//   (0x100 = selection changed).
// States: 0 main list, 3 side panel (Help & Options), 9 Settings page. The Settings page has kRows
// rows; longer lists scroll. Its Flash events: initSettingsEvent(row, text, ticked),
// selectSettingsEvent(new, old), displaySettingsEvent(show, title). Setting a row's text also takes
// its highlight away, and selecting it again only works after the Flash movie has advanced.
#include "generated/dustai_x360_f/fromdust_funcs.h"
#include "fromdust_menu_items.h"

#include <rex/app/app.h>
#include <rex/ui/ui_system.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <string>

REX_EXTERN(__imp__sub_8A0572E0);
REX_EXTERN(__imp__sub_8A056F28);
REX_EXTERN(__imp__sub_8A057C98);
REX_EXTERN(__imp__sub_8A05B598);
REX_EXTERN(__imp__sub_8A05A7F8);
REX_EXTERN(__imp__sub_8A053738);
REX_EXTERN(__imp__sub_8A05B738);

namespace {

namespace menu = fromdust_menu;
using Clock = std::chrono::steady_clock;

constexpr int kRows = 5;
constexpr uint32_t kStateMain = 0, kStatePanel = 3, kStatePage = 9;
constexpr auto kSelectDelay = std::chrono::milliseconds(80);  // more than two Flash frames
constexpr int kPanelRows = 4;  // all the Flash panel has; more categories scroll

// Where the "sign in to Xbox LIVE" popup for Leaderboards is built: main menu and pause menu.
constexpr uint32_t kMainMenuLeaderboards = 0x8A05A9A0;
constexpr uint32_t kPauseMenuLeaderboards = 0x8A0537F8;

constexpr uint32_t kGamePointer = 0x8A28269C;   // game object: +16 controller, +76 texts
constexpr uint32_t kEnginePointer = 0x8A2A2BF0;  // engine function table
constexpr uint32_t kIsPressed = 2212, kIsHeld = 2224, kGetStick = 2312;
constexpr uint32_t kLeft = 0x8000, kRight = 0x2000;

constexpr uint32_t kSoundOk = 1, kSoundBack = 3;

struct Row {
  std::string text;
  int checked = 0;
  bool operator==(const Row&) const = default;
};

struct Page {
  uint32_t object = 0;  // the menu object showing our page, 0 when closed
  uint32_t entry = 0;   // the row of Recomp Settings in the list behind the page
  int category = -1;    // -1: the side panel with the categories
  int cursor = 0, top = 0;
  Row shown[kRows];
  bool select = false;  // highlight the selected row again at select_at
  Clock::time_point select_at{};
  int held = 0;  // left/right held: -1, 0, 1
  const menu::Item* sure = nullptr;  // a command pressed once: the next A runs it
  Clock::time_point repeat{};
  bool dirty = false;  // changed, not saved yet
  Clock::time_point changed{};
} g;
uint32_t g_open = 0;  // the menu object whose Leaderboards entry was chosen
uint32_t g_after = 0;  // its state after a popup (+48) from before that

uint32_t Load(uint8_t* base, uint32_t a) {
  return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3];
}
void Store(uint8_t* base, uint32_t a, uint32_t v) {
  base[a] = uint8_t(v >> 24), base[a + 1] = uint8_t(v >> 16), base[a + 2] = uint8_t(v >> 8), base[a + 3] = uint8_t(v);
}

// Calls a guest function; the caller's link register survives.
uint32_t Call(PPCContext& ctx, uint8_t* base, PPCFunc* function, std::initializer_list<uint32_t> args) {
  const auto lr = ctx.lr;
  PPCRegister* registers[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8};
  size_t i = 0;
  for (uint32_t arg : args) registers[i++]->u64 = arg;
  function(ctx, base);
  ctx.lr = lr;
  return ctx.r3.u32;
}

uint32_t CallEngine(PPCContext& ctx, uint8_t* base, uint32_t slot, std::initializer_list<uint32_t> args) {
  return Call(ctx, base, rex::ppc::ResolveFunction(Load(base, Load(base, kEnginePointer) + slot)), args);
}

// Guest stack space while a string or a small buffer is passed to the game.
struct Scratch {
  Scratch(PPCContext& c, uint8_t* b) : ctx(c), base(b), saved(c.r1.u32) {
    ctx.r1.u64 = saved - 512;
    Store(base, ctx.r1.u32, saved);
  }
  ~Scratch() { ctx.r1.u64 = saved; }
  uint32_t Address() const { return ctx.r1.u32 + 128; }
  uint32_t Text(const std::string& text) const {  // UTF-16BE
    uint32_t a = Address();
    for (size_t i = 0; i < std::min<size_t>(text.size(), 180); ++i, a += 2) base[a] = 0, base[a + 1] = uint8_t(text[i]);
    base[a] = base[a + 1] = 0;
    return Address();
  }
  PPCContext& ctx;
  uint8_t* base;
  uint32_t saved;
};

uint32_t Movie(uint8_t* base) { return Load(base, g.object + 52); }

void Sound(PPCContext& ctx, uint8_t* base, uint32_t id) { Call(ctx, base, sub_8A057AF0, {g.object, id}); }

const menu::Item* ItemAt(int index) {
  if (g.category < 0) return nullptr;
  const auto items = menu::kCategories[g.category].items;
  return index < int(items.size()) ? &items[size_t(index)] : nullptr;
}

int Count() {
  return g.category < 0 ? int(std::size(menu::kCategories)) : int(menu::kCategories[g.category].items.size());
}

int Rows() { return g.category < 0 ? kPanelRows : kRows; }

Row RowAt(int index) {
  const menu::Item* item = ItemAt(index);
  if (!item) return {" ", 0};
  const std::string shown = g.sure == item ? "press A again" : menu::Shown(*item);
  Row row{item->label + (shown.empty() ? "" : ": " + shown), menu::IsActive(*item)};
  if (menu::RestartPending(*item)) row.text += " (after restart)";
  return row;
}

void Select(PPCContext& ctx, uint8_t* base, int row, int old) {
  Call(ctx, base, g.category < 0 ? sub_8A151260 : sub_8A151570, {Movie(base), uint32_t(row), uint32_t(old)});
}

void SelectLater() {
  g.select = true;
  g.select_at = Clock::now() + kSelectDelay;
}

// Sends the rows whose text or value changed, whoever changed it.
void ShowRows(PPCContext& ctx, uint8_t* base, bool all) {
  bool selected = false;
  for (int i = 0; i < kRows; ++i) {
    Row row = RowAt(g.top + i);
    if (!all && row == g.shown[i]) continue;
    const Scratch scratch(ctx, base);
    Call(ctx, base, sub_8A151600, {Movie(base), uint32_t(i), scratch.Text(row.text), uint32_t(row.checked)});
    g.shown[i] = std::move(row);
    selected |= i == g.cursor - g.top;
  }
  if (selected) SelectLater();
}

void ShowPage(PPCContext& ctx, uint8_t* base, bool show) {
  const Scratch scratch(ctx, base);
  Call(ctx, base, sub_8A151728, {Movie(base), show, scratch.Text(menu::kCategories[g.category].label)});
}

// The game's own button help for the page: "A Change value", "B Back" (the panel has its own).
void ShowButtons(PPCContext& ctx, uint8_t* base) {
  const uint32_t texts = Load(base, Load(base, kGamePointer) + 76);
  const uint32_t back = Call(ctx, base, sub_8A208CC0, {texts, 4, 7, 2});
  const uint32_t change = Call(ctx, base, sub_8A208CC0, {texts, 4, 7, 4});
  const Scratch scratch(ctx, base);
  Call(ctx, base, sub_8A150928, {Movie(base), back, change, scratch.Text("")});
}

void SetSelection(uint8_t* base) {
  const uint32_t row = uint32_t(g.cursor - g.top);
  Store(base, g.object + 12, row);
  Store(base, g.object + 24, row);
  Store(base, g.object + 20, uint32_t(std::min(Count(), Rows()) - 1));
}

void SetState(uint8_t* base, uint32_t state) {
  Store(base, g.object + 40, Load(base, g.object + 44));
  Store(base, g.object + 44, state);
}

// The categories in the panel; "..." on the first or last row says that there are more that way.
void ShowCategories(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < kPanelRows; ++i) {
    const int at = g.top + i;
    std::string text = at < Count() ? menu::kCategories[at].label : " ";
    if ((i == 0 && at > 0) || (i == kPanelRows - 1 && at + 1 < Count())) text += " ...";
    const Scratch scratch(ctx, base);
    Call(ctx, base, sub_8A1511F0, {Movie(base), uint32_t(i), scratch.Text(text)});
  }
}

// The side panel with the categories, set up by the game as Help & Options, then our rows.
void OpenPanel(PPCContext& ctx, uint8_t* base, int cursor) {
  Call(ctx, base, __imp__sub_8A056F28, {g.object});
  g.category = -1;
  g.cursor = cursor;
  g.top = std::max(0, cursor - kPanelRows + 1);
  ShowCategories(ctx, base);
  SetSelection(base);
  SetState(base, kStatePanel);
  SelectLater();
}

void OpenPage(PPCContext& ctx, uint8_t* base, int category) {
  Call(ctx, base, __imp__sub_8A057C98, {g.object});
  g.category = category;
  g.cursor = g.top = 0;
  ShowPage(ctx, base, true);
  ShowButtons(ctx, base);
  ShowRows(ctx, base, true);
  SetSelection(base);
  SetState(base, kStatePage);
}

void Save() {
  g.dirty = false;
  (void)rex::app::SaveSettings();
}

void Close(PPCContext& ctx, uint8_t* base) {
  if (g.dirty) Save();
  const uint32_t object = g.object;
  Call(ctx, base, sub_8A151170, {Movie(base), 0});
  Call(ctx, base, rex::ppc::ResolveFunction(Load(base, Load(base, object) + 16)), {object});
  SetState(base, kStateMain);
  Store(base, object + 24, g.entry);  // back on our entry, not on the first
  Store(base, object + 12, 0);
  Store(base, object + 100, Load(base, object + 100) | 0x100);
  Sound(ctx, base, kSoundBack);
  g.object = 0;
}

// The game moved its selection (with wrap) inside the visible rows: scroll longer lists.
void Moved(PPCContext& ctx, uint8_t* base) {
  const int old = int(Load(base, g.object + 12)), now = int(Load(base, g.object + 24));
  const int rows = Rows(), top = g.top;
  const int count = Count(), last = std::min(count, rows) - 1;
  if (old == now || old < 0 || old > last) return;
  g.sure = nullptr;
  if (count <= rows) {
    g.cursor = now;
  } else {
    const bool down = now == old + 1 || (old == last && now == 0);
    g.cursor = (g.cursor + (down ? 1 : count - 1)) % count;
    g.top = std::clamp(g.top, g.cursor - rows + 1, g.cursor);
  }
  SetSelection(base);
  Select(ctx, base, g.cursor - g.top, old);
  if (g.category >= 0) {
    ShowRows(ctx, base, false);
  } else if (g.top != top) {
    ShowCategories(ctx, base);
    SelectLater();
  }
}

void Change(PPCContext& ctx, uint8_t* base, const menu::Item& item, int direction, bool wrap) {
  using enum menu::Item::Kind;
  if (item.kind == kKey || item.kind == kPad) {
    if (!wrap) return;  // A only
    Sound(ctx, base, kSoundOk);
    if (rex::ui::IUISystem* ui = REX_UI())
      ui->PostTask([&item] { menu::SetSetting("fromdust.capture", menu::CaptureName(item)); });
    return;
  }
  if (item.kind == kChoice) {
    Sound(ctx, base, kSoundOk);
    return item.step_to(direction, wrap);
  }
  if (item.kind == kCommand) {
    if (!wrap) return;
    Sound(ctx, base, kSoundOk);
    const bool sure = g.sure == &item;
    g.sure = sure ? nullptr : &item;
    if (rex::ui::IUISystem* ui = REX_UI(); sure && ui) ui->PostTask([&item] { item.run(); });
    return;
  }
  std::string text = menu::Stepped(item, direction, wrap);
  if (text == menu::Text(item) && menu::Current(item) >= 0) return;
  Sound(ctx, base, kSoundOk);
  // On the UI thread, like the F1 menu: some settings act on the window at once. The row follows
  // in ShowRows when the value has changed.
  if (rex::ui::IUISystem* ui = REX_UI()) ui->PostTask([&item, text] { menu::Set(item, text); });
  g.dirty = true;
  g.changed = Clock::now();
}

// -1 left, 1 right: at once when pressed, then repeating while held.
int Sideways(PPCContext& ctx, uint8_t* base) {
  const uint32_t pad = Load(base, Load(base, kGamePointer) + 16);
  int held = 0;
  if (CallEngine(ctx, base, kIsHeld, {pad, kLeft}) || CallEngine(ctx, base, kIsPressed, {pad, kLeft})) held = -1;
  if (CallEngine(ctx, base, kIsHeld, {pad, kRight}) || CallEngine(ctx, base, kIsPressed, {pad, kRight})) held = 1;
  if (!held) {
    const Scratch scratch(ctx, base);
    Store(base, scratch.Address(), 0);
    Store(base, scratch.Address() + 4, 0);
    CallEngine(ctx, base, kGetStick, {pad, 0, scratch.Address()});
    const float x = std::bit_cast<float>(Load(base, scratch.Address()));
    const float y = std::bit_cast<float>(Load(base, scratch.Address() + 4));
    if (std::abs(x) > 0.5f && std::abs(x) > std::abs(y)) held = x < 0 ? -1 : 1;
  }
  const auto now = Clock::now();
  if (held != g.held) {
    g.held = held;
    g.repeat = now + std::chrono::milliseconds(450);
    return held;
  }
  if (!held || now < g.repeat) return 0;
  g.repeat = now + std::chrono::milliseconds(200);
  return held;
}

void Input(PPCContext& ctx, uint8_t* base, bool moved, bool a, bool b) {
  if (g.dirty && Clock::now() - g.changed > std::chrono::milliseconds(700)) Save();
  if (g.select && Clock::now() >= g.select_at) {
    g.select = false;
    Select(ctx, base, g.cursor - g.top, -1);
  }
  if (moved) {
    Moved(ctx, base);
    return;
  }
  if (b) {
    if (g.category < 0) {
      Close(ctx, base);
    } else {
      Sound(ctx, base, kSoundBack);
      ShowPage(ctx, base, false);
      OpenPanel(ctx, base, g.category);
    }
    return;
  }
  if (g.category < 0) {
    if (!a) return;
    Sound(ctx, base, kSoundOk);
    OpenPage(ctx, base, g.cursor);
    return;
  }
  // The game gets no input while a control waits for its new key.
  if (menu::Capturing()) return ShowRows(ctx, base, false);
  const menu::Item* item = ItemAt(g.cursor);
  const int sideways = Sideways(ctx, base);
  if (item && (a || sideways)) Change(ctx, base, *item, a ? 1 : sideways, a);
  ShowRows(ctx, base, false);
}

// After the menu's input handler, which set the popup's state.
void FinishOpening(PPCContext& ctx, uint8_t* base) {
  if (!g_open) return;
  const uint32_t object = g_open;
  g_open = 0;
  Store(base, object + 44, kStateMain);
  Store(base, object + 48, g_after);  // was set to Leaderboards: the next pause would open there
  g = Page{};
  g.object = object;
  g.entry = Load(base, object + 24);
  OpenPanel(ctx, base, 0);
}

}  // namespace

// The popup builder: for our entry the panel opens instead.
REX_HOOK_RAW(sub_8A0572E0) {
  const uint32_t lr = uint32_t(ctx.lr);
  if (lr != kMainMenuLeaderboards && lr != kPauseMenuLeaderboards) return __imp__sub_8A0572E0(ctx, base);
  g_open = ctx.r3.u32;
  g_after = Load(base, g_open + 48);
}

// Main menu and pause menu input.
REX_HOOK_RAW(sub_8A05A7F8) {
  __imp__sub_8A05A7F8(ctx, base);
  FinishOpening(ctx, base);
}
REX_HOOK_RAW(sub_8A053738) {
  __imp__sub_8A053738(ctx, base);
  FinishOpening(ctx, base);
}

// The game opens its own side panel or Settings page: not ours.
REX_HOOK_RAW(sub_8A056F28) {
  g.object = 0;
  __imp__sub_8A056F28(ctx, base);
}
REX_HOOK_RAW(sub_8A057C98) {
  g.object = 0;
  __imp__sub_8A057C98(ctx, base);
}

// Side panel and Settings page input.
REX_HOOK_RAW(sub_8A05B598) {
  if (!g.object || ctx.r3.u32 != g.object) return __imp__sub_8A05B598(ctx, base);
  Input(ctx, base, ctx.r4.u32 != 0, ctx.r5.u32 != 0, ctx.r6.u32 != 0);
}
REX_HOOK_RAW(sub_8A05B738) {
  if (!g.object || ctx.r3.u32 != g.object) return __imp__sub_8A05B738(ctx, base);
  Input(ctx, base, ctx.r4.u32 != 0, ctx.r5.u32 != 0, ctx.r6.u32 != 0);
}
