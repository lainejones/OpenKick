/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: alerts: a black display of their own with a thick frame, until a mouse button has been clicked or the time is up.
 * The buttons are read from the hardware: an alert may come when nothing else works any more */
#include "intuition.h"
#include "screen.h"
#include <graphics/view.h>
#include <graphics/rastport.h>

#define THICK 3                                 /* of the frame above and below; 6 points at the sides */
static UWORD held(void) { return (*(volatile UBYTE *)0xbfe001 & 0x40 ? 0 : 1) | (*(volatile UWORD *)0xdff016 & 0x400 ? 0 : 2); }
/* The text: x (a word), y of the base line (a byte), letters, a 0, and a byte that is not 0 if more follows. What does not fit into the picture is left out */
static void write(struct IntBase *ib, struct RastPort *rp, const UBYTE *s, LONG h)
{
    for (;;) { WORD x = s[0] << 8 | s[1]; LONG y = s[2], n = 0, k; s += 3; while (s[n]) n++; k = n; if (x < 0 || y < rp->TxBaseline || y - rp->TxBaseline + rp->TxHeight > h) k = 0; while (k && x + TextLength(rp, (STRPTR)s, k) > 640) k--; if (k) { Move(rp, x, y); Text(rp, (STRPTR)s, k); } s += n + 1; if (!*s++) return; }
}
static void frame(struct IntBase *ib, struct RastPort *rp, LONG h)
{
    RectFill(rp, 0, 0, 639, h < THICK ? h - 1 : THICK - 1); RectFill(rp, 0, h < THICK ? 0 : h - THICK, 639, h - 1); RectFill(rp, 0, 0, 5, h - 1); RectFill(rp, 634, 0, 639, h - 1);
}
static LONG show(struct IntBase *ib, ULONG num, const UBYTE *text, LONG h, ULONG time)
{
    struct { struct View v; struct ViewPort vp; struct RasInfo ri; struct BitMap bm; struct RastPort rp; struct TextAttr ta; } *a; struct View *old; struct TextFont *f; PLANEPTR p; LONG yes = FALSE; UWORD b, seen = 0, start, n = 0;
    if (h <= 0 || !time || !(a = AllocMem(sizeof(*a), MEMF_PUBLIC | MEMF_CLEAR))) return FALSE;
    if ((p = AllocRaster(640, h))) {
        InitBitMap(&a->bm, 1, 640, h); a->bm.Planes[0] = p; InitRastPort(&a->rp); a->rp.BitMap = &a->bm; SetRast(&a->rp, 0); SetAPen(&a->rp, 1); SetDrMd(&a->rp, JAM1);
        a->ta.ta_Name = "topaz.font"; a->ta.ta_YSize = 8; if ((f = OpenFont(&a->ta))) SetFont(&a->rp, f); write(ib, &a->rp, text, h); if (f) CloseFont(f);
        if (h > 1) h--;                         /* the last line stays free */
        frame(ib, &a->rp, h);
        InitView(&a->v); InitVPort(&a->vp); a->v.ViewPort = &a->vp; a->v.DxOffset = ib->pub.ViewLord.DxOffset; a->v.DyOffset = ib->pub.ViewLord.DyOffset; a->vp.RasInfo = &a->ri; a->ri.BitMap = &a->bm; a->vp.DWidth = 640; a->vp.DHeight = a->bm.Rows; a->vp.Modes = HIRES | SPRITES;
        if ((a->vp.ColorMap = GetColorMap(32))) {
            SetRGB4(&a->vp, 0, 1, 1, 1); if (num & DEADEND_ALERT) SetRGB4(&a->vp, 1, 15, 2, 0); else SetRGB4(&a->vp, 1, 15, 10, 2);
            LOCK;                               /* so that no screen comes in between */
            if (!MakeVPort(&a->v, &a->vp) && !MrgCop(&a->v)) {
                old = ib->gfx->ActiView; *(volatile UWORD *)0xdff034 = 0xff00; LoadView(&a->v); WaitTOF(); *(volatile UWORD *)0xdff096 = 0x20; for (b = 0; b < 8; b++) *(volatile ULONG *)(0xdff144 + 8 * b) = 0;	/* no pointer */ start = held();         /* a button that is down already does not count before it was up */
                for (;;) { WaitTOF(); if (!(++n & 63)) { SetAPen(&a->rp, n & 64 ? 0 : 1); frame(ib, &a->rp, h); } b = held();		/* the frame comes and goes, like in 3.1 */
                    if (start) start &= b; else if (b) seen |= b; else if (seen) { yes = seen & 1; break; } if (time != ~0UL && !--time) break; }
                LoadView(old); WaitTOF(); *(volatile UWORD *)0xdff096 = 0x8020; WaitTOF();
            }
            UNLOCK; FreeVPortCopLists(&a->vp); if (a->v.LOFCprList) FreeCprList(a->v.LOFCprList); if (a->v.SHFCprList) FreeCprList(a->v.SHFCprList); FreeColorMap(a->vp.ColorMap);
        }
        FreeRaster(p, 640, a->bm.Rows);
    }
    FreeMem(a, sizeof(*a)); return yes;
}
LONG i_DisplayAlert(register ULONG num R(d0), register const UBYTE *text R(a0), register UWORD h R(d1), IB) { return show(ib, num, text, h, ~0UL); }
LONG i_TimedDisplayAlert(register ULONG num R(d0), register const UBYTE *text R(a0), register UWORD h R(d1), register ULONG time R(a1), IB) { return show(ib, num, text, h, time); }
