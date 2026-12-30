/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: the table of its calls, from calls.h, and what exec makes the library from */
#include "calls.h"
typedef void (*F)(void);
#define X(n, o) extern void i_##n(void);
CALLS X(OpenIntuition, 0) X(Intuition, 0) X(none, 0) X(SetIPrefs, 0) X(libopen, 0) X(libclose, 0) X(init, 0)
#undef X
#define KEPT K(LockPubScreen, 0x1fe) K(UnlockPubScreen, 0x204) K(MoveWindow, 0xa8) K(SizeWindow, 0x120) K(WindowToFront, 0x138) K(WindowToBack, 0x132) K(ActivateWindow, 0x1c2) K(WindowLimits, 0x13e) K(ReportMouse, 0xea) K(ModifyIDCMP, 0x96) K(MoveScreen, 0xa2) K(ScreenToFront, 0xfc) K(ScreenToBack, 0xf6) K(ShowTitle, 0x11a)        /* the same, but d1, a0 and a1 are kept: entry.S */
#define K(n, o) extern void i_k_##n(void);
KEPT
#undef K
#define BASESIZE 3150                           /* as in 3.1. Ours are 800 at most, struct IntBase; start.c looks whether it is enough */
#define LAST (0x33c / 6)
/* a call that is not there, one of the private ones, gives 0 */
static const F vectors[LAST + 1] = { [0 ... LAST - 1] = i_none, [0] = i_libopen, [1] = i_libclose, [0x1e / 6 - 1] = i_OpenIntuition, [0x24 / 6 - 1] = i_Intuition, [0x240 / 6 - 1] = i_SetIPrefs,
#define X(n, o) [o / 6 - 1] = i_##n,
    CALLS
#undef X
#define K(n, o) [o / 6 - 1] = i_k_##n,
    KEPT
#undef K
    [LAST] = (F)-1 };
const F i_inittab[] = { (F)BASESIZE, (F)vectors, 0, i_init };         /* the size is checked in start.c */
