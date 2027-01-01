/* SPDX-License-Identifier: MPL-2.0 */
/* maskspy SECONDS: every blit of every task meanwhile, with the source's bitmap and the mask: what programs like NewIcons ask for when an icon is drawn. tests/p96test.py SPY=1 */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define N 9
struct Rec { ULONG w, r[15], back; char task[20]; ULONG bm[6], sum, mask, mem, im[5]; } rec[400]; int nr; APTR old[N];
static ULONG sum(UBYTE *p, LONG n) { ULONG s = 0; if (!p || p == (UBYTE *)-1) return 0; while (n-- > 0) s = s * 3 + *p++; return s; }
void bef(ULONG w, ULONG *r)
{
    struct Rec *q; struct BitMap *b; struct Image *i; struct Task *t = SysBase->ThisTask; if (nr >= 400) return; q = &rec[nr++]; q->w = w; CopyMem(r, q->r, 60); q->back = r[15]; if (t->tc_Node.ln_Name) strncpy(q->task, t->tc_Node.ln_Name, 19);
    if (w < 5) { b = (struct BitMap *)r[8]; if (w == 4) b = ((struct RastPort *)r[8])->BitMap; if (w == 3) b = 0; if (b) { q->bm[0] = b->BytesPerRow; q->bm[1] = b->Rows; q->bm[2] = b->Flags; q->bm[3] = b->Depth; q->bm[4] = (ULONG)b->Planes[0]; q->bm[5] = (ULONG)b->Planes[1]; q->mem = TypeOfMem(b->Planes[0]); if (q->mem) q->sum = sum(b->Planes[0], b->BytesPerRow * b->Rows); } if (w == 2 && b) q->mask = sum((UBYTE *)r[10], b->BytesPerRow * b->Rows); }
    if (w == 5 && (i = (struct Image *)r[9])) { q->im[0] = i->Width; q->im[1] = i->Height; q->im[2] = i->Depth; q->im[3] = (ULONG)i->ImageData; q->im[4] = i->PlanePick << 8 | i->PlaneOnOff; q->mem = TypeOfMem(i->ImageData); }
}
#define S(n) "_t" #n ": movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n pea " #n ".w\n jsr _bef\n addq.l #8,sp\n movem.l (sp)+,d0-d7/a0-a6\n move.l _old+4*" #n ",-(sp)\n rts\n"
__asm(".text\n" S(0) S(1) S(2) S(3) S(4) S(5) S(6) S(7) S(8));
extern void t0(), t1(), t2(), t3(), t4(), t5(), t6(), t7(), t8();
int main(int c, char **v)
{
    static const WORD at[N] = { 30, 606, 636, 36, 552, 114, 306, 918, 924 }; static void (*const f[N])() = { t0, t1, t2, t3, t4, t5, t6, t7, t8 }; static const char *const nm[N] = { "BltBitMap", "BltBitMapRastPort", "BltMask", "BltTemplate", "ClipBlit", "DrawImage", "RectFill", "AllocBitMap", "FreeBitMap" }; int i, k;
    Forbid(); for (i = 0; i < N; i++) old[i] = SetFunction(i == 5 ? (struct Library *)IntuitionBase : (struct Library *)GfxBase, -at[i], (APTR)f[i]); CacheClearU(); Permit();
    Delay(50 * (c > 1 ? atoi(v[1]) : 5));
    Forbid(); for (i = 0; i < N; i++) SetFunction(i == 5 ? (struct Library *)IntuitionBase : (struct Library *)GfxBase, -at[i], old[i]); CacheClearU(); Permit(); Delay(10);
    for (i = 0; i < nr; i++) { struct Rec *q = &rec[i]; printf("%-17s %-12s from %08lx d", nm[q->w], q->task, q->back); for (k = 0; k < 8; k++) printf(" %lx", q->r[k]); printf(" a"); for (k = 0; k < 4; k++) printf(" %lx", q->r[8 + k]);
        if (q->bm[0]) printf(" | bm %ldx%ld fl %lx dep %ld pl %lx %lx mem %lx sum %lx", q->bm[0], q->bm[1], q->bm[2], q->bm[3], q->bm[4], q->bm[5], q->mem, q->sum); if (q->w == 2) printf(" mask %lx sum %lx mem %lx", q->r[10], q->mask, TypeOfMem((APTR)q->r[10])); if (q->im[0]) printf(" | im %ldx%ld dep %ld data %lx mem %lx pick %lx", q->im[0], q->im[1], q->im[2], q->im[3], q->mem, q->im[4]); printf("\n"); }
    return 0;
}
