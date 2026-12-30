// Stands in for the SDK's header in the game modules (Zig, Itanium C++ ABI; the SDK uses Microsoft's).
// The virtual destructor takes one vtable slot there and two here, so the slot is written out. On Linux
// both use the same ABI.
#pragma once

#include <rex/ppc/recompiled_code.h>
#include <rex/types.h>

namespace rex::kernel {

class IFunctionRegistrar {
 public:
#ifdef _WIN32
  virtual void DestructorSlot() = 0;
#else
  virtual ~IFunctionRegistrar() = default;
#endif
  virtual bool SetFunction(u32 guest_address, ::PPCFunc* func) = 0;
};

}  // namespace rex::kernel
