/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the table of its calls, from calls.h, and what exec makes the library from */
#include <exec/types.h>
#include <graphics/gfxbase.h>
#include "calls.h"
typedef void (*F)(void);
#define X(n, o) extern void g_##n(void);
CALLS X(none, 0) X(libopen, 0) X(libclose, 0) X(init, 0)
#undef X
#define KEPT K(Draw, 0xf6) K(WritePixel, 0x144) K(ClearEOL, 0x2a) K(BltClear, 0x12c) K(WaitBOVP, 0x192) K(GetRGB4, 0x246) K(VBeamPos, 0x180) K(InitBitMap, 0x186) K(ScrollVPort, 0x24c) K(SetRast, 0xea) K(RectFill, 0x132) K(MrgCop, 0xd2) K(GetSprite, 0x198) K(NewRegion, 0x204) K(OrRectRegion, 0x1fe) K(AndRectRegion, 0x1f8) K(ClearRectRegion, 0x20a) K(XorRectRegion, 0x22e) K(ClearRegion, 0x210)        /* the same, but d1, a0 and a1 are kept: entry.S */
#define K(n, o) extern void g_k_##n(void);
KEPT
#undef K
#define LAST (0x438 / 6)                        /* one more than 3.1's last one, 0x432 */
/* a call that is not there, one of the private ones, gives 0 */
static const F vectors[LAST] = { [0 ... LAST - 2] = g_none, [0] = g_libopen, [1] = g_libclose,
#define X(n, o) [o / 6 - 1] = g_##n,
    CALLS
#undef X
#define K(n, o) [o / 6 - 1] = g_k_##n,
    KEPT
#undef K
    [LAST - 1] = (F)-1 };
const F g_inittab[] = { (F)sizeof(struct GfxBase), (F)vectors, 0, g_init };
