/* SPDX-License-Identifier: MPL-2.0 */
/* gvpmap: is $F80000 shown from RAM by a GVP A530, and from where? Changes one long in RAM for a moment, interrupts off, looks whether the ROM
 * changes with it, puts it back. Never touches the board's registers. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <dos/dos.h>
#include <proto/dos.h>
#include <stdio.h>
#define V(a) (*(volatile ULONG *)(a))
int main(void)
{
    static const ULONG at[] = { 0x280000, 0x380000, 0x580000, 0x980000 };
    ULONG i, o, bad, n = 0;
    printf("exec %d.%d, attn %04x\n", SysBase->LibNode.lib_Version, SysBase->LibNode.lib_Revision, SysBase->AttnFlags);
    for (i = 0; i < 4; i++) {
        ULONG a = at[i], old, rom, seen, back, took;
        if (!TypeOfMem((APTR)a) || !TypeOfMem((APTR)(a + 0x7FFFC))) { printf("%06x: no memory\n", a); continue; }
        for (bad = o = 0; o < 0x80000; o += 4) if (V(a + o) != V(0xF80000 + o)) bad++;
        Disable();
        old = V(a + 0x40000); rom = V(0xFC0000);
        V(a + 0x40000) = old ^ 0x00FF00FF; CacheClearU();
        seen = V(0xFC0000); took = V(a + 0x40000) != old;
        V(a + 0x40000) = old; CacheClearU();
        back = V(0xFC0000);
        Enable();
        printf("%06x: %u longs differ from the ROM, writing %s, %s%s\n", a, bad, took ? "works" : "is IGNORED", seen != rom ? "MAPPED at $F80000" : "not mapped", back != rom ? " (NOT PUT BACK)" : "");
        if (seen != rom) n++;
    }
    for (i = 0; i < 3; i++) {       /* how fast: 4 x 512 KB, in 1/50 or 1/60 s. The data cache holds 256 bytes, so it does not matter */
        static const ULONG w[] = { 0xF80000, 0x980000, 0x100000 };
        ULONG t, k, s = 0; volatile ULONG *p;
        struct DateStamp a, b;
        DateStamp(&a);
        for (k = 0; k < 4; k++) for (p = (volatile ULONG *)w[i], o = 0; o < 0x20000; o++) s += *p++;
        DateStamp(&b);
        t = (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick;
        printf("2 MB read at %06x: %u ticks (%x)\n", w[i], t, s & 15);
    }
    return n ? 0 : 5;
}
