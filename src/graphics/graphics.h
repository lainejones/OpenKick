/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library, shared by its parts. No global data: this goes into a ROM */
#define SysBase (*(struct ExecBase **)4)
#include <exec/execbase.h>
#include <inline/exec.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <graphics/regions.h>
#define R(r) __asm(#r)
/* has a program replaced this call? The ways inside that go past the library's table are ours, so then we take 3.1's way through it (tests/gfxinner.c): Picasso96 replaces BltPattern(), BltTemplate() and
   ReadPixelLine8() and leaves RectFill(), Text() and ReadPixelArray8(), which use them. FAR: such a bitmap has no planes in chip memory */
#define PATCHED(lvo) ((UWORD)(*(const UWORD *)((const UBYTE *)GfxBase - (lvo) + 2) - 0xf8) > 7)
#define FAR(b) ((ULONG)(b)->Planes[0] >= 0x200000)

LONG g_XorRegionRegion(register const struct Region *s R(a0), register struct Region *g R(a1));
