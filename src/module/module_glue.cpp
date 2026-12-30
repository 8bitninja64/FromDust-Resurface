// The module half of src/fromdust_links.h. Compiled into every game module by Zig on the player's PC.
// FROMDUST_MODULE_DEFAULT / FROMDUST_MODULE_DUSTAI pick the module's hooks; the others have none.
#include "fromdust_init.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <rex/kernel/module.h>

#include "../fromdust_links.h"

#if defined(FROMDUST_MODULE_DEFAULT)
#define HOOKS(X) FROMDUST_DEFAULT_HOOKS(X)
#define CALLS(X)
// The codegen writes these exports for the other modules only.
extern "C" REX_DETAIL_EXPORT const rex::ppc::PPCImage* ReXGetModuleImage() { return &kPPCImageConfig; }
// The generated module_registry.cpp is left out: fromdust.exe registers the modules.
void RegisterRecompiledModules(rex::kernel::IModuleRegistry&) {}
#elif defined(FROMDUST_MODULE_DUSTAI)
#define HOOKS(X) FROMDUST_DUSTAI_HOOKS(X)
#define CALLS(X) FROMDUST_DUSTAI_CALLS(X)
#endif

#ifdef HOOKS

// sub_X here replaces the weak sub_X of the generated code, for calls and for the function table.
#define DEFINE_HOOK(a)                                                                      \
  extern "C" void __imp__sub_##a(PPCContext& __restrict ctx, u8* base);                     \
  static FromdustGuestFunction* hook_##a = __imp__sub_##a;                                  \
  extern "C" void sub_##a(PPCContext& __restrict ctx, u8* base) {                           \
    [[clang::musttail]] return hook_##a(ctx, base);                                         \
  }
#define DECLARE_CALL(a) extern "C" void sub_##a(PPCContext& __restrict ctx, u8* base);
HOOKS(DEFINE_HOOK)
CALLS(DECLARE_CALL)

#define HOOK_LINK(a) {0x##a, &hook_##a, __imp__sub_##a},
#define CALL_LINK(a) {0x##a, nullptr, sub_##a},
static const FromdustLink kLinks[] = {HOOKS(HOOK_LINK) CALLS(CALL_LINK)};

__attribute__((constructor)) static void BindLinks() {
#ifdef _WIN32
  void* function = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(nullptr), "FromdustBindLinks"));
#else
  void* function = dlsym(RTLD_DEFAULT, "FromdustBindLinks");
#endif
  auto* bind = reinterpret_cast<FromdustBindLinksFunction*>(function);
  if (bind) bind(kLinks, sizeof(kLinks) / sizeof(kLinks[0]));
}

#endif
