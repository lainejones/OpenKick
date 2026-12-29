/* SPDX-License-Identifier: MPL-2.0 */
/* gfxtrace [id depth]: every call of graphics.library that comes from intuition itself while a screen is opened, moved back and closed. With Picasso96 running it shows what its patches get to see */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <exec/resident.h>
#include <graphics/gfxbase.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <stdlib.h>
#define MAX 180
static ULONG old[MAX], lo, hi; static UWORD *code; static struct Ent { WORD v, n; ULONG d[4], a[3]; } e[1500]; static WORD on; static struct Task *me; static BOOL run;
void note(ULONG *r)          /* d0-d3 a0-a2 a6, vector, old function, return address */
{
    if (run && FindTask(NULL) == me && r[10] >= lo && r[10] < hi && on < 1500) { struct Ent *x = &e[on]; WORD i; x->v = r[8]; for (i = 0; i < 4; i++) x->d[i] = r[i]; for (i = 0; i < 3; i++) x->a[i] = r[4 + i]; x->n = 1; if (on && x[-1].v == x->v && x->v != 153) x[-1].n++; else on++; }
}
/* move.l old,-(sp); pea vector; jmp both */
__asm("	.text\n	.even\n_both: movem.l d0-d3/a0-a2/a6,-(sp); move.l sp,-(sp); jsr _note; addq.l #4,sp; movem.l (sp)+,d0-d3/a0-a2/a6; addq.l #4,sp; rts\n");
extern void both();
static void show(const char *what) { WORD i; run = FALSE; printf("-- %s\n", what); for (i = 0; i < on; i++) { struct Ent *x = &e[i]; printf("-%d", x->v * 6); if (x->n > 1) printf(" x%d", x->n);
        switch (x->v) { case 153: printf(" AllocBitMap w %ld h %ld depth %ld flags %lx friend %lx", x->d[0], x->d[1], x->d[2], x->d[3], x->a[0]); break; case 160: printf(" GetBitMapAttr attr %lx", x->d[1]); break; case 65: printf(" InitBitMap depth %d w %d h %d", (WORD)x->d[0], (WORD)x->d[1], (WORD)x->d[2]); break; case 82: printf(" AllocRaster %d %d", (WORD)x->d[0], (WORD)x->d[1]); break; case 126: printf(" GetDisplayInfoData size %ld tag %lx id %lx", x->d[0], x->d[1], x->d[2]); break; case 121: printf(" FindDisplayInfo %lx", x->d[0]); break; case 119: printf(" OpenMonitor %lx", x->d[0]); break; case 95: printf(" GetColorMap %ld", x->d[0]); break; case 118: { printf(" VideoControl"); break; } } printf("\n"); } on = 0; }
int main(int argc, char **argv)
{
    ULONG id = argc > 1 ? strtoul(argv[1], NULL, 16) : 0x29000, depth = argc > 2 ? atoi(argv[2]) : 2; struct Resident *r = FindResident("intuition.library"); struct Screen *s; WORD i, n = GfxBase->LibNode.lib_NegSize / 6; ULONG err = 0; if (n > MAX - 1) n = MAX - 1; me = FindTask(NULL);
    lo = (ULONG)r; hi = (ULONG)r->rt_EndSkip; { UWORD *p = (UWORD *)hi; (void)p; } code = AllocMem(MAX * 14, MEMF_PUBLIC); printf("%lx %ld, intuition %lx bytes\n", id, depth, hi - lo > 0x30000 ? 0 : 1);
    Forbid(); for (i = 5; i <= n; i++) { UWORD *c = code + i * 7; old[i] = *(ULONG *)((UBYTE *)GfxBase - i * 6 + 2); c[0] = 0x2f3c; *(ULONG *)(c + 1) = old[i]; c[3] = 0x4878; c[4] = i; c[5] = 0x4ef9; }
    Permit(); FreeMem(code, MAX * 14); code = AllocMem(MAX * 16, MEMF_PUBLIC); Forbid(); for (i = 5; i <= n; i++) { UWORD *c = code + i * 8; c[0] = 0x2f3c; *(ULONG *)(c + 1) = old[i]; c[3] = 0x4878; c[4] = i; c[5] = 0x4ef9; *(ULONG *)(c + 6) = (ULONG)both; } CacheClearU(); for (i = 5; i <= n; i++) SetFunction((struct Library *)GfxBase, -i * 6, (ULONG (*)())(code + i * 8)); Permit();
    run = TRUE; s = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, depth, SA_Title, "Trace", SA_ErrorCode, (ULONG)&err, TAG_END); show("open"); printf("screen %s error %ld", s ? "yes" : "no", err); if (s) printf(" depth %ld flags %lx, BitMap.Depth %d BytesPerRow %d type %x", GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH), GetBitMapAttr(s->RastPort.BitMap, BMA_FLAGS), s->BitMap.Depth, s->BitMap.BytesPerRow, s->Flags); printf("\n");
    if (s) { struct ScreenBuffer *b; run = TRUE; b = AllocScreenBuffer(s, NULL, 0); show("AllocScreenBuffer"); if (b) { run = TRUE; ChangeScreenBuffer(s, b); show("ChangeScreenBuffer"); run = TRUE; FreeScreenBuffer(s, b); show("FreeScreenBuffer"); } run = TRUE; ScreenToBack(s); show("back"); run = TRUE; CloseScreen(s); show("close"); }
    Forbid(); for (i = 5; i <= n; i++) SetFunction((struct Library *)GfxBase, -i * 6, (ULONG (*)())old[i]); CacheClearU(); Permit(); Delay(5); printf("done\n"); return 0;
}
