/* SPDX-License-Identifier: MPL-2.0 */
/* what the xln_Init of a new MonitorSpec fills in: called as the header describes it, for several numbers, and through a register as well. Words of the record that changed */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <graphics/gfxnodes.h>
#include <graphics/monitor.h>
#include <stdio.h>
#include <string.h>
static LONG call(APTR f, struct MonitorSpec *m, ULONG n)
{
    register LONG d0 __asm("d0") = n; register APTR a0 __asm("a0") = m; register APTR a1 __asm("a1") = m; register APTR a2 __asm("a2") = f; register APTR a6 __asm("a6") = GfxBase;
    __asm volatile ("move.l %0,-(sp)\n move.l %1,-(sp)\n jsr (%3)\n addq.l #8,sp" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory"); return d0;
}
int main(void)
{
    static const ULONG n[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0xa, 0xc, 0x10, 0x12, 0x14, 0x15, 0x16, 0x20, 0x11000, 0x21000, 0x91000, 0xffff }; int i, j, k;
    for (k = 0; k < (int)(sizeof(n) / sizeof(*n)); k++) { struct MonitorSpec *m = (struct MonitorSpec *)GfxNew(MONITOR_SPEC_TYPE); UWORD was[80], *w = (UWORD *)m; LONG r; if (!m) return 20; CopyMem(m, was, 160); r = call((APTR)m->ms_Node.xln_Init, m, n[k]); printf("n %lx -> %lx:", n[k], r); for (i = j = 0; i < 80; i++) if (w[i] != was[i]) printf(" %02x=%04x", i * 2, w[i]), j++; printf(" (%d)\n", j); r = call((APTR)m->ms_Node.xln_Init, m, n[k]); printf("  again -> %lx\n", r);
        if (m->ms_Special) { struct SpecialMonitor *t = m->ms_Special; UWORD *q = (UWORD *)t; printf("  special, found by GfxLookUp %d:", GfxLookUp(m) == (APTR)t); for (i = 0; i < (int)sizeof(*t) / 2; i++) printf(" %04x", q[i]); printf("\n"); } else if (GfxLookUp(m)) printf("  looked up\n"); }
    return 0;
}
