/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: small calls */
#include "intuition.h"

void i_CurrentTime(register ULONG *s R(a0), register ULONG *u R(a1), IB) { *s = ib->pub.Seconds; *u = ib->pub.Micros; }
/* less than the Preferences' time apart */
LONG i_DoubleClick(register ULONG s R(d0), register ULONG u R(d1), register ULONG s2 R(d2), register ULONG u2 R(d3), IB)
{
    LONG s0 = s2 - s, u0 = u2 - u; if (u0 < 0) { u0 += 1000000; s0--; }
    return s0 < (LONG)ib->dblclick.tv_secs || s0 == (LONG)ib->dblclick.tv_secs && u0 < (LONG)ib->dblclick.tv_micro;
}
/* the node and the memory are two pieces: FreeRemember can keep the memory */
APTR i_AllocRemember(register struct Remember **key R(a0), register ULONG size R(d0), register ULONG flags R(d1), IB)
{
    struct Remember *r = AllocMem(sizeof(*r), MEMF_PUBLIC); if (!r) return NULL; if (!(r->Memory = AllocMem(size, flags))) { FreeMem(r, sizeof(*r)); return NULL; }
    r->RememberSize = size; r->NextRemember = *key; *key = r; return r->Memory;
}
void i_FreeRemember(register struct Remember **key R(a0), register LONG really R(d0), IB)
{
    struct Remember *r, *n; for (r = *key; r; r = n) { n = r->NextRemember; if (really) FreeMem(r->Memory, r->RememberSize); FreeMem(r, sizeof(*r)); } *key = NULL;
}
