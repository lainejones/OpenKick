/* SPDX-License-Identifier: MPL-2.0 */
/* OkMMU [ON] [ROM] [COPYBACK] | OFF - okmmu.library from the command line and the boot list. Without a word: what is there.
 * ON: our tables, boards and chip RAM not cached, and the fast modes of a 68060. ROM: that, and the Kickstart from
 * fast RAM. COPYBACK: that, and fast RAM is written back later (DMA drivers must call CachePreDMA/PostDMA). OFF: as before.
 * ON moves a Kickstart that SoftKick started to fast RAM too: it lies in chip RAM, 30 times slower on the A4000.
 * The library is left open, so that it stays in memory. See docs/mmu.md */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include "../../include/okmmu.h"

static struct Library *M;
static ULONG call(int off, ULONG arg)
{
    register struct Library *b __asm("a6") = M;
    register ULONG r __asm("d0") = arg;
    register ULONG f __asm("a0") = (ULONG)M + off;
    __asm volatile("jsr a0@" : "+r"(r), "+r"(f) : "r"(b) : "d1", "a1", "cc", "memory");
    return r;
}

static int soft(void)                   /* SoftKick's restart code in the ROM: jmp x.l, "OKSK" */
{
    const UWORD *p = (const UWORD *)0xF80000;
    int i;
    for (i = 0; i < 0x4000; i++) if (p[i] == 0x4EF9 && *(const ULONG *)(p + i + 3) == 0x4F4B534BUL) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    static const char *st[] = { "none", "off", "ours", "somebody else's" };
    static const char *er[] = { "ok", "no MMU", "somebody else has the MMU", "no memory", "?", "not on", "refused" };
    const struct OkMMUInfo *i;
    ULONG e = 0;
    int n, w = 0, on = 0;

    for (n = 1; n < argc; n++) {
        char c = argv[n][0] & 0xDF, d = argv[n][1] & 0xDF;
        if (c == 'O' && d == 'N') on |= 1;
        else if (c == 'O' && d == 'F') w = -54;
        else if (c == 'R') on |= 2;
        else if (c == 'C') on |= 4;
        else { puts("Usage: OkMMU [ON] [ROM] [COPYBACK] | OFF"); return 20; }
    }
    if (!(M = OpenLibrary(OKMMU_NAME, 1)) && !(M = OpenLibrary("PROGDIR:Libs/" OKMMU_NAME, 1))) { puts("OkMMU: no okmmu.library"); return 20; }
    if ((on & 4) && M->lib_Version == 1 && M->lib_Revision < 2) { puts("OkMMU: COPYBACK needs okmmu.library 1.2"); return 20; }
    if (w) e = call(w, 0);
    if (!e && (on & 4)) e = call(-66, 0);
    if (!e && on) e = call(-48, 0);
    if (!e && (on & 2)) e = call(-60, 1);
    else if (!e && on && soft()) call(-60, 1);
    i = (const struct OkMMUInfo *)call(-30, 0);
    printf("OkMMU: CPU 680%d rev %d, MMU %s, tables %s, %ld KB: %s\n", i->cpu, i->revision, i->mmu ? "yes" : "no",
           st[i->state], (long)(i->tableMem >> 10), er[e < 7 ? e : 4]);
    if (M->lib_Version > 1 || M->lib_Revision > 1)
        printf("OkMMU:%s%s%s%s\n", i->speed & OKF_SUPER ? " superscalar" : "", i->speed & OKF_STORE ? " store-buffer" : "",
               i->speed & OKF_BRANCH ? " branch-cache" : "", i->speed & OKF_COPYBACK ? " copyback" : " write-through");
    return e ? 10 : 0;
}