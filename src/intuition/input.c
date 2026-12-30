/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: the input handler: pointer, buttons, keys, which gadget is active, dragging and sizing.
 * While something is dragged or a menu is open the lock stays with the task of input.device, and so do the layers: calls of programs wait, as in 3.1 */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"
#include <inline/keymap.h>
#define KeymapBase ib->keymap

/* ---- for the handlers below ---- */
void i_event(struct IntBase *ib, UWORD cls, UWORD sub, UWORD code, APTR addr)
{
    struct inp *in = ib->in; struct InputEvent *e; UWORD n; if (!in) return; n = in->put + 1; if (n == ECHOS) n = 0; if (n == in->got) return;
    e = in->echo; e += (LONG)in->put; e->ie_Class = cls; e->ie_SubClass = sub; e->ie_Code = code; e->ie_Qualifier = in->qual; e->ie_EventAddress = addr; e->ie_TimeStamp.tv_secs = ib->pub.Seconds; e->ie_TimeStamp.tv_micro = ib->pub.Micros; in->put = n;
}
BOOL i_back(struct inp *in) { return !in->ver || in->ver->ExecMessage.mn_Node.ln_Type == NT_REPLYMSG; }
BOOL i_key(struct IntBase *ib, struct InputEvent *e, UBYTE *c) { UBYTE b[8]; if (e->ie_Code & IECODE_UP_PREFIX || MapRawKey(e, (STRPTR)b, sizeof(b), NULL) != 1) return FALSE; *c = b[0]; return TRUE; }
static UBYTE upper(UBYTE c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

/* ---- where the pointer is: it counts points of a hires interlaced screen ---- */
void i_scale(const struct Screen *s, WORD *x, WORD *y) { const struct DrawInfo *d = &SCR(s)->di; *x = d->dri_Resolution.X > 33 ? 1 : d->dri_Resolution.X < 16 && !SCR(s)->fine ? -1 : 0; *y = d->dri_Resolution.Y > 33 ? 1 : 0; }
static WORD down(WORD v, WORD by) { return by < 0 ? v << -by : i_shr(v, by); }
static WORD up(WORD v, WORD by) { return by < 0 ? v >> -by : v << by; }
static struct Screen *below(struct IntBase *ib) { struct Screen *s; WORD x, y, m; for (s = ib->pub.FirstScreen; s; s = s->NextScreen) { i_scale(s, &x, &y); m = down(ib->pub.MouseY, y); if (m >= s->TopEdge && m < s->TopEdge + s->Height) return s; } return ib->pub.FirstScreen; }
static void inside(struct Window *w) { w->MouseX = w->WScreen->MouseX - w->LeftEdge; w->MouseY = w->WScreen->MouseY - w->TopEdge; w->GZZMouseX = w->MouseX - w->BorderLeft; w->GZZMouseY = w->MouseY - w->BorderTop; }
static void point(struct IntBase *ib, LONG x, LONG y)
{
    struct inp *in = ib->in; struct Screen *s = in->limited ? in->s : below(ib); struct Window *w; WORD xs, ys, sx, sy; LONG mx, my; if (!s) return; i_scale(s, &xs, &ys);
    { const struct Rectangle *c = &SCR(s)->clip; WORD W = c->MaxX > c->MinX ? c->MaxX - c->MinX : s->Width - 1, H = c->MaxY > c->MinY ? c->MaxY - c->MinY : s->Height - 1; if (H > s->Height - 1) H = s->Height - 1; mx = up(W, xs); my = up(H, ys); } if (x > mx) x = mx; if (y > my) y = my; if (x < 0) x = 0; if (y < 0) y = 0;
    if (in->limited) { sx = down(x, xs) - s->LeftEdge; sy = down(y, ys) - s->TopEdge; mx = sx; my = sy; if (sx > in->lim.MaxX) sx = in->lim.MaxX; if (sx < in->lim.MinX) sx = in->lim.MinX; if (sy > in->lim.MaxY) sy = in->lim.MaxY; if (sy < in->lim.MinY) sy = in->lim.MinY; if (sx != mx) x = up(sx + s->LeftEdge, xs); if (sy != my) y = up(sy + s->TopEdge, ys); }
    ib->pub.MouseX = x; ib->pub.MouseY = y; for (s = ib->pub.FirstScreen; s; s = s->NextScreen) { i_scale(s, &xs, &ys); s->MouseX = down(x, xs) - s->LeftEdge; s->MouseY = down(y, ys) - s->TopEdge; for (w = s->FirstWindow; w; w = w->NextWindow) inside(w); } i_pmove(ib);
}

/* ---- the active gadget ---- */
LONG i_count(struct Window *w, ULONG cls, UWORD qual) { struct IntuiMessage *m; LONG n = 0; for (m = WIN(w)->msgs; m; m = m->SpecialLink) if (m->Class & cls && m->ExecMessage.mn_Node.ln_Type == NT_MESSAGE && (!qual || m->Qualifier & qual)) n++; return n; }     /* the ones that are still out */
static void moves(struct IntBase *ib, struct Window *w) { if (w->IDCMPFlags & IDCMP_MOUSEMOVE && i_count(w, IDCMP_MOUSEMOVE, 0) < WIN(w)->mouseq) i_post(ib, w, IDCMP_MOUSEMOVE, IECODE_NOBUTTON, w); ib->in->rx = ib->pub.MouseX; ib->in->ry = ib->pub.MouseY; }
static BOOL inbox(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, WORD *at) { struct IBox b; i_gbox(&gi->gi_Domain, g, &b); i_GadgetMouse(g, gi, at, ib); return at[0] >= 0 && at[1] >= 0 && at[0] < b.Width && at[1] < b.Height; }
/* while a requester is open only the newest one's gadgets work, and those of the window's own that move, size and order it */
struct Gadget *i_hit(struct IntBase *ib, struct Window *w, struct Requester **from, BOOL help)
{
    struct Gadget *g, *bar = NULL; struct gi c; WORD at[2]; struct Requester *r = w->FirstRequest, *q; BOOL shut = r != NULL; *from = NULL;
    if (shut) { WORD x = w->WScreen->MouseX, y = w->WScreen->MouseY; for (q = r; q; q = q->OlderRequest) if (q->ReqLayer) { const struct Rectangle *b = &q->ReqLayer->bounds; if (x >= b->MinX && x <= b->MaxX && y >= b->MinY && y <= b->MaxY) break; } if (q && (q != r || help)) return NULL; r = q; if (r) shut = FALSE; }
    *from = r; for (g = r ? r->ReqGadget : w->FirstGadget; g; g = g->NextGadget) {
        if (g->GadgetType & GTYP_GZZGADGET && !GZZ(w) && !r || shut && !(g->GadgetType & GTYP_SYSGADGET)) continue; i_ginfo(ib, &c, w, r, g); if (!inbox(ib, &c.gi, g, at)) continue;
        if (g->GadgetType & GTYP_SYSGADGET) { if ((g->GadgetType & GTYP_SYSTYPEMASK) == GTYP_WDRAGGING) { bar = g; continue; } return shut && !help && (g->GadgetType & GTYP_SYSTYPEMASK) == GTYP_CLOSE ? NULL : g; }
        if (KIND(g) == GTYP_CUSTOMGADGET && !help) { struct gpHitTest m; m.MethodID = GM_HITTEST; m.gpht_GInfo = &c.gi; m.gpht_Mouse.X = at[0]; m.gpht_Mouse.Y = at[1]; if (!g->MutualExclude || !(UWORD)coerce((Class *)g->MutualExclude, g, &m)) continue; /* any answer but 0 counts, and of it only the lower half: 3.1's gadtools.library leaves rubbish */ }
        else if (KIND(g) == GTYP_BOOLGADGET && g->Activation & GACT_BOOLEXTEND && g->SpecialInfo) { const struct BoolInfo *b = g->SpecialInfo; if (b->Flags & BOOLMASK && b->Mask) { const UWORD *p = b->Mask; p += (LONG)at[1] * ((g->Width + 15) >> 4) + (at[0] >> 4); if (!(*p & 0x8000 >> (at[0] & 15))) continue; } }
        return g->Flags & GFLG_DISABLED && !help ? NULL : g;
    } return bar;
}
static ULONG call(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *g, ULONG what, struct InputEvent *e, LONG *term)
{
    struct gi c; WORD at[2]; i_ginfo(ib, &c, w, r, g); i_GadgetMouse(g, &c.gi, at, ib);
    if (KIND(g) != GTYP_CUSTOMGADGET) return i_act(ib, &c.gi, g, what, e, at[0], at[1], term); if (!g->MutualExclude) return GMR_NOREUSE;
    if (what == GM_GOINACTIVE) { struct gpGoInactive m; m.MethodID = what; m.gpgi_GInfo = &c.gi; m.gpgi_Abort = *term; return coerce((Class *)g->MutualExclude, g, &m); }
    { struct gpInput m; m.MethodID = what; m.gpi_GInfo = &c.gi; m.gpi_IEvent = e; m.gpi_Termination = term; m.gpi_Mouse.X = at[0]; m.gpi_Mouse.Y = at[1]; m.gpi_TabletData = NULL; return coerce((Class *)g->MutualExclude, g, &m); }
}
static void stop(struct IntBase *ib, LONG abort) { struct inp *in = ib->in; struct Gadget *g = in->g; if (!g) return; call(ib, in->w, in->r, g, GM_GOINACTIVE, NULL, &abort); g->Activation &= ~GACT_ACTIVEGADGET; in->g = NULL; in->state = IDLE; }
void i_abort(struct IntBase *ib) { struct inp *in = ib->in; if (in && in->state == GADGET) stop(ib, 1); }
/* the next one that Tab reaches, the same one if there is no other */
static struct Gadget *cycle(struct Window *w, struct Requester *r, struct Gadget *from, BOOL back)
{
    struct Gadget *g, *first = NULL, *before = NULL, *last = NULL, *after = NULL; BOOL seen = FALSE; for (g = r ? r->ReqGadget : w->FirstGadget; g; g = g->NextGadget) { BOOL ok = g->Flags & GFLG_TABCYCLE && !(g->Flags & GFLG_DISABLED); if (g == from) { seen = TRUE; if (ok) last = g; continue; } if (!ok) continue; if (!first) first = g; if (!seen) before = g; else if (!after) after = g; last = g; }
    g = back ? before ? before : last : after ? after : first; return g ? g : from;
}
static ULONG over(struct IntBase *ib, ULONG v, LONG term)       /* it said that it is done */
{
    struct inp *in = ib->in; struct Window *w = in->w; struct Requester *r = in->r; struct Gadget *g = in->g; stop(ib, 0); if (v & GMR_VERIFY && g->Activation & GACT_RELVERIFY) i_post(ib, w, IDCMP_GADGETUP, term, g);
    if (r && g->Activation & GACT_ENDGADGET && (v & GMR_VERIFY || KIND(g) != GTYP_CUSTOMGADGET && !(g->Activation & GACT_RELVERIFY))) { i_EndRequest(r, w, ib); return v; }
    if (v & (GMR_NEXTACTIVE | GMR_PREVACTIVE)) { i_go(ib, w, r, cycle(w, r, g, (v & GMR_PREVACTIVE) != 0), NULL); return GMR_NOREUSE; } return v;
}
ULONG i_go(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *g, struct InputEvent *e)
{
    struct inp *in = ib->in; LONG term = 0; ULONG v; in->state = GADGET; in->w = w; in->r = r; in->g = g; if (g->Activation & GACT_IMMEDIATE) i_post(ib, w, IDCMP_GADGETDOWN, 0, g); v = call(ib, w, r, g, GM_GOACTIVE, e, &term); g->Activation |= GACT_ACTIVEGADGET; if (r && KIND(g) == GTYP_BOOLGADGET && (g->Activation & (GACT_ENDGADGET | GACT_RELVERIFY)) == GACT_ENDGADGET) v = GMR_REUSE;       /* nothing to wait for */
    if (g->Activation & GACT_FOLLOWMOUSE && !v && (in->rx != ib->pub.MouseX || in->ry != ib->pub.MouseY)) moves(ib, w); return v ? over(ib, v, term) : 0;
}
LONG i_ActivateGadget(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), IB)
{
    struct inp *in; LONG ok = FALSE; if (!g || !w) return FALSE; LOCK; in = ib->in; if (!(g->GadgetType & GTYP_REQGADGET)) r = NULL;
    if (in && ib->pub.ActiveWindow == w && !(g->Flags & GFLG_DISABLED)) { if (in->state == GADGET && in->g == g) ok = TRUE; else if (in->state == IDLE) { ok = TRUE; if (r != w->FirstRequest) ; else if (KIND(g) == GTYP_STRGADGET || KIND(g) == GTYP_CUSTOMGADGET) i_go(ib, w, r, g, NULL); } } UNLOCK; return ok;
}
void i_want(struct IntBase *ib, struct Window *w)
{
    struct inp *in = ib->in; if (in && in->state == GADGET && (KIND(in->g) == GTYP_STRGADGET || KIND(in->g) == GTYP_CUSTOMGADGET)) i_abort(ib); if (!in || in->state == IDLE) i_activate(ib, w); else in->want = w;
}
struct Hook *i_SetEditHook(register struct Hook *h R(a0), IB) { struct Hook *o = NULL; LOCK; if (ib->in) { o = ib->in->edit ? ib->in->edit : i_stdedit(ib); ib->in->edit = h; } UNLOCK; return o; }
void i_gone(struct IntBase *ib, struct Window *w)
{
    struct inp *in = ib->in; if (!in) return; if (in->want == w) in->want = NULL; if (in->zip == w) { in->zip = NULL; in->ver = NULL; } if (in->helpw == w) in->helpw = NULL; if (in->late == w) in->late = NULL; if (in->dmw == w) in->dmw = NULL; if (in->state == IDLE) return;
    if (in->state == GADGET) { if (in->w == w) i_abort(ib); } else if (in->state == VERIFY) { if (in->mw == w) { in->state = IDLE; in->ver = NULL; } } else if (in->w == w || in->state == REQWAIT && in->mw == w) { in->state = IDLE; in->limited = FALSE; in->ver = NULL; }
}

/* ---- outlines ---- */
static void line(struct IntBase *ib, struct inp *in, LONG x, LONG y, LONG x2, LONG y2) { if (x < 0) x = 0; if (y < 0) y = 0; if (x2 >= in->s->Width) x2 = in->s->Width - 1; if (y2 >= in->s->Height) y2 = in->s->Height - 1; if (x2 >= x && y2 >= y) RectFill(&in->rp, x, y, x2, y2); }
static void outline(struct IntBase *ib, struct inp *in) { WORD x = in->out.Left, y = in->out.Top, x2 = x + in->out.Width - 1, y2 = y + in->out.Height - 1; line(ib, in, x, y, x2, y); if (y2 > y) line(ib, in, x, y2, x2, y2); line(ib, in, x, y + 1, x + 1, y2 - 1); line(ib, in, x2 - 1 > x + 1 ? x2 - 1 : x + 2, y + 1, x2, y2 - 1); }
static void drawn(struct IntBase *ib, struct inp *in, WORD x, WORD y, WORD w, WORD h)
{
    if (!in->shown) { LOCK; LockLayers(&in->s->LayerInfo); InitRastPort(&in->rp); in->rp.BitMap = in->s->RastPort.BitMap; SetDrMd(&in->rp, COMPLEMENT); } else outline(ib, in); in->out.Left = x; in->out.Top = y; in->out.Width = w; in->out.Height = h; in->shown = TRUE; outline(ib, in);
}
static BOOL erased(struct IntBase *ib, struct inp *in) { if (!in->shown) return FALSE; outline(ib, in); WaitBlit(); in->shown = FALSE; UnlockLayers(&in->s->LayerInfo); UNLOCK; return TRUE; }
static void dragging(struct IntBase *ib, struct inp *in)
{
    struct Window *w = in->w; WORD dx = in->s->MouseX - in->x, dy = in->s->MouseY - in->y; if (!in->shown && !(dx | dy)) return;
    if (in->state == DRAG) drawn(ib, in, w->LeftEdge + dx, w->TopEdge + dy, w->Width, w->Height); else if (i_back(in)) drawn(ib, in, w->LeftEdge, w->TopEdge, w->Width + dx, w->Height + dy);
}
static void dropped(struct IntBase *ib, struct inp *in, BOOL keep)
{
    struct Window *w = in->w; UWORD st = in->state; BOOL on = erased(ib, in); WORD dx = st == DRAG ? in->out.Left - w->LeftEdge : in->out.Width - w->Width, dy = st == DRAG ? in->out.Top - w->TopEdge : in->out.Height - w->Height;
    in->state = IDLE; in->limited = FALSE; in->ver = NULL; if (!on || !keep) dx = dy = 0; if (st == DRAG) { if (dx | dy) i_MoveWindow(w, dx, dy, ib); } else if (dx | dy) i_SizeWindow(w, dx, dy, ib); else i_post(ib, w, IDCMP_NEWSIZE, 0, w);
}
/* asks the window first if it wants that */
static void ask(struct IntBase *ib, struct Window *w) { struct inp *in = ib->in; in->ver = i_post(ib, w, IDCMP_SIZEVERIFY, 0, NULL) ? w->MessageKey : NULL; }

/* ---- system gadgets ---- */
static void lit(struct IntBase *ib, struct inp *in, BOOL on)
{
    struct Gadget *g = in->g; struct gi c; struct Layer *l; if (on == in->sel) return; in->sel = on; if (on) g->Flags |= GFLG_SELECTED; else g->Flags &= ~GFLG_SELECTED; i_ginfo(ib, &c, in->w, NULL, g); l = c.gi.gi_Layer; LockLayerRom(l); c.clip = l->ClipRegion ? InstallClipRegion(l, NULL) : NULL; i_system(ib, in->w, &c.rp, g); if (c.clip) InstallClipRegion(l, c.clip); UnlockLayerRom(l);
}
static BOOL onit(struct IntBase *ib, struct inp *in) { struct gi c; WORD at[2]; i_ginfo(ib, &c, in->w, NULL, in->g); return inbox(ib, &c.gi, in->g, at); }
static BOOL covered(struct IntBase *ib, struct Window *w)
{
    struct Layer *l = GZZ(w) ? w->BorderRPort->Layer : w->WLayer, *k; BOOL yes = FALSE; LockLayerInfo(l->LayerInfo); for (k = l->front; k && !yes; k = k->front) if (k->Window != w && !(k->bounds.MinX > l->bounds.MaxX || k->bounds.MaxX < l->bounds.MinX || k->bounds.MinY > l->bounds.MaxY || k->bounds.MaxY < l->bounds.MinY)) yes = TRUE; UnlockLayerInfo(l->LayerInfo); return yes;
}
static void press(struct IntBase *ib, struct inp *in, struct Window *w, struct Gadget *g)
{
    WORD k = g->GadgetType & GTYP_SYSTYPEMASK; struct Rectangle *r = &in->lim; struct Screen *s = w->WScreen; in->w = w; in->g = g; in->s = s; in->x = s->MouseX; in->y = s->MouseY; in->sel = FALSE; in->shown = FALSE;
    if (k == GTYP_WDRAGGING) { in->state = DRAG; r->MinX = in->x - w->LeftEdge; r->MinY = in->y - w->TopEdge; r->MaxX = in->x + s->Width - w->LeftEdge - w->Width; r->MaxY = in->y + s->Height - w->TopEdge - w->Height; in->limited = TRUE; drawn(ib, in, w->LeftEdge, w->TopEdge, w->Width, w->Height); }
    else if (k == GTYP_SIZING) {
        LONG W = w->MaxWidth, H = w->MaxHeight; if (W > s->Width - w->LeftEdge) W = s->Width - w->LeftEdge; if (H > s->Height - w->TopEdge) H = s->Height - w->TopEdge; in->state = SIZE; r->MinX = in->x + (w->MinWidth < w->Width ? w->MinWidth - w->Width : 0); r->MinY = in->y + (w->MinHeight < w->Height ? w->MinHeight - w->Height : 0); r->MaxX = in->x + (W > w->Width ? W - w->Width : 0); r->MaxY = in->y + (H > w->Height ? H - w->Height : 0); in->limited = TRUE; ask(ib, w); if (i_back(in)) drawn(ib, in, w->LeftEdge, w->TopEdge, w->Width, w->Height);
    } else { in->state = SYSTEM; lit(ib, in, TRUE); }
}
static void release(struct IntBase *ib, struct inp *in)
{
    struct Window *w = in->w; WORD k = in->g->GadgetType & GTYP_SYSTYPEMASK; BOOL yes = in->sel; lit(ib, in, FALSE); in->state = IDLE; in->g = NULL; if (!yes) return;
    if (k == GTYP_CLOSE) i_post(ib, w, IDCMP_CLOSEWINDOW, 0, NULL); else if (k == GTYP_WDEPTH) { if (covered(ib, w)) i_WindowToFront(w, ib); else i_WindowToBack(w, ib); } else if (k == GTYP_WZOOM) { ask(ib, w); in->zip = w; }
}

/* ---- buttons ---- */
static struct Window *window(struct IntBase *ib, struct Screen *s, BOOL *bar) { struct Layer *l; LockLayerInfo(&s->LayerInfo); l = WhichLayer(&s->LayerInfo, s->MouseX, s->MouseY); UnlockLayerInfo(&s->LayerInfo); *bar = l && l == s->BarLayer; return l ? l->Window : NULL; }
/* a requester keeps buttons and keys from its window, unless it is a noisy one */
static BOOL quiet(const struct Window *w) { return w->FirstRequest && !(w->FirstRequest->Flags & NOISYREQ); }
static BOOL told(struct IntBase *ib, struct Window *w, UWORD code) { if (w && quiet(w)) return TRUE; return w && i_post(ib, w, IDCMP_MOUSEBUTTONS, code, w); }
static BOOL depthbox(struct Screen *s) { const struct Gadget *g = (struct Gadget *)&SCR(s)->depth; WORD x = g->LeftEdge + (g->Flags & GFLG_RELRIGHT ? s->Width - 1 : 0); return g->Width && s->MouseX >= x && s->MouseX < x + g->Width && s->MouseY >= g->TopEdge && s->MouseY < g->TopEdge + g->Height; }
/* ---- a requester for a double click with the right button ---- */
#define FARX 10                                 /* so far the pointer may go between the clicks */
#define FARY 5
BOOL i_twice(struct IntBase *ib) { const struct inp *in = ib->in; WORD x, y; if (!in->dmw) return FALSE; x = in->dmw->MouseX - in->dmx; y = in->dmw->MouseY - in->dmy; return x <= FARX && x >= -FARX && y <= FARY && y >= -FARY && i_DoubleClick(in->dms, in->dmm, ib->pub.Seconds, ib->pub.Micros, ib); }
static void asked(struct IntBase *ib, struct inp *in) { struct Window *w = in->mw; in->state = IDLE; in->ver = NULL; if (w->DMRequest) i_request(ib, w->DMRequest, w, TRUE); }
static BOOL twice(struct IntBase *ib, struct inp *in, struct Window *w)
{
    if (!w->DMRequest || w->DMRequest->Flags & REQACTIVE) return FALSE; if (in->dmw != w || !i_twice(ib)) { in->dmw = w; in->dms = ib->pub.Seconds; in->dmm = ib->pub.Micros; in->dmx = w->MouseX; in->dmy = w->MouseY; return FALSE; }
    in->dmw = in->late = NULL; in->mw = w; in->waited = 0; in->state = REQWAIT; in->ver = i_post(ib, w, IDCMP_REQVERIFY, 0, NULL) ? w->MessageKey : NULL; if (!in->ver) asked(ib, in); return TRUE;
}
static BOOL button(struct IntBase *ib, struct InputEvent *e)     /* TRUE: used up */
{
    struct inp *in = ib->in; struct Window *w; struct Gadget *g; struct Requester *r; UWORD code = e->ie_Code; ULONG v; LONG term = 0; BOOL bar;
again:
    switch (in->state) {
    case GADGET: if (!(v = call(ib, in->w, in->r, in->g, GM_HANDLEINPUT, e, &term))) return TRUE; if (over(ib, v, term) & GMR_REUSE) goto again; return TRUE;
    case SYSTEM: if (code == SELECTUP) release(ib, in); return TRUE;
    case DRAG: case SIZE: if (code == SELECTUP || code == MENUDOWN) dropped(ib, in, code == SELECTUP); return TRUE;
    case SCREENBAR: if (code == SELECTUP) in->state = IDLE; return TRUE;
    case SCREENDEPTH: if (code == SELECTUP) { in->state = IDLE; if (depthbox(in->s)) i_ScreenDepth(SCR(in->s), in->s == ib->pub.FirstScreen ? SDEPTH_TOBACK : SDEPTH_TOFRONT, NULL, ib); } return TRUE;
    case VERIFY: if (code == MENUUP) { w = in->mw; in->state = IDLE; in->ver = NULL; w->Flags &= ~WFLG_MENUSTATE; if (!in->hot) told(ib, w, code); i_post(ib, w, IDCMP_MENUPICK, MENUNULL, NULL); } return TRUE;
    case REQWAIT: return TRUE;
    case MENU: if (code == MENUUP) i_menuup(ib); else if (code == SELECTDOWN || code == SELECTUP) i_menuclick(ib, code == SELECTDOWN); return TRUE;
    }
    if (code == SELECTDOWN) {
        struct Screen *s = below(ib); if (!s) return FALSE; w = window(ib, s, &bar); in->s = s; if (bar) { in->y = s->MouseY; in->state = depthbox(s) ? SCREENDEPTH : SCREENBAR; return TRUE; }
        if (w != ib->pub.ActiveWindow) i_activate(ib, w); if (!w) return TRUE; if ((g = i_hit(ib, w, &r, FALSE))) { if (g->GadgetType & GTYP_SYSGADGET && !r) press(ib, in, w, g); else { ULONG v; BOOL end = r && KIND(g) != GTYP_CUSTOMGADGET && (g->Activation & (GACT_ENDGADGET | GACT_RELVERIFY)) == GACT_ENDGADGET; v = i_go(ib, w, r, g, e); if (end && v) return told(ib, w, code); } return TRUE; }
        return told(ib, w, code);
    }
    if (!(w = ib->pub.ActiveWindow)) return TRUE; if (code == MENUDOWN && !w->FirstRequest && !(w->Flags & WFLG_RMBTRAP)) { if (!twice(ib, in, w)) i_menudown(ib, w); return TRUE; } return told(ib, w, code);
}
static void travelled(struct IntBase *ib, struct InputEvent *e, LONG dx, LONG dy)       /* the pointer moved; e: as a gadget is to see it */
{
    struct inp *in = ib->in; struct Window *w = ib->pub.ActiveWindow; LONG term = 0; ULONG v;
    switch (in->state) {
    case GADGET: if ((v = call(ib, in->w, in->r, in->g, GM_HANDLEINPUT, e, &term))) { over(ib, v, term); break; } if (dx | dy && in->g->Activation & GACT_FOLLOWMOUSE && !(w && w->Flags & WFLG_REPORTMOUSE)) moves(ib, in->w); break;
    case SYSTEM: lit(ib, in, onit(ib, in)); return;
    case DRAG: case SIZE: dragging(ib, in); return;
    case SCREENBAR: { WORD d = in->s->MouseY - in->y; if (d) { WORD xs, ys; i_MoveScreen(in->s, 0, d, ib); i_scale(in->s, &xs, &ys); point(ib, ib->pub.MouseX, up(in->y + in->s->TopEdge, ys)); } return; }
    case MENU: i_menumove(ib); return; case VERIFY: case SCREENDEPTH: case REQWAIT: return;
    }
    if (!(dx | dy) || !w || !(w->Flags & WFLG_REPORTMOUSE)) return;
    if (w->IDCMPFlags & IDCMP_DELTAMOVE) { in->moved = TRUE; in->dx = dx; in->dy = dy; moves(ib, w); in->moved = FALSE; } else moves(ib, w);
}
static void move(struct IntBase *ib, const struct InputEvent *from, LONG x, LONG y, LONG dx, LONG dy) { struct InputEvent e = *from; e.ie_NextEvent = NULL; e.ie_Class = IECLASS_RAWMOUSE; e.ie_SubClass = 0; e.ie_Code = IECODE_NOBUTTON; point(ib, x, y); travelled(ib, &e, dx, dy); }

/* ---- keys ---- */
#define CMDKEYS (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)
#define SHIFT (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)
static BOOL held(struct IntBase *ib, const struct InputEvent *from, UBYTE *was, BOOL now, UWORD code) { struct InputEvent e; if (*was == now) return FALSE; *was = now; e = *from; e.ie_NextEvent = NULL; e.ie_Class = IECLASS_RAWMOUSE; e.ie_Code = now ? code : code | IECODE_UP_PREFIX; e.ie_X = e.ie_Y = 0; button(ib, &e); return TRUE; }
static BOOL key(struct IntBase *ib, struct InputEvent *e)
{
    struct inp *in = ib->in; struct Window *w; UWORD code = e->ie_Code, q = e->ie_Qualifier; BOOL up_ = (code & IECODE_UP_PREFIX) != 0, used; LONG term = 0; ULONG v; UBYTE c; UWORD k = code & 0x7f;
    used = held(ib, e, &in->left, (q & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_LALT)) == (IEQUALIFIER_LCOMMAND | IEQUALIFIER_LALT), IECODE_LBUTTON); used |= held(ib, e, &in->right, (q & (IEQUALIFIER_RCOMMAND | IEQUALIFIER_RALT)) == (IEQUALIFIER_RCOMMAND | IEQUALIFIER_RALT), IECODE_RBUTTON); if (used || k >= 0x64 && k <= 0x67 && (in->left | in->right)) return TRUE;
    if (q & CMDKEYS && k >= CURSORUP && k <= CURSORLEFT) { LONG n = q & SHIFT ? 40 : q & IEQUALIFIER_REPEAT ? 3 : 1, dx = k == CURSORRIGHT ? n : k == CURSORLEFT ? -n : 0, dy = k == CURSORDOWN ? n : k == CURSORUP ? -n : 0; if (n != 40) dy *= 2; if (!up_) move(ib, e, ib->pub.MouseX + dx, ib->pub.MouseY + dy, dx, dy); return TRUE; }
    if (in->state == GADGET) { if (!(v = call(ib, in->w, in->r, in->g, GM_HANDLEINPUT, e, &term)) || !(over(ib, v, term) & GMR_REUSE)) return TRUE; } else if (in->state == MENU) { if (!up_ && k == 0x5f) { struct Window *m = in->mw; if (WIN(m)->menuhelp) { in->mup = TRUE; i_menuup(ib); } } return TRUE; }
    if (q & IEQUALIFIER_LCOMMAND) { struct InputEvent p = *e; UBYTE d; p.ie_Code = k; if (i_key(ib, &p, &d) && ((d = upper(d)) == upper(ib->set.ctl.key[1]) || d == upper(ib->set.ctl.key[0]))) { if (!up_) { if (d == upper(ib->set.ctl.key[0])) i_WBenchToFront(ib); else if (ib->pub.FirstScreen) i_ScreenDepth(SCR(ib->pub.FirstScreen), SDEPTH_TOBACK, NULL, ib); } return TRUE; } }
    if (!(w = ib->pub.ActiveWindow) || quiet(w)) return TRUE; if (!up_ && !w->FirstRequest && q & IEQUALIFIER_RCOMMAND && in->state == IDLE && i_menukey(ib, w, e)) return TRUE;
    if (!(w->IDCMPFlags & (IDCMP_VANILLAKEY | IDCMP_RAWKEY))) return FALSE; if (up_ && w->IDCMPFlags & IDCMP_VANILLAKEY) return TRUE; if (q & IEQUALIFIER_REPEAT && i_count(w, IDCMP_VANILLAKEY | IDCMP_RAWKEY, IEQUALIFIER_REPEAT) >= WIN(w)->rptq) return TRUE;
    if (w->IDCMPFlags & IDCMP_VANILLAKEY && i_key(ib, e, &c)) { i_post(ib, w, IDCMP_VANILLAKEY, c, NULL); return TRUE; }
    if (w->IDCMPFlags & IDCMP_RAWKEY && i_post(ib, w, IDCMP_RAWKEY, code, e->ie_EventAddress)) return TRUE; return TRUE;
}

/* ---- the time ---- */
static void help(struct IntBase *ib, struct inp *in)
{
    struct Window *a = ib->pub.ActiveWindow, *w; struct Screen *s; struct Gadget *g = NULL; struct Requester *r; APTR what = NULL; UWORD code = 0xffff; BOOL bar; if (!a || !(WIN(a)->help & HC_GADGETHELP) || !(s = below(ib))) return;
    if (in->helpw == a && in->hx == ib->pub.MouseX && in->hy == ib->pub.MouseY) return; in->hx = ib->pub.MouseX; in->hy = ib->pub.MouseY; if ((w = window(ib, s, &bar)) == a) { what = w; if ((g = i_hit(ib, w, &r, TRUE))) { if (g->GadgetType & GTYP_SYSGADGET) what = g; else if (g->Flags & GFLG_EXTENDED && ((struct ExtGadget *)g)->MoreFlags & GMORE_GADGETHELP) { what = g; if (KIND(g) == GTYP_CUSTOMGADGET && g->MutualExclude) { struct gi c; struct gpHitTest m; WORD at[2]; ULONG v; i_ginfo(ib, &c, w, NULL, g); inbox(ib, &c.gi, g, at); m.MethodID = GM_HELPTEST; m.gpht_GInfo = &c.gi; m.gpht_Mouse.X = at[0]; m.gpht_Mouse.Y = at[1]; v = coerce((Class *)g->MutualExclude, g, &m); if (v == GMR_NOHELPHIT) what = w; else if (v & GMR_HELPCODE) code = v; } } } }
    if (in->helpw == a && in->help == what && in->helpcode == code) return; in->helpw = a; in->help = what; in->helpcode = code; i_post(ib, a, IDCMP_GADGETHELP, code, what);
}
static void poll(struct IntBase *ib, struct inp *in)
{
    struct Window *w; if (in->zip && i_back(in)) { w = in->zip; in->zip = NULL; in->ver = NULL; i_ZipWindow(WIN(w), ib); } if (in->state == VERIFY) { UWORD q = in->qual; in->qual = 0; i_menupoll(ib); in->qual = q; }
    if (in->state == REQWAIT && i_back(in)) asked(ib, in); if (in->late && !i_twice(ib)) { w = in->late; in->late = NULL; i_post(ib, w, IDCMP_MENUPICK, MENUNULL, NULL); }
    if (in->want && in->state == IDLE) { w = in->want; in->want = NULL; if (w != ib->pub.ActiveWindow) i_activate(ib, w); }
}
/* a program has not answered a verify message for three seconds: what it was asked about is given up, so that one that hangs does not hold up the mouse */
static void expired(struct IntBase *ib, struct inp *in)
{
    struct Window *w = in->zip ? in->zip : in->w; if (in->state != VERIFY && (!in->ver || i_back(in))) { in->waited = 0; return; } if (++in->waited < ib->set.ctl.patience) return; in->waited = 0; if (in->state == VERIFY) { i_menuexpired(ib); return; }
    if (in->state == REQWAIT) { asked(ib, in); return; } in->ver = NULL; in->zip = NULL; if (in->state == SIZE) in->state = IDLE; i_post(ib, w, IDCMP_NEWSIZE, 0, w);
}
static void timer(struct IntBase *ib, struct InputEvent *e)
{
    struct inp *in = ib->in; struct Window *w = ib->pub.ActiveWindow; WORD i; LONG term = 0; ULONG v; UWORD q; for (i = 0; i < 5; i++) i_tick(ib); expired(ib, in);
    if (in->state == GADGET && KIND(in->g) == GTYP_CUSTOMGADGET && (v = call(ib, in->w, in->r, in->g, GM_HANDLEINPUT, e, &term))) over(ib, v, term);
    if (w && !(in->state == MENU || in->state == VERIFY || in->state == REQWAIT)) { if (w->Flags & WFLG_WINDOWTICKED && !i_count(w, IDCMP_INTUITICKS, 0)) w->Flags &= ~WFLG_WINDOWTICKED; if (w->IDCMPFlags & IDCMP_INTUITICKS && !(w->Flags & WFLG_WINDOWTICKED)) { q = in->qual; in->qual = e->ie_Qualifier; if (i_post(ib, w, IDCMP_INTUITICKS, 0, w)) w->Flags |= WFLG_WINDOWTICKED; in->qual = q; } }
    if (++in->ticks >= 5) { in->ticks = 0; if (in->state == IDLE) help(ib, in); }
}

/* the handler: what it returns goes on to the ones below, the console's among them */
struct InputEvent *i_input(register struct InputEvent *list R(a0), IB)
{
    struct inp *in; struct InputEvent *e, *next, *first = NULL, **link = &first; BOOL used; UWORD q = 0; if (!ib->in) return list; LOCK; in = ib->in;
    for (e = list; e; e = next) {
        next = e->ie_NextEvent; used = FALSE; ib->pub.Seconds = e->ie_TimeStamp.tv_secs; ib->pub.Micros = e->ie_TimeStamp.tv_micro; if (e->ie_Class != IECLASS_TIMER) in->qual = e->ie_Qualifier; else { q = in->qual; in->qual = 0; } poll(ib, in); if (e->ie_Class == IECLASS_TIMER) in->qual = q;
        switch (e->ie_Class) {
        case IECLASS_RAWMOUSE: { LONG dx = e->ie_X, dy = e->ie_Y; UWORD code = e->ie_Code; if (code != IECODE_NOBUTTON) used = button(ib, e); else used = TRUE; move(ib, e, ib->pub.MouseX + dx, ib->pub.MouseY + dy, dx, dy); break; }
        case IECLASS_POINTERPOS: move(ib, e, e->ie_X, e->ie_Y, e->ie_X - ib->pub.MouseX, e->ie_Y - ib->pub.MouseY); used = TRUE; break;
        case IECLASS_NEWPOINTERPOS: used = TRUE; if (e->ie_SubClass == IESUBCLASS_PIXEL && e->ie_EventAddress) { struct IEPointerPixel *p = e->ie_EventAddress; WORD xs, ys; LONG x, y; if (!p->iepp_Screen) break; i_scale(p->iepp_Screen, &xs, &ys); x = up(p->iepp_Position.X + p->iepp_Screen->LeftEdge, xs); y = up(p->iepp_Position.Y + p->iepp_Screen->TopEdge, ys); if (e->ie_Qualifier & IEQUALIFIER_RELATIVEMOUSE) { x += ib->pub.MouseX - up(p->iepp_Screen->LeftEdge, xs); y += ib->pub.MouseY - up(p->iepp_Screen->TopEdge, ys); } move(ib, e, x, y, x - ib->pub.MouseX, y - ib->pub.MouseY); { UWORD c = e->ie_Code & ~IECODE_UP_PREFIX; if (c >= IECODE_LBUTTON && c <= IECODE_MBUTTON) button(ib, e); } } else used = FALSE; break;
        case IECLASS_RAWKEY: used = key(ib, e); break;
        case IECLASS_TIMER: timer(ib, e); used = TRUE; break;      /* 3.1 keeps them all (tests/below.c) */
        case IECLASS_DISKREMOVED: case IECLASS_DISKINSERTED: {  /* from the file system, for every window that asked */
            struct Screen *s; struct Window *w; ULONG c = e->ie_Class == IECLASS_DISKREMOVED ? IDCMP_DISKREMOVED : IDCMP_DISKINSERTED; e->ie_Qualifier |= IEQUALIFIER_MULTIBROADCAST;
            for (s = ib->pub.FirstScreen; s; s = s->NextScreen) for (w = s->FirstWindow; w; w = w->NextWindow) if (w->IDCMPFlags & c) i_post(ib, w, c, 0, NULL);
            break; }
        }
        poll(ib, in); while (in->got != in->put) { struct InputEvent *o = in->echo; o += (LONG)in->got; *link = o; link = &o->ie_NextEvent; if (++in->got == ECHOS) in->got = 0; } if (!used) { *link = e; link = &e->ie_NextEvent; }
    }
    *link = NULL; UNLOCK; return first;
}
