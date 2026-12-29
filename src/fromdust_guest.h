// The game's functions for the hooks: all that src/fromdust_links.h lists, declared.
#pragma once

#include <rex/ppc/hook.h>
#include <rex/ppc/recompiled_code.h>

#include "fromdust_links.h"

#define FROMDUST_DECLARE(a) REX_EXTERN(sub_##a); REX_EXTERN(__imp__sub_##a);
FROMDUST_DEFAULT_HOOKS(FROMDUST_DECLARE)
FROMDUST_DUSTAI_HOOKS(FROMDUST_DECLARE)
#undef FROMDUST_DECLARE
#define FROMDUST_DECLARE(a) REX_EXTERN(sub_##a);
FROMDUST_DUSTAI_CALLS(FROMDUST_DECLARE)
#undef FROMDUST_DECLARE
