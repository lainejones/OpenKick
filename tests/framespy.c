/* SPDX-License-Identifier: MPL-2.0 */
/* framespy SECONDS: the drawing calls the task Workbench makes meanwhile, with their numbers and what lies behind the return address on the stack (NewIcons knows an icon's frame by an 8 there) */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <stdio.h>
#include <stdlib.h>
#define N 10
struct Rec { WORD which; WORD pen, mode; LONG d0, d1, d2, d3; WORD cx, cy; LONG s1, s2; } rec[900]; int nr; APTR old[N]; struct Task *me;
void bef(ULONG w, ULONG *r)
{
    struct Rec *q; struct RastPort *rp; struct Task *t = SysBase->ThisTask; if (!me && t->tc_Node.ln_Name && t->tc_Node.ln_Name[0] == 'W' && t->tc_Node.ln_Name[8] == 'h' && !t->tc_Node.ln_Name[9]) me = t; if (t != me || nr >= 900) return;
    q = &rec[nr++]; rp = (struct RastPort *)(w == 9 ? r[8] : r[9]); q->which = w; q->d0 = r[0]; q->d1 = r[1]; q->d2 = r[2]; q->d3 = r[3]; q->s1 = r[16]; q->s2 = r[17]; q->pen = q->mode = q->cx = q->cy = 0; if (rp && w != 8) { q->pen = rp->FgPen; q->mode = rp->DrawMode; q->cx = rp->cp_x; q->cy = rp->cp_y; }
    if (w == 7) { WORD *p = (WORD *)r[8]; q->d1 = ((LONG)p[0] << 16) | (UWORD)p[1]; q->d2 = ((LONG)p[2] << 16) | (UWORD)p[3]; }
    if (w == 8) { struct BitMap *b = (struct BitMap *)r[8]; q->d0 = b->BytesPerRow; q->d1 = b->Rows; q->cx = b->Flags; q->cy = b->Depth; q->pen = r[4]; q->mode = r[5]; q->s1 = r[6]; q->s2 = (LONG)b->Planes[0]; }        /* BytesPerRow, Rows, where to; size, flags and depth, minterm, first plane */
    if (w == 9) { WORD *p = (WORD *)r[9]; q->d2 = p[2]; q->d3 = p[3]; }
}
#define S(n) "_t" #n ": movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n pea " #n ".w\n jsr _bef\n addq.l #8,sp\n movem.l (sp)+,d0-d7/a0-a6\n move.l _old+4*" #n ",-(sp)\n rts\n"
__asm(".text\n" S(0) S(1) S(2) S(3) S(4) S(5) S(6) S(7) S(8) S(9));
extern void t0(), t1(), t2(), t3(), t4(), t5(), t6(), t7(), t8(), t9();
int main(int c, char **v)
{
    static const WORD at[N] = { 240, 246, 306, 342, 348, 354, 60, 336, 606, 114 }; static void (*const f[N])() = { t0, t1, t2, t3, t4, t5, t6, t7, t8, t9 }; static const char *const nm[N] = { "Move", "Draw", "RectFill", "SetAPen", "SetBPen", "SetDrMd", "Text", "PolyDraw", "BltBitMapRastPort", "DrawImage" }; int i;
    Forbid(); for (i = 0; i < N; i++) old[i] = SetFunction(i == 9 ? (struct Library *)IntuitionBase : (struct Library *)GfxBase, -at[i], (APTR)f[i]); CacheClearU(); Permit();
    Delay(50 * (c > 1 ? atoi(v[1]) : 5));
    Forbid(); for (i = 0; i < N; i++) SetFunction(i == 9 ? (struct Library *)IntuitionBase : (struct Library *)GfxBase, -at[i], old[i]); CacheClearU(); Permit(); Delay(10);
    for (i = 0; i < nr; i++) { struct Rec *q = &rec[i]; printf("%s %ld %ld %ld %ld pen %d mode %d at %d,%d stack %lx %lx\n", nm[q->which], (LONG)(WORD)q->d0, (LONG)(q->which == 7 ? q->d1 : (WORD)q->d1), (LONG)(q->which == 7 ? q->d2 : (WORD)q->d2), (LONG)(WORD)q->d3, q->pen, q->mode, q->cx, q->cy, q->s1, q->s2); }
    return 0;
}
