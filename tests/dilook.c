/* SPDX-License-Identifier: MPL-2.0 */
/* what lies behind a DisplayInfoHandle: the monitor files read in there themselves. Words of the record, then of everything its pointers lead to, two levels */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <graphics/displayinfo.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
#include <stdlib.h>
static ULONG seen[60]; static int ns;
static void dump(ULONG a, int n, int level, const char *what)
{
    UWORD *w = (UWORD *)a; int i; for (i = 0; i < ns; i++) if (seen[i] == a) return; if (ns < 60) seen[ns++] = a;
    printf("%*s%s %08lx", level * 2, "", what, a); for (i = 0; i < n / 2; i++) printf("%s%04x", i & 15 ? " " : "\n    ", w[i]); printf("\n");
    if (level < 2) for (i = 0; i < n / 2 - 1; i++) { ULONG p = *(ULONG *)(w + i); if (!(p & 1) && p > 0x7800000 && p < 0x8000000 && TypeOfMem((APTR)p)) { char t[20]; sprintf(t, "+%02x:", i * 2); dump(p, 0x70, level + 1, t); } }
}
int main(int c, char **v)
{
    static const ULONG id[] = { 0x11000, 0x21000, 0x29000, 0x21004 }; int i; printf("database %lx\n", (ULONG)((struct GfxBase *)GfxBase)->DisplayInfoDataBase);
    for (i = 0; i < 4; i++) { ULONG h = (ULONG)FindDisplayInfo(id[i]); ns = 0; printf("== %lx\n", id[i]); if (h) dump(h, 0x90, i ? 1 : 0, "handle"); }
    return 0;
}
