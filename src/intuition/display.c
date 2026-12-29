/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: which screens can be seen and where, building the display, moving screens and their order */
#include "intuition.h"
#include "screen.h"

/* From front to back: a screen is seen down to some lines above the highest one in front of it: the copper needs them. Three, or with SA_MinimizeISG as few as graphics says; without a line left, or on another monitor than the front one, it is hidden */
/* counted in interlace lines */
static BOOL visible(struct IntBase *ib)
{
    struct scr *s; LONG top = 0x7fff, gap = 6; BOOL change = FALSE, first = TRUE, alone = FALSE; ULONG mon = 0; UWORD lace = 0;
    for (s = SCR(ib->pub.FirstScreen); s; s = SCR(s->s.NextScreen)) {
        struct ViewPort *v = &s->s.ViewPort; BOOL il = v->Modes & LACE; LONG y = il ? s->s.TopEdge : s->s.TopEdge * 2, h = s->s.Height, n; UWORD old = v->Modes, last = first ? VPXF_LAST : 0; WORD oh = v->DHeight; BOOL hide;
        if (first) { mon = s->monitor; alone = s->exclusive; }
        hide = s->monitor != mon || !first && (alone || s->exclusive);
        if (!hide) { n = top == 0x7fff ? h : top - gap - y; if (!il && top != 0x7fff) n >>= 1; if (n > h) n = h; if (n <= 0 || top <= gap) hide = TRUE; else { v->DHeight = n; if (y < top) top = y; lace |= v->Modes & LACE; } }
        if (hide) v->Modes |= VP_HIDE; else v->Modes &= ~VP_HIDE; if ((s->vpe->Flags & VPXF_LAST) != last) { s->vpe->Flags ^= VPXF_LAST; s->made = FALSE; change = TRUE; }      /* the front one is the lowest: graphics wants to know which one that is */
        if (v->DxOffset != s->s.LeftEdge || v->DyOffset != s->s.TopEdge || v->Modes != old || v->DHeight != oh) { v->DxOffset = s->s.LeftEdge; v->DyOffset = s->s.TopEdge; s->made = FALSE; change = TRUE; } first = FALSE;
        if (!hide) { gap = 6; if (s->tight && s->s.NextScreen) { if (!s->made && !MakeVPort(&ib->pub.ViewLord, v)) s->made = TRUE; if (s->made && ((n = CalcIVG(&ib->pub.ViewLord, v)) || s->s.TopEdge > s->clip.MaxY)) gap = v->Modes & LACE ? n : n * 2; } }
    }
    ib->pub.ViewLord.Modes = ib->pub.ViewLord.Modes & ~LACE | lace; return change;
}
/* 0, or the error of graphics.library; the old display stays if there is no memory for the new list */
LONG i_rethink(struct IntBase *ib, BOOL all)
{
    struct View *v = &ib->pub.ViewLord; struct scr *s; struct cprlist *lof = v->LOFCprList, *shf = v->SHFCprList; struct ViewExtra *ve; LONG err = 0, e;
    if ((s = SCR(ib->pub.FirstScreen)) && ib->monitor != s->monitor) { struct MonitorInfo m; if (GetDisplayInfoData(NULL, &m, sizeof(m), DTAG_MNTR, s->id) && (m.ViewPosition.x != v->DxOffset || m.ViewPosition.y != v->DyOffset)) { v->DxOffset = m.ViewPosition.x; v->DyOffset = m.ViewPosition.y; all = TRUE; } }     /* each monitor has its own place */
    if ((s = SCR(ib->pub.FirstScreen)) && (ve = (struct ViewExtra *)GfxLookUp(v)) && (!ve->Monitor || ib->monitor != s->monitor)) { struct MonitorSpec *m = OpenMonitor(NULL, s->id); if (m) { if (ve->Monitor) CloseMonitor(ve->Monitor); ve->Monitor = m; ib->monitor = s->monitor; all = TRUE; } }     /* first of all: MakeVPort() goes by it */
    i_ptrres(ib); visible(ib);
    for (s = SCR(ib->pub.FirstScreen); s; s = SCR(s->s.NextScreen)) if (all || !s->made) { if (!(s->s.ViewPort.Modes & VP_HIDE)) { if ((e = MakeVPort(v, &s->s.ViewPort))) { err = e; continue; } } s->made = TRUE; }
    ObtainSemaphore(ib->gfx->ActiViewCprSemaphore);          /* over both, as 3.1: a monitor's own functions (Picasso96) can count on it */
    v->LOFCprList = v->SHFCprList = NULL; if ((e = MrgCop(v)) == MCOP_NO_MEM) { if (v->LOFCprList) FreeCprList(v->LOFCprList); if (v->SHFCprList) FreeCprList(v->SHFCprList); v->LOFCprList = lof; v->SHFCprList = shf; ReleaseSemaphore(ib->gfx->ActiViewCprSemaphore); return e; } LoadView(v); ReleaseSemaphore(ib->gfx->ActiViewCprSemaphore);
    *(volatile UWORD *)0xdff096 = 0x8120;                    /* bitplanes and sprites on, as in 3.1: WHDLoad leaves them off when a game ends */
    if (lof || shf) { WaitTOF(); if (lof) FreeCprList(lof); if (shf) FreeCprList(shf); }                           /* the old lists are free when the new one is on show */
    i_pmove(ib); return err;
}
LONG i_RethinkDisplay(IB) { LONG e; LOCK; e = i_rethink(ib, FALSE); UNLOCK; return e; }
LONG i_RemakeDisplay(IB) { struct scr *s; LONG e; LOCK; for (s = SCR(ib->pub.FirstScreen); s; s = SCR(s->s.NextScreen)) if (!s->parent && s->s.TopEdge > s->clip.MaxY) s->s.TopEdge = s->clip.MaxY; e = i_rethink(ib, TRUE); UNLOCK; return e; }
LONG i_MakeScreen(register struct scr *s R(a0), IB) { LONG e = 0; LOCK; if (!(s->s.ViewPort.Modes & VP_HIDE)) e = MakeVPort(&ib->pub.ViewLord, &s->s.ViewPort); s->made = !e; UNLOCK; return e; }
struct View *i_ViewAddress(IB) { return &ib->pub.ViewLord; }
struct ViewPort *i_ViewPortAddress(register struct Window *w R(a0), IB) { return &w->WScreen->ViewPort; }

/* where the parent is, in the lines of the child: both counted from the start of their display clips */
static LONG under(struct scr *s) { struct scr *p = s->parent; LONG y = p->s.TopEdge - p->clip.MinY; if (y < 0) y = 0; if (s->s.ViewPort.Modes & LACE) { if (!(p->s.ViewPort.Modes & LACE)) y *= 2; } else if (p->s.ViewPort.Modes & LACE) y >>= 1; return y + s->clip.MinY; }
void i_keep(struct scr *s) { if (s->parent) s->below = s->s.TopEdge - under(s); }
/* A screen larger than its display clip can be scrolled over all of it; one that is smaller stays inside; down it can go as far as it likes */
void i_place(struct scr *s, LONG x, LONG y)
{
    struct Rectangle *c = &s->clip; LONG w = c->MaxX - c->MinX + 1 - s->s.Width, h = c->MaxY - c->MinY + 1 - s->s.Height, lo = c->MinX, hi = c->MinX;
    if (w < 0) lo += w; else hi += w; if (x < lo) x = lo; if (x > hi) x = hi; lo = c->MinY; if (h < 0) lo += h; if (y < lo) y = lo; if (y > (s->exclusive ? c->MinY : 0x3fff)) y = s->exclusive ? c->MinY : 0x3fff; if (s->parent && y < (lo = under(s))) y = lo; s->s.LeftEdge = x; s->s.TopEdge = y;
}
static void moveto(struct IntBase *ib, struct scr *s, LONG x, LONG y)
{
    struct scr *k; LONG oy = s->s.TopEdge, ox = s->s.LeftEdge; i_place(s, x, y); if (s->s.TopEdge == oy && s->s.LeftEdge == ox) return; i_keep(s);
    for (k = SCR(ib->pub.FirstScreen); k; k = SCR(k->s.NextScreen)) if (k->parent == s) i_place(k, k->s.LeftEdge, under(k) + k->below); i_rethink(ib, FALSE);
}
void i_ScreenPosition(register struct scr *s R(a0), register ULONG flags R(d0), register LONG x R(d1), register LONG y R(d2), register LONG x2 R(d3), register LONG y2 R(d4), IB)
{
    LOCK; if (!s->fixed || flags & SPOS_FORCEDRAG) {
        if (flags & SPOS_MAKEVISIBLE) {          /* as little as needed; what does not fit shows its upper left corner */
            struct Rectangle *c = &s->clip; LONG l = s->s.LeftEdge, t = s->s.TopEdge; if (x2 + l > c->MaxX) l = c->MaxX - x2; if (x + l < c->MinX) l = c->MinX - x; if (y2 + t > c->MaxY) t = c->MaxY - y2; if (y + t < c->MinY) t = c->MinY - y; x = l; y = t;
        } else if (!(flags & SPOS_ABSOLUTE)) { x += s->s.LeftEdge; y += s->s.TopEdge; }
        moveto(ib, s, x, y); } UNLOCK;
}
void i_MoveScreen(register struct scr *s R(a0), register WORD dx R(d0), register WORD dy R(d1), IB) { i_ScreenPosition(s, SPOS_RELATIVE, dx, dy, 0, 0, ib); }

static void take(struct IntBase *ib, struct scr *s) { struct Screen **q; for (q = &ib->pub.FirstScreen; *q; q = &(*q)->NextScreen) if (*q == &s->s) { *q = s->s.NextScreen; return; } }
void i_order(struct IntBase *ib, struct scr *s, BOOL front) { struct Screen **q = &ib->pub.FirstScreen; if (!front) while (*q) q = &(*q)->NextScreen; s->s.NextScreen = *q; *q = &s->s; }
/* attached screens go to the front and to the back together, in the order they have; inside the family only when that is asked for */
void i_ScreenDepth(register struct scr *s R(a0), register ULONG flags R(d0), register APTR res R(a1), IB)
{
    struct scr *top, *k, *n; struct Screen **q, *list = NULL, **t = &list; LOCK; top = s->parent ? s->parent : s;
    k = n = NULL; if (flags & SDEPTH_INFAMILY) for (q = &ib->pub.FirstScreen; *q; q = &(*q)->NextScreen) { struct scr *z = SCR(*q); if (z != s && (z == top || z->parent == top)) { if (!k) k = z; n = z; } }
    if (k) {                                      /* changes places among the family's own; one without a family moves as always */
        take(ib, s); for (q = &ib->pub.FirstScreen; *q != &(flags & SDEPTH_TOBACK ? n : k)->s; q = &(*q)->NextScreen); if (flags & SDEPTH_TOBACK) q = &(*q)->NextScreen; s->s.NextScreen = *q; *q = &s->s;
    } else {
        for (q = &ib->pub.FirstScreen; *q; ) { k = SCR(*q); if (k == top || k->parent == top) { *q = k->s.NextScreen; *t = &k->s; t = &k->s.NextScreen; } else q = &(*q)->NextScreen; } *t = NULL;
        if (flags & SDEPTH_TOBACK) *q = list; else { *t = ib->pub.FirstScreen; ib->pub.FirstScreen = list; }
    }
    i_rethink(ib, FALSE); UNLOCK;
}
void i_ScreenToFront(register struct scr *s R(a0), IB) { i_ScreenDepth(s, SDEPTH_TOFRONT, NULL, ib); }
void i_ScreenToBack(register struct scr *s R(a0), IB) { i_ScreenDepth(s, SDEPTH_TOBACK, NULL, ib); }
struct Screen *i_wbench(struct IntBase *ib) { struct Screen *s; for (s = ib->pub.FirstScreen; s && (s->Flags & SCREENTYPE) != WBENCHSCREEN; s = s->NextScreen); return s; }
LONG i_WBenchToFront(IB) { struct Screen *s; LOCK; if ((s = i_wbench(ib))) i_ScreenToFront(SCR(s), ib); UNLOCK; return s != NULL; }
LONG i_WBenchToBack(IB) { struct Screen *s; LOCK; if ((s = i_wbench(ib))) i_ScreenToBack(SCR(s), ib); UNLOCK; return s != NULL; }

/* The flash: the background's complement for some frames. i_tick() ends it; the input handler calls that once a frame */
static void flip(struct IntBase *ib, struct scr *s) { ULONG c[3]; struct ViewPort *v = &s->s.ViewPort; GetRGB32(v->ColorMap, 0, 1, c); SetRGB32(v, 0, ~c[0], ~c[1], ~c[2]); }
void i_DisplayBeep(register struct scr *s R(a0), IB)
{
    struct scr *k; LOCK; for (k = SCR(ib->pub.FirstScreen); k; k = SCR(k->s.NextScreen)) if (!s || k == s) { if (!k->beep) { flip(ib, k); k->s.Flags |= BEEPING; } k->beep = BEEPTICKS; } UNLOCK;
}
void i_tick(IB) { struct scr *k; if (!AttemptSemaphore(&ib->lock)) return; for (k = SCR(ib->pub.FirstScreen); k; k = SCR(k->s.NextScreen)) if (k->beep && !--k->beep) { flip(ib, k); k->s.Flags &= ~BEEPING; } UNLOCK; }

ULONG i_LockIBase(register ULONG n R(d0), IB) { LOCK; return 0; }
void i_UnlockIBase(register ULONG l R(a0), IB) { UNLOCK; }

/* two buffers for one screen */
struct ScreenBuffer *i_AllocScreenBuffer(register struct scr *s R(a0), register struct BitMap *bm R(a1), register ULONG flags R(d0), IB)
{
    struct ScreenBuffer *b = AllocMem(sizeof(*b) + 8, MEMF_PUBLIC | MEMF_CLEAR); ULONG *own = (ULONG *)(b + 1); struct BitMap *old = s->s.RastPort.BitMap; if (!b) return NULL;
    if (flags & SB_SCREEN_BITMAP) { bm = old; own[1] = TRUE; } else if (!bm) { bm = AllocBitMap(s->s.Width, s->s.Height, s->s.BitMap.Depth, BMF_DISPLAYABLE | (flags & SB_COPY_BITMAP ? 0 : BMF_CLEAR) | (GetBitMapAttr(old, BMA_FLAGS) & BMF_INTERLEAVED), old); own[0] = TRUE;; }
    if (bm && flags & SB_COPY_BITMAP) { BltBitMap(old, 0, 0, bm, 0, 0, s->s.Width, s->s.Height, 0xc0, 0xff, NULL); WaitBlit(); }
    if (bm && (b->sb_DBufInfo = AllocDBufInfo(&s->s.ViewPort))) { b->sb_BitMap = bm; return b; } if (bm && own[0]) FreeBitMap(bm); FreeMem(b, sizeof(*b) + 8); return NULL;
}
void i_FreeScreenBuffer(register struct scr *s R(a0), register struct ScreenBuffer *b R(a1), IB)
{
    struct BitMap *bm; if (!b) return; bm = b->sb_BitMap; if (b->sb_DBufInfo) FreeDBufInfo(b->sb_DBufInfo); WaitBlit();       /* the bitmap on show goes with the screen; the one the screen was opened with goes with its buffer, unless it is the program's */
    if (bm != s->s.RastPort.BitMap && (*(ULONG *)(b + 1) ? TRUE : !(s->s.Flags & CUSTOMBITMAP) && b->sb_DBufInfo && ((ULONG *)(b + 1))[1])) FreeBitMap(bm); FreeMem(b, sizeof(*b) + 8);
}
ULONG i_ChangeScreenBuffer(register struct scr *s R(a0), register struct ScreenBuffer *b R(a1), IB)
{
    struct BitMap *bm = b->sb_BitMap; struct Layer *l; if (!AttemptSemaphore(&ib->lock)) return 0; if (s->beep) { UNLOCK; return 0; }
    LockLayerInfo(&s->s.LayerInfo); if (s->s.ViewPort.Modes & VP_HIDE) s->ras.BitMap = bm; else ChangeVPBitMap(&s->s.ViewPort, bm, b->sb_DBufInfo); s->s.RastPort.BitMap = bm; s->s.BitMap = *bm; for (l = s->s.LayerInfo.top_layer; l; l = l->back) l->rp->BitMap = bm; UnlockLayerInfo(&s->s.LayerInfo); UNLOCK; return 1;
}
