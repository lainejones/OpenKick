/* SPDX-License-Identifier: MPL-2.0 */
/* chipwalk chip|fast|bus [CACR] - SoftKick's 68030 tables tried while somebody else's MMU set-up is running, which SoftKick's own trial leaves out.
 * 256 KB of RAM of the same kind are shown at $F80000, added up and run from there. chip: tables and memory in chip RAM, as SoftKick
 * has them. A machine that cannot do it hangs here, not in the middle of a restart. CACR: hex, normally as now.
 * bus: does looking for a diagnostic ROM at $F00000, where nothing is, find its own $1111 (what was on the bus last)? In both alignments */
#define main softkick_main
#include "../src/softkick/softkick.c"
#undef main
#include <stdio.h>
#include <stdlib.h>

extern void walk(), busread();
extern UBYTE busprog[], busprog_end[];

int main(int argc, char **argv)
{
    int bus = argc > 1 && argv[1][0] == 'b', chip = bus || (argc > 1 && argv[1][0] == 'c');
    ULONG len = 0x40000 * 2 + 0x2000, i, *a, sum = 0, *tab, k;
    struct Load n, o;
    struct { struct Load *n, *o; ULONG *addr, longs, sum, ran; void (*load)(); ULONG cacr; } t;
    UBYTE *mem;

    if (argc < 2 || (SysBase->AttnFlags & AFF_68040) || !(SysBase->AttnFlags & AFF_68030)) { printf("68030 only: chipwalk chip|fast [CACR]\n"); return 20; }
    ok_super(ok_probe, &regs);
    printf("now: tc %08lx crp %08lx %08lx tt %08lx %08lx\n", regs.tc, regs.urp, regs.srp, regs.tt[2], regs.tt[3]);
    if (!(mem = AllocMem(len, (chip ? MEMF_CHIP : MEMF_FAST) | MEMF_CLEAR))) { printf("no memory\n"); return 20; }
    a = (ULONG *)(((ULONG)mem + 0x2000 + 0x3FFFF) & ~0x3FFFFUL);        /* a 256 KB border; the tables right before it */
    tab = a - 0x1000 / 4;
    for (i = 0; i < 0x10000; i++) a[i] = i * 0x10003;
    a[0] = 0x702A4E75;                                                  /* moveq #42,d0; rts */
    for (i = 0; i < 0x10000; i++) sum += a[i];
    tables30((UBYTE *)tab, (ULONG)tab, IMAGE - 0x4000);
    tab[128 + (ROM >> 18)] = (ULONG)a | 0x1D;                           /* as SoftKick's descriptor for the image */
    CacheClearU();
    o = *(struct Load *)&regs.tc; o.branch = 0;
    memset(&n, 0, sizeof n);
    n.tc = 0x80C07760; n.urp = 0x80000002; n.srp = (ULONG)tab;
    t.n = &n; t.o = &o; t.addr = (ULONG *)ROM; t.longs = 0x10000; t.load = ok_load30;
    t.cacr = argc > 2 ? strtoul(argv[2], 0, 16) : CacheControl(0, 0);
    printf("tables at %08lx, memory at %08lx, cacr %04lx ...\n", (ULONG)tab, (ULONG)a, t.cacr); fflush(stdout);
    Delay(25);
    if (bus) for (k = 0; k < 4; k++) {
        CopyMem(busprog, (UBYTE *)a + (k & 1) * 2, busprog_end - busprog);
        CacheClearU();
        t.addr = (ULONG *)(ROM + (k & 1) * 2);
        t.cacr = k & 2 ? 0x2111 : 0;
        ok_super(busread, &t);
        printf("%s, caches %s: $1111 found %ld times of 1000, last read %04lx\n", k & 1 ? "as in 3.2.3" : "as in 3.1  ", k & 2 ? "on " : "off", t.ran, t.sum);
    } else
    for (k = 0; k < 5; k++) {
        t.sum = t.ran = 0;
        ok_super(walk, &t);
        printf("%s: sum %s, code %s\n", chip ? "chip" : "fast", t.sum == sum ? "right" : "WRONG", t.ran == 42 ? "ran" : "WRONG");
    }
    FreeMem(mem, len);
    return 0;
}
