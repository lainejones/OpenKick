/* SPDX-License-Identifier: MPL-2.0 */
/* startcmp: GfxBase and the first copper list as our beginning makes them, against 3.1's as they are now. startcmp run ID...: ours takes the display over, interrupts and all, and shows modes for 3 seconds each */
#define OURS 1
#define main monmain
#include "monmap.c"
#undef main
#include <proto/dos.h>
#define CIA(res, off, d, a) ({ register LONG _d0 __asm("d0") = (d); register APTR _a1 __asm("a1") = (a); register APTR _a6 __asm("a6") = (res); __asm volatile ("jsr %c4(%%a6)" : "+r" (_d0), "+r" (_a1) : "r" (_a6), "r" (_d0), "i" (off) : "d1", "a0", "cc", "memory"); _d0; })
BOOL g_start(struct GfxBase *, BOOL);
void g_stop(struct GfxBase *);
int main(int c, char **v)
{
    static struct { ULONG jump[400]; UBYTE base[600]; } m; int i; UWORD *a, *b; struct GfxBase *was; setvbuf(stdout, NULL, _IOLBF, 0); GfxBase = rom = (struct GfxBase *)OpenLibrary("graphics.library", 39); was = ours = copy();
    CopyMem((UBYTE *)ours - rom->LibNode.lib_NegSize, m.base - rom->LibNode.lib_NegSize, rom->LibNode.lib_NegSize + sizeof(struct Library)); ours = (struct GfxBase *)m.base;
    if (c < 2) { printf("start %d\n", g_start(ours, FALSE)); for (a = (UWORD *)rom, b = (UWORD *)ours, i = 17; i < (int)sizeof(struct GfxBase) / 2; i++) if (a[i] != b[i]) printf(" %x:%04x,%04x", 2 * i, a[i], b[i]); printf("\ncopinit"); for (a = (UWORD *)rom->copinit, b = (UWORD *)ours->copinit, i = 0; i < (int)sizeof(struct copinit) / 2; i++) if (a[i] != b[i]) printf(" %d:%04x,%04x", i, a[i], b[i]); printf("\nended\n"); return 0; }
    printf("1\n"); Delay(5);
    /* 3.1's servers rest meanwhile */
    RemIntServer(5, &rom->vbsrv); CIA(rom->cia, -12, 2, &rom->timsrv); printf("2\n"); i = g_start(ours, TRUE); printf("start %d\n", i); GfxBase = ours; if (i && (mem = AllocMem(90000, MEMF_CHIP | MEMF_CLEAR))) { for (i = 2; i < c; i++) one(strtoul(v[i], 0, 16), 3); FreeMem(mem, 90000); }
    g_stop(ours); AddIntServer(5, &rom->vbsrv); CIA(rom->cia, -6, 2, &rom->timsrv); CIA(rom->cia, -18, 4, 0); SetIntVector(6, &rom->bltsrv); *(volatile ULONG *)0xdff080 = (ULONG)rom->copinit; GfxBase = rom; LoadView(rom->ActiView); printf("ended\n"); return 0;
}
