/* SPDX-License-Identifier: MPL-2.0 */
/* gadtools.library: messages. What intuition reports of the parts of a gadget becomes what the program knows: its own gadget, with the level, the line or the number as code.
   A message that stays as it is goes through itself; one that changes is a copy with a pointer to the original. */
#include "gadtools.h"
struct copy { struct ExtIntuiMessage m; struct IntuiMessage *was; };

static struct IntuiMessage *changed(G, struct IntuiMessage *m, ULONG class, UWORD code, Gad *g)
{
    struct copy *c; if (m->Class == class) { c = NULL; if (m->IAddress == g && m->Code == code) return m; } if (!(c = AllocMem(sizeof(*c), MEMF_CLEAR))) return m; *(struct IntuiMessage *)&c->m = *m; if (m->ExecMessage.mn_Length >= sizeof(struct ExtIntuiMessage)) c->m.eim_TabletData = ((struct ExtIntuiMessage *)m)->eim_TabletData;
    c->was = m; c->m.eim_IntuiMessage.ExecMessage.mn_ReplyPort = (struct MsgPort *)gb; c->m.eim_IntuiMessage.Class = class; c->m.eim_IntuiMessage.Code = code; c->m.eim_IntuiMessage.IAddress = g; return &c->m.eim_IntuiMessage;
}
/* the knob has moved, or an arrow is pressed: TRUE if there is a new value */
static BOOL follow(G, struct gt *t, struct Window *w, struct Requester *r)
{
    LONG v = t_fromprop(gb, t); if (t->p.kind == LISTVIEW_KIND) { if (v == t->u.l.top || t->u.l.list == (struct List *)-1) return FALSE; t_scroll(gb, t, w, r, v); return TRUE; } if (t->p.kind == SCROLLER_KIND) { if (v == t->u.c.top) return FALSE; t->u.c.top = v; return TRUE; }
    if (v == t->u.s.level) return FALSE; t->u.s.level = v; t_level(gb, t->p.main, t, r && r->ReqLayer ? r->ReqLayer->rp : w->RPort, TRUE); return TRUE;
}
static BOOL step(G, struct gt *t, struct Window *w, struct Requester *r, int d)
{
    BOOL list = t->p.kind == LISTVIEW_KIND; LONG top = list ? t->u.l.top : t->u.c.top, max = list ? t->u.l.total - t->u.l.lines : (LONG)t->u.c.total - t->u.c.visible, was = top; if (list && t->u.l.list == (struct List *)-1) return FALSE; if (max < 0) max = 0; top += d; if (top > max) top = max; if (top < 0) top = 0; if (top == was) return FALSE; if (list) t_scroll(gb, t, w, r, top); else t->u.c.top = top; t_prop(gb, t, w, r); return TRUE;
}
static UWORD value(struct gt *t) { return t->p.kind == SLIDER_KIND ? t->u.s.level : t->p.kind == SCROLLER_KIND ? t->u.c.top : t->u.l.sel; }
/* the line under the mouse; above and below the list it is the first and the last one, and with `move` the list goes on */
static void point(G, struct gt *t, struct Window *w, struct Requester *r, BOOL move)
{
    WORD my = w->MouseY, y; LONG n, last = t->u.l.total - 1; if (t->u.l.only || !t->u.l.list || t->u.l.list == (struct List *)-1 || last < 0) return; if (r && r->ReqLayer) my -= r->TopEdge; y = my - t->rows->TopEdge; if (move) { if (y < 0) step(gb, t, w, r, -1); else if (y >= t->rows->Height) step(gb, t, w, r, 1); }
    n = y < 0 ? 0 : y / t->u.l.high; if (n >= t->u.l.lines) n = t->u.l.lines - 1; n += t->u.l.top; if (n > last) n = last; t->u.l.hit = TRUE; t_choose(gb, t, w, r, n);
}

struct IntuiMessage *t_FilterIMsg(register struct IntuiMessage *m R(a1), BASE)
{
    struct Window *w; Gad *g; struct part *p; struct gt *t; struct Requester *r; ULONG c; if (!m) return NULL; c = m->Class; w = m->IDCMPWindow;
    if (c & (IDCMP_GADGETDOWN | IDCMP_GADGETUP)) { g = m->IAddress; if (!g || !OURS(g)) return m; } else if (c & (IDCMP_MOUSEMOVE | IDCMP_INTUITICKS | IDCMP_MOUSEBUTTONS)) { g = (Gad *)gb->held; if (!g || gb->win != w) return m; } else return m;
    p = PART(gb, g); if (!p->main) return m; t = MAINOF(gb, g); r = t_req(w, (struct Gadget *)g); g = p->main;
    switch (c) {
    case IDCMP_GADGETDOWN:
        if (p->kind == PALETTE_KIND) return NULL; if (p->part == MAIN) return m; if (p->part == CHOICE) { if (p->n == t->u.y.active) return NULL; t_mx(gb, t, w, r, p->n); return changed(gb, m, c, p->n, g); } gb->win = w; gb->held = m->IAddress; gb->wait = 3;
        if (p->part == ROWS) { t->u.l.hit = FALSE; point(gb, t, w, r, FALSE); return NULL; }
        { BOOL new = p->part == PROP ? follow(gb, t, w, r) : step(gb, t, w, r, p->part == LESS ? -1 : 1); if (p->kind == LISTVIEW_KIND) return NULL; if (t->imm && p->part == PROP) return changed(gb, m, c, value(t), g); return new ? changed(gb, m, IDCMP_MOUSEMOVE, value(t), g) : NULL; }
    case IDCMP_GADGETUP:
        if (gb->held == m->IAddress) gb->held = NULL;
        if (p->part == MAIN) { if (p->kind == CHECKBOX_KIND) return changed(gb, m, c, (g->Flags & GFLG_SELECTED) != 0, g); if (p->kind == CYCLE_KIND) { int n = t->u.y.active; if (m->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) n = n ? n - 1 : t->u.y.count - 1; else if (++n >= t->u.y.count) n = 0; t->u.y.active = n; t_redraw(gb, g, w, r); return changed(gb, m, c, n, g); } return m; }
        if (p->part == ROWS) { LONG n; if (!t->u.l.hit || t->u.l.sel < 0) return NULL; n = t->u.l.sel; if (!t->u.l.show) t_choose(gb, t, w, r, -1); return changed(gb, m, c, n, g); }
        { BOOL new = p->part == PROP && follow(gb, t, w, r); if (p->kind == SLIDER_KIND) t_prop(gb, t, w, r); if (p->kind == LISTVIEW_KIND) return NULL; if (t->rel) return changed(gb, m, c, value(t), g); return new ? changed(gb, m, IDCMP_MOUSEMOVE, value(t), g) : NULL; }
    case IDCMP_MOUSEMOVE: if (p->part == PROP) { BOOL new = follow(gb, t, w, r); return new && p->kind != LISTVIEW_KIND ? changed(gb, m, c, value(t), g) : NULL; } if (p->part == ROWS) point(gb, t, w, r, FALSE); return NULL;
    case IDCMP_INTUITICKS: if (gb->wait) { gb->wait--; return m; } if (p->part == ROWS) point(gb, t, w, r, TRUE); else if (p->part != PROP && gb->held->Flags & GFLG_SELECTED && step(gb, t, w, r, p->part == LESS ? -1 : 1) && p->kind != LISTVIEW_KIND) return changed(gb, m, IDCMP_MOUSEMOVE, value(t), g); return m;
    default: if (m->Code != SELECTUP) return m; gb->held = NULL; if (p->part == ROWS && t->u.l.hit && t->u.l.sel >= 0) { LONG n = t->u.l.sel; if (!t->u.l.show) t_choose(gb, t, w, r, -1); return changed(gb, m, IDCMP_GADGETUP, n, g); } return m;
    }
}
struct IntuiMessage *t_PostFilterIMsg(register struct IntuiMessage *m R(a1), BASE) { struct IntuiMessage *was; if (!m || m->ExecMessage.mn_ReplyPort != (struct MsgPort *)gb) return m; was = ((struct copy *)m)->was; FreeMem(m, sizeof(struct copy)); return was; }
struct IntuiMessage *t_GetIMsg(register struct MsgPort *p R(a0), BASE) { struct IntuiMessage *m, *f; while ((m = (struct IntuiMessage *)GetMsg(p))) { if ((f = t_FilterIMsg(m, gb))) return f; ReplyMsg(&m->ExecMessage); } return NULL; }
void t_ReplyIMsg(register struct IntuiMessage *m R(a1), BASE) { if (m) ReplyMsg(&t_PostFilterIMsg(m, gb)->ExecMessage); }
void t_BeginRefresh(register struct Window *w R(a0), BASE) { if (!w) return; BeginRefresh(w); t_drawall(gb, w, NULL); }
void t_EndRefresh(register struct Window *w R(a0), register LONG all R(d0), BASE) { if (w) EndRefresh(w, all); }
