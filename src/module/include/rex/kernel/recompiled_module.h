// Stands in for the SDK's header in the game modules. fromdust.exe makes the real object from
// ReXGetModuleImage; the generated GetRecompiledModule is never called.
#pragma once

#include <rex/ppc/image.h>

namespace rex::kernel {
class RecompiledModule {
 public:
  RecompiledModule(std::string_view, const ppc::PPCImage&) {}
};
}  // namespace rex::kernel
