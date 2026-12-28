/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library, shared by its parts. No global data: this goes into a ROM */
#define SysBase (*(struct ExecBase **)4)
#include <exec/execbase.h>
#include <inline/exec.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <graphics/regions.h>
#define R(r) __asm(#r)

LONG g_XorRegionRegion(register const struct Region *s R(a0), register struct Region *g R(a1));
