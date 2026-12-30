// The exe half of src/fromdust_links.h: the game's own functions, as the hooks call them.
#include "fromdust_guest.h"

#include <rex/platform.h>
#include <rex/ppc/hook.h>

// The game's code, set when the module that holds it loads.
#define DEFINE_ORIGINAL(a)                                                    \
  static FromdustGuestFunction* original_##a;                                 \
  extern "C" void __imp__sub_##a(PPCContext& __restrict ctx, u8* base) {      \
    [[clang::musttail]] return original_##a(ctx, base);                       \
  }
#define DEFINE_CALL(a)                                                        \
  static FromdustGuestFunction* original_##a;                                 \
  extern "C" void sub_##a(PPCContext& __restrict ctx, u8* base) {             \
    [[clang::musttail]] return original_##a(ctx, base);                       \
  }
FROMDUST_DEFAULT_HOOKS(DEFINE_ORIGINAL)
FROMDUST_DUSTAI_HOOKS(DEFINE_ORIGINAL)
FROMDUST_DUSTAI_CALLS(DEFINE_CALL)

extern "C" REX_DETAIL_EXPORT void FromdustBindLinks(const FromdustLink* links, unsigned int count) {
  for (unsigned int i = 0; i < count; ++i) {
    const FromdustLink& link = links[i];
    switch (link.address) {
#define BIND_HOOK(a)               \
  case 0x##a:                      \
    original_##a = link.original;  \
    *link.hook = sub_##a;          \
    break;
#define BIND_CALL(a)               \
  case 0x##a:                      \
    original_##a = link.original;  \
    break;
      FROMDUST_DEFAULT_HOOKS(BIND_HOOK)
      FROMDUST_DUSTAI_HOOKS(BIND_HOOK)
      FROMDUST_DUSTAI_CALLS(BIND_CALL)
      default:
        break;
    }
  }
}
