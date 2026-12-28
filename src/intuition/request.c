/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: requesters in a window: each has a layer in front of the window's, which goes where the window goes */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"

/* ---- its layer ---- */
/* where it is to be on the screen: cut off at the window's right and lower borders, but not at the others, as in 3.1. FALSE: nothing of it is to be seen */
static BOOL area(const struct Window *w, const struct Requester *r, struct Rectangle *a)
{
    const struct Rectangle *b = &w->WLayer->bounds; LONG x = r->LeftEdge, y = r->TopEdge, x2 = x + r->Width - 1, y2 = y + r->Height - 1, n; n = GZZ(w) ? w->GZZWidth - 1 : w->Width - w->BorderRight - 1; if (x2 > n) x2 = n; n = GZZ(w) ? w->GZZHeight - 1 : w->Height - w->BorderBottom - 1; if (y2 > n) y2 = n;
    if (x2 < x || y2 < y) return FALSE; a->MinX = b->MinX + x; a->MinY = b->MinY + y; a->MaxX = b->MinX + x2; a->MaxY = b->MinY + y2; return TRUE;
}
static struct Requester *nth(const struct Window *w, LONG n) { struct Requester *r = w->FirstRequest; while (r && n--) r = r->OlderRequest; return r; }
static LONG count(const struct Window *w) { struct Requester *r; LONG n = 0; for (r = w->FirstRequest; r; r = r->OlderRequest) n++; return n; }
struct Layer *i_toplayer(struct Window *w) { struct Requester *r; for (r = w->FirstRequest; r; r = r->OlderRequest) if (r->ReqLayer) return r->ReqLayer; return w->WLayer; }
struct Requester *i_rof(struct Window *w, struct Layer *l) { struct Requester *r; for (r = w->FirstRequest; r; r = r->OlderRequest) if (r->ReqLayer == l) return r; return NULL; }
static void draw(struct IntBase *ib, struct Window *w, struct Requester *r)
{
    struct Layer *l = r->ReqLayer; struct RastPort rp; if (!l) return; LockLayerRom(l); rp = *l->rp;
    if (r->Flags & PREDRAWN) { if (r->ImageBMap) BltBitMapRastPort(r->ImageBMap, 0, 0, &rp, 0, 0, r->Width, r->Height, 0xc0); }
    else {
        if (!(r->Flags & NOREQBACKFILL)) { SetAPen(&rp, r->BackFill); RectFill(&rp, 0, 0, r->Width - 1, r->Height - 1); } if (r->Flags & USEREQIMAGE) i_DrawImage(&rp, r->ReqImage, 0, 0, ib);
        i_DrawBorder(&rp, r->ReqBorder, 0, 0, ib); i_PrintIText(&rp, r->ReqText, 0, 0, ib); i_glist(ib, w, r, r->ReqGadget, -1, 0);
    } UnlockLayerRom(l);
}
void i_rfresh(struct IntBase *ib, struct Requester *r) { struct Layer *l = r->ReqLayer; if (BeginUpdate(l)) draw(ib, l->Window, r); EndUpdate(l, TRUE); l->Flags &= ~(LAYERREFRESH | LAYERIREFRESH | LAYERIREFRESH2); }
/* makes the layer, just in front of the window and of the older requesters */
static void layer(struct IntBase *ib, struct Window *w, struct Requester *r, const struct Rectangle *a)
{
    struct Layer *l, *at = w->WLayer; struct Requester *o; struct Screen *s = w->WScreen; for (o = r->OlderRequest; o; o = o->OlderRequest) if (o->ReqLayer) { at = o->ReqLayer; break; }
    if (!(l = CreateUpfrontHookLayer(&s->LayerInfo, s->RastPort.BitMap, a->MinX, a->MinY, a->MaxX, a->MaxY, (r->Flags & SIMPLEREQ ? LAYERSIMPLE : LAYERSMART) | (at->Flags & LAYERBACKDROP), LAYERS_BACKFILL, NULL))) return;
    l->Window = w; r->ReqLayer = l; SetFont(l->rp, SCR(s)->di.dri_Font); SetSoftStyle(l->rp, s->Font->ta_Style, 0xff); if (at->front != l) MoveLayerInFrontOf(l, at); draw(ib, w, r); l->Flags &= ~(LAYERREFRESH | LAYERIREFRESH | LAYERIREFRESH2);
}
static void unlayer(struct IntBase *ib, struct Requester *r) { struct Layer *l = r->ReqLayer; if (!l) return; r->ReqLayer = NULL; InstallClipRegion(l, NULL); DeleteLayer(0, l); }

/* the window went somewhere, or has another size */
void i_rplace(struct IntBase *ib, struct Window *w)
{
    LONG n; struct Requester *r; struct Rectangle a; for (n = count(w); n--; ) {
        struct Layer *l; const struct Rectangle *b; WORD dx, dy, dw, dh; r = nth(w, n); l = r->ReqLayer; if (!area(w, r, &a)) { unlayer(ib, r); continue; } if (!l) { layer(ib, w, r, &a); continue; }
        b = &l->bounds; dx = a.MinX - b->MinX; dy = a.MinY - b->MinY; dw = a.MaxX - a.MinX - (b->MaxX - b->MinX); dh = a.MaxY - a.MinY - (b->MaxY - b->MinY); if (dw | dh) MoveSizeLayer(l, dx, dy, dw, dh); else if (dx | dy) MoveLayer(0, l, dx, dy);
    }
}
/* its depth: front: after the window went there; else before it goes */
void i_rdepth(struct IntBase *ib, struct Window *w, BOOL front) { struct Requester *r; LONG n; if (front) for (n = count(w); n--; ) { r = nth(w, n); if (r->ReqLayer) UpfrontLayer(0, r->ReqLayer); } else for (r = w->FirstRequest; r; r = r->OlderRequest) if (r->ReqLayer) BehindLayer(0, r->ReqLayer); }
void i_rbefore(struct IntBase *ib, struct Window *w) { struct Requester *r; LONG n; struct Layer *at = w->WLayer; for (n = count(w); n--; ) { r = nth(w, n); if (r->ReqLayer) { MoveLayerInFrontOf(r->ReqLayer, at); at = r->ReqLayer; } } }
void i_rclose(struct IntBase *ib, struct Window *w) { struct Requester *r; for (r = w->FirstRequest; r; r = r->OlderRequest) unlayer(ib, r); }

/* ---- the calls ---- */
void i_InitRequester(register struct Requester *r R(a0), IB) { UBYTE *p = (UBYTE *)r; LONG n = sizeof(*r); while (n--) *p++ = 0; }
/* POINTREL: from the middle of the window, or from the pointer, but inside the borders */
static void place(struct Window *w, struct Requester *r, BOOL menu)
{
    LONG x, y, n; if (!(r->Flags & POINTREL)) return; if (menu) { x = w->MouseX; y = w->MouseY; } else { x = (w->Width - r->Width) / 2; y = (w->Height - r->Height) / 2; } x += r->RelLeft; y += r->RelTop;
    n = w->Width - w->BorderRight - r->Width; if (x > n) x = n; n = w->Height - w->BorderBottom - r->Height; if (y > n) y = n; if (x < w->BorderLeft) x = w->BorderLeft; if (y < w->BorderTop) y = w->BorderTop; if (GZZ(w)) { x -= w->BorderLeft; y -= w->BorderTop; } r->LeftEdge = x; r->TopEdge = y;
}
LONG i_request(struct IntBase *ib, struct Requester *r, struct Window *w, BOOL menu)
{
    struct inp *in = ib->in; struct Rectangle a; if (r->Flags & REQACTIVE) return FALSE; if (in && in->state == GADGET && in->w == w) i_abort(ib); place(w, r, menu);
    r->RWindow = w; r->ReqLayer = NULL; r->OlderRequest = w->FirstRequest; w->FirstRequest = r; w->ReqCount++; r->Flags |= REQACTIVE; w->Flags |= WFLG_INREQUEST; i_gadded(ib, w, r, r->ReqGadget, -1);
    if (area(w, r, &a)) layer(ib, w, r, &a); i_damage(ib, w->WScreen, NULL); i_post(ib, w, IDCMP_REQSET, 1, w); return TRUE;
}
LONG i_Request(register struct Requester *r R(a0), register struct Window *w R(a1), IB) { LONG ok; if (!r || !w) return FALSE; LOCK; ok = i_request(ib, r, w, FALSE); UNLOCK; return ok; }
void i_EndRequest(register struct Requester *r R(a0), register struct Window *w R(a1), IB)
{
    struct Requester **q; struct inp *in = ib->in; if (!r || !w) return; LOCK; for (q = &w->FirstRequest; *q && *q != r; q = &(*q)->OlderRequest);
    if (*q) { if (in && in->state == GADGET && in->r == r) i_abort(ib); *q = r->OlderRequest; r->Flags &= ~REQACTIVE; if (--w->ReqCount <= 0) { w->ReqCount = 0; w->Flags &= ~WFLG_INREQUEST; } unlayer(ib, r); i_damage(ib, w->WScreen, NULL); i_post(ib, w, IDCMP_REQCLEAR, 0, w); } UNLOCK;
}
LONG i_SetDMRequest(register struct Window *w R(a0), register struct Requester *r R(a1), IB) { LONG ok = FALSE; LOCK; if (!w->DMRequest || !(w->DMRequest->Flags & REQACTIVE)) { w->DMRequest = r; ok = TRUE; } UNLOCK; return ok; }
LONG i_ClearDMRequest(register struct Window *w R(a0), IB) { return i_SetDMRequest(w, NULL, ib); }
