// The boundary between fromdust.exe and the game modules.
//
// fromdust.exe holds no game code. The game's seven executables are translated and compiled on the
// player's PC (src/fromdust_setup.cpp) into DLLs (.so on Linux), and the exe's hooks reach them through this list:
//
//   HOOKS  the exe defines sub_X (REX_HOOK_RAW) and calls the game's own code as __imp__sub_X
//   CALLS  the exe only calls the game's sub_X
//
// The module half (src/module/module_glue.cpp, compiled by Zig) sends every call of a hooked
// function through a pointer; the exe half (src/fromdust_links.cpp) sets it. Only plain C function
// pointers cross, because the two compilers have different C++ ABIs.
//
// A new hook needs its address here, or the link of fromdust.exe fails.
#pragma once

#define FROMDUST_DEFAULT_HOOKS(X) \
  X(8210B038) \
  X(8210DAC8) \
  X(8214CC30) \
  X(8214D6E0) \
  X(8214DD28) \
  X(8214E168) \
  X(8214E950) \
  X(8214F888) \
  X(821689F0) \
  X(82168C10) \
  X(82168D20) \
  X(821C63C0) \
  X(8230EB58) \
  X(823114A8) \
  X(8254E040) \
  X(825772F8) \
  X(8257EE50) \
  X(82592D10) \
  X(825C9B40) \
  X(82607B60) \
  X(826083E8) \

#define FROMDUST_DUSTAI_HOOKS(X) \
  X(8A04FEB0) \
  X(8A053738) \
  X(8A056F28) \
  X(8A0572E0) \
  X(8A057C98) \
  X(8A05A7F8) \
  X(8A05B598) \
  X(8A05B738) \
  X(8A0A7D20) \
  X(8A0D4DA8) \
  X(8A104A08) \
  X(8A104A48) \
  X(8A10B590) \
  X(8A159AB8) \
  X(8A159BE8) \
  X(8A159D80) \
  X(8A159F50) \
  X(8A15AF00) \
  X(8A191FC0) \
  X(8A1BEC88) \
  X(8A1FF3B0) \
  X(8A2027E0) \
  X(8A20BC90) \
  X(8A20D330) \
  X(8A20DF48) \
  X(8A210E78) \
  X(8A2305C8) \
  X(8A24FC90) \

#define FROMDUST_DUSTAI_CALLS(X) \
  X(8A042370) \
  X(8A042508) \
  X(8A057AF0) \
  X(8A150928) \
  X(8A151170) \
  X(8A1511F0) \
  X(8A151260) \
  X(8A151570) \
  X(8A151600) \
  X(8A151728) \
  X(8A1581C8) \
  X(8A158E40) \
  X(8A208CC0) \
  X(8A20EDE8) \
  X(8A230238) \

struct PPCContext;

extern "C" {

using FromdustGuestFunction = void(PPCContext& __restrict ctx, unsigned char* base);

struct FromdustLink {
  unsigned int address;
  FromdustGuestFunction** hook;     // where the module reads the hook from, null for CALLS
  FromdustGuestFunction* original;  // the game's own code
};

// Exported by fromdust.exe. A module calls it when it loads.
using FromdustBindLinksFunction = void(const FromdustLink* links, unsigned int count);
}
