/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: moving, sizing and depth of windows, what has to be drawn again after it, and the small calls about windows. All of it is done when the call returns; 3.1 leaves it to the task of input.device */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"

#define NEW LAYERIREFRESH                       /* damage nobody has looked at yet. LAYERREFRESH stays until the program has drawn */
static void fresh(struct IntBase *ib, struct Window *w) { i_post(ib, w, IDCMP_REFRESHWINDOW, 0, w); i_event(ib, IECLASS_EVENT, 0, IECODE_REFRESH, w); }
void i_damage(struct IntBase *ib, struct Screen *s, struct Window *done)
{
    struct Layer *l; struct Window *w; struct Requester *r; for (l = s->LayerInfo.top_layer; l; l = l->back) if (l->Flags & NEW) {
        l->Flags &= ~NEW; if (l == s->BarLayer) { if (BeginUpdate(l)) i_title(ib, SCR(s)); EndUpdate(l, TRUE); l->Flags &= ~LAYERREFRESH; continue; }
        if (!(w = l->Window)) continue; if ((r = i_rof(w, l))) { i_rfresh(ib, r); continue; } if (GZZ(w) && l != w->WLayer) { if (w == done) { BeginUpdate(l); EndUpdate(l, TRUE); } else { if (BeginUpdate(l)) { if (BeginUpdate(w->WLayer)) i_border(ib, w, FALSE); EndUpdate(w->WLayer, (w->Flags & WFLG_NOCAREREFRESH) != 0); } EndUpdate(l, TRUE); if (w->Flags & WFLG_NOCAREREFRESH) w->WLayer->Flags &= ~LAYERREFRESH; } l->Flags &= ~LAYERREFRESH; continue; }
        if (w != done && GZZ(w) && w->BorderRPort->Layer->Flags & NEW) { if (!(w->Flags & WFLG_NOCAREREFRESH)) fresh(ib, w); continue; }       /* together with the border */
        if (w != done) { if (BeginUpdate(l)) i_border(ib, w, FALSE); EndUpdate(l, FALSE); }
        if (w->Flags & WFLG_NOCAREREFRESH) { BeginUpdate(l); EndUpdate(l, TRUE); l->Flags &= ~LAYERREFRESH; } else fresh(ib, w);
    }
}
void i_BeginRefresh(register struct Window *w R(a0), IB) { struct Layer *l = w->WLayer; LockLayerInfo(l->LayerInfo); w->Flags |= WFLG_WINDOWREFRESH; if (!BeginUpdate(l)) EndUpdate(l, FALSE); }
void i_EndRefresh(register struct Window *w R(a0), register LONG done R(d0), IB)
{
    struct Layer *l = w->WLayer; if (l->Flags & LAYERUPDATING) EndUpdate(l, (WORD)done != 0); if ((WORD)done) l->Flags &= ~LAYERREFRESH; w->Flags &= ~WFLG_WINDOWREFRESH; UnlockLayerInfo(l->LayerInfo);
}

/* a strip of the old border: to be drawn again, and what is the program's ground from now on (inside the new borders) is cleared */
static void strip(struct IntBase *ib, struct Window *w, WORD x, WORD y, WORD x2, WORD y2, WORD W, WORD H, struct Rectangle *r)
{
    struct Region *c; r->MinX = x; r->MinY = y; r->MaxX = x2; r->MaxY = y2; if (x < w->BorderLeft) x = w->BorderLeft; if (y < w->BorderTop) y = w->BorderTop; if (x2 >= W - w->BorderRight) x2 = W - w->BorderRight - 1; if (y2 >= H - w->BorderBottom) y2 = H - w->BorderBottom - 1;
    if (x2 < x || y2 < y) return; c = InstallClipRegion(w->WLayer, NULL); EraseRect(w->RPort, x, y, x2, y2); if (c) InstallClipRegion(w->WLayer, c);
}
/* everything goes through here: the place and size are possible ones */
static BOOL change(struct IntBase *ib, struct Window *w, WORD x, WORD y, WORD W, WORD H)
{
    WORD dx = x - w->LeftEdge, dy = y - w->TopEdge, dw = W - w->Width, dh = H - w->Height; struct Layer *l = w->WLayer, *b = GZZ(w) ? w->BorderRPort->Layer : NULL; struct Rectangle r[2]; LONG ok = TRUE; WORD i; if (!(dx | dy | dw | dh)) return TRUE; r[0].MaxX = r[1].MaxX = -1; r[0].MinX = r[1].MinX = 0; if (dw | dh) i_gsized(ib, w, dw, dh, TRUE);
    if (!(dw | dh)) { ok = MoveLayer(0, l, dx, dy); if (ok && b && !MoveLayer(0, b, dx, dy)) { MoveLayer(0, l, -dx, -dy); ok = FALSE; } }      /* the inside first: that decides which parts of the border are lost */
    else if (b) {                                /* never smaller than a point, whatever the borders leave */
        WORD iw = W - w->BorderLeft - w->BorderRight, ih = H - w->BorderTop - w->BorderBottom, ow = l->bounds.MaxX - l->bounds.MinX + 1, oh = l->bounds.MaxY - l->bounds.MinY + 1; if (iw < 1) iw = 1; if (ih < 1) ih = 1;
        if ((ok = MoveSizeLayer(b, dx, dy, dw, dh))) MoveSizeLayer(l, dx, dy, iw - ow, ih - oh);
    } else {
        if (dw > 0 && w->BorderRight) strip(ib, w, w->Width - w->BorderRight, 0, w->Width - 1, w->Height - 1, W, H, &r[0]); if (dh > 0 && w->BorderBottom) strip(ib, w, 0, w->Height - w->BorderBottom, w->Width - 1, w->Height - 1, W, H, &r[1]); ok = MoveSizeLayer(l, dx, dy, dw, dh);
    }
    if (!ok) { i_border(ib, w, FALSE); return FALSE; } w->LeftEdge = x; w->TopEdge = y; w->Width = W; w->Height = H; w->GZZWidth = W - w->BorderLeft - w->BorderRight; w->GZZHeight = H - w->BorderTop - w->BorderBottom; w->MouseX -= dx; w->MouseY -= dy; if (w->FirstRequest) i_rplace(ib, w);
    if (dw | dh) { if (!b) { if (l->DamageList) for (i = 0; i < 2; i++) if (r[i].MaxX >= r[i].MinX) OrRectRegion(l->DamageList, &r[i]);
            if (l->DamageList) { struct Rectangle e; e.MinX = W - w->BorderRight; e.MinY = 0; e.MaxX = W - 1; e.MaxY = H - 1; if (w->BorderRight) OrRectRegion(l->DamageList, &e); e.MinX = 0; e.MinY = H - w->BorderBottom; if (w->BorderBottom) OrRectRegion(l->DamageList, &e); }
            l->Flags |= LAYERREFRESH | LAYERIREFRESH | LAYERIREFRESH2; }
        i_gdamage(ib, w, dw, dh); i_gsized(ib, w, dw, dh, FALSE); if (BeginUpdate(l)) i_border(ib, w, FALSE); EndUpdate(l, FALSE);       /* only there: the rest of the window is as it was */
    } return TRUE;
}
static void told(struct IntBase *ib, struct Window *w, BOOL sized) { if (sized) { i_post(ib, w, IDCMP_NEWSIZE, 0, w); i_event(ib, IECLASS_EVENT, 0, IECODE_NEWSIZE, w); } i_post(ib, w, IDCMP_CHANGEWINDOW, CWCODE_MOVESIZE, w); i_damage(ib, w->WScreen, sized ? w : NULL); }
/* the limits are for the size gadget; without one only the screen counts */
static void limit(struct Window *w, LONG *W, LONG *H) { if (w->Flags & WFLG_SIZEGADGET) { if (*W < w->MinWidth) *W = w->MinWidth; if (*W > w->MaxWidth) *W = w->MaxWidth; if (*H < w->MinHeight) *H = w->MinHeight; if (*H > w->MaxHeight) *H = w->MaxHeight; } }
static void box(struct IntBase *ib, struct Window *w, LONG x, LONG y, LONG W, LONG H)
{
    WORD sw = w->WScreen->Width, sh = w->WScreen->Height; limit(w, &W, &H); if (W > sw) W = sw; if (H > sh) H = sh; if (x + W > sw) x = sw - W; if (y + H > sh) y = sh - H; if (x < 0) x = 0; if (y < 0) y = 0; if (W > 0 && H > 0) change(ib, w, x, y, W, H); told(ib, w, TRUE);
}
void i_MoveWindow(register struct Window *w R(a0), register WORD dx R(d0), register WORD dy R(d1), IB)
{
    LONG x, y, n; LOCK; x = w->LeftEdge + dx; y = w->TopEdge + dy; if (x > (n = w->WScreen->Width - w->Width)) x = n; if (y > (n = w->WScreen->Height - w->Height)) y = n; if (x < 0) x = 0; if (y < 0) y = 0; change(ib, w, x, y, w->Width, w->Height); told(ib, w, FALSE); UNLOCK;
}
void i_SizeWindow(register struct Window *w R(a0), register WORD dx R(d0), register WORD dy R(d1), IB)
{
    LONG W, H, n; LOCK; W = w->Width + dx; H = w->Height + dy; limit(w, &W, &H); if (W > (n = w->WScreen->Width - w->LeftEdge)) W = n; if (H > (n = w->WScreen->Height - w->TopEdge)) H = n; if (W < 1) W = 1; if (H < 1) H = 1; change(ib, w, w->LeftEdge, w->TopEdge, W, H); told(ib, w, TRUE); UNLOCK;
}
void i_ChangeWindowBox(register struct Window *w R(a0), register WORD x R(d0), register WORD y R(d1), register WORD W R(d2), register WORD H R(d3), IB) { LOCK; box(ib, w, x, y, W, H); UNLOCK; }
void i_ZipWindow(register struct win *w R(a0), IB)
{
    WORD x, y, W, H; LOCK; x = w->zx; y = w->zy; W = w->zw; H = w->zh; if (w->keeppos) { x = w->w.LeftEdge; y = w->w.TopEdge; } w->zx = w->w.LeftEdge; w->zy = w->w.TopEdge; w->zw = w->w.Width; w->zh = w->w.Height; w->w.Flags ^= WFLG_ZOOMED; box(ib, &w->w, x, y, W, H); UNLOCK;
}

static void depth(struct IntBase *ib, struct Window *w) { if (WIN(w)->notify) i_post(ib, w, IDCMP_CHANGEWINDOW, CWCODE_DEPTH, w); i_damage(ib, w->WScreen, NULL); }
/* layers.library keeps backdrop windows and the title bar behind the others. Front and back move the border of a GimmeZeroZero window over its inside for a moment, which damages it, as in 3.1; MoveWindowInFrontOf doesn't */
void i_WindowToFront(register struct Window *w R(a0), IB) { LOCK; if (GZZ(w)) UpfrontLayer(0, w->BorderRPort->Layer); UpfrontLayer(0, w->WLayer); i_rdepth(ib, w, TRUE); depth(ib, w); UNLOCK; }
void i_WindowToBack(register struct Window *w R(a0), IB) { LOCK; i_rdepth(ib, w, FALSE); BehindLayer(0, w->WLayer); if (GZZ(w)) BehindLayer(0, w->BorderRPort->Layer); depth(ib, w); UNLOCK; }
void i_MoveWindowInFrontOf(register struct Window *w R(a0), register struct Window *o R(a1), IB)
{
    LOCK; if (o && w != o && w->WScreen == o->WScreen) { struct Layer *at = i_toplayer(o); MoveLayerInFrontOf(w->WLayer, at); if (GZZ(w)) MoveLayerInFrontOf(w->BorderRPort->Layer, at); i_rbefore(ib, w); depth(ib, w); } UNLOCK;
}
void i_ShowTitle(register struct scr *s R(a0), register BOOL on R(d0), IB)
{
    LOCK; if (on) s->s.Flags |= SHOWTITLE; else s->s.Flags &= ~SHOWTITLE; if (s->s.BarLayer) { if (on) UpfrontLayer(0, s->s.BarLayer); else BehindLayer(0, s->s.BarLayer); i_damage(ib, &s->s, NULL); } UNLOCK;
}
void i_ScrollWindowRaster(register struct Window *w R(a1), register WORD dx R(d0), register WORD dy R(d1), register WORD x R(d2), register WORD y R(d3), register WORD x2 R(d4), register WORD y2 R(d5), IB) { LOCK; ScrollRasterBF(w->RPort, dx, dy, x, y, x2, y2); if (dx | dy && (w->WLayer->Flags & (LAYERREFRESH | LAYERSIMPLE)) == (LAYERREFRESH | LAYERSIMPLE)) w->WLayer->Flags |= NEW; i_damage(ib, w->WScreen, NULL); UNLOCK; }

void i_ReportMouse(register LONG on R(d0), register struct Window *w R(a0), IB) { LOCK; if ((WORD)on) w->Flags |= WFLG_REPORTMOUSE; else w->Flags &= ~WFLG_REPORTMOUSE; UNLOCK; }
LONG i_SetMouseQueue(register struct win *w R(a0), register UWORD n R(d0), IB) { LONG o = w->mouseq; w->mouseq = n; return o; }
void i_SetPointer(register struct win *w R(a0), register UWORD *p R(a1), register WORD h R(d0), register WORD wd R(d1), register WORD x R(d2), register WORD y R(d3), IB) { LOCK; w->w.Pointer = p; w->w.PtrHeight = h; w->w.PtrWidth = wd; w->w.XOffset = x; w->w.YOffset = y; w->busy = FALSE; w->pointer = NULL; if (&w->w == ib->pub.ActiveWindow) i_pshow(ib); UNLOCK; }
void i_ClearPointer(register struct win *w R(a0), IB) { i_SetPointer(w, NULL, 0, 0, 0, 0, ib); }
void i_SetWindowPointerA(register struct win *w R(a0), register struct TagItem *t R(a1), IB) { LOCK; w->pointer = (APTR)GetTagData(WA_Pointer, 0, t); w->busy = GetTagData(WA_BusyPointer, 0, t) != 0; w->delay = GetTagData(WA_PointerDelay, 0, t) != 0; if (&w->w == ib->pub.ActiveWindow) i_pshow(ib); UNLOCK; }
void i_LendMenus(register struct win *w R(a0), register struct Window *to R(a1), IB) { w->lend = to; }
void i_HelpControl(register struct win *w R(a0), register ULONG flags R(d0), IB) { w->help = flags; }
