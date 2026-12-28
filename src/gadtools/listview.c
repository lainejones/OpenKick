/* SPDX-License-Identifier: MPL-2.0 */
/* gadtools.library: the lines of a list view, and the palette with its class */
#include "gadtools.h"
extern ULONG t_hook(struct Hook *h, APTR object, APTR message);

static BOOL usable(const struct gt *t) { return t->u.l.list && t->u.l.list != (struct List *)-1; }
LONG t_count(struct gt *t) { struct Node *n; LONG c = 0; if (usable(t)) for (n = t->u.l.list->lh_Head; n->ln_Succ; n = n->ln_Succ) c++; return c; }
static struct Node *find(struct gt *t, LONG i) { struct Node *n; if (!usable(t) || i < 0) return NULL; for (n = t->u.l.list->lh_Head; n->ln_Succ; n = n->ln_Succ) if (!i--) return n; return NULL; }

/* n lines from line `from` on. While a program has taken the list away nothing is drawn */
void t_rows(G, struct gt *t, struct RastPort *to, int from, int n)
{
    struct RastPort rp; Gad *g = t->rows; const UWORD *pens = t->vi->pens; int h = t->u.l.high, x = g->LeftEdge, w = g->Width, y = g->TopEdge + from * h, i = from; struct Node *q; BOOL off = (g->Flags & GFLG_DISABLED) != 0; if (n <= 0 || t->u.l.list == (struct List *)-1) return;
    rp = *to; rp.Mask = t->u.l.mask; SetAfPt(&rp, NULL, 0); SetFont(&rp, t->font); SetSoftStyle(&rp, t->style, 0xff); q = find(t, t->u.l.top + from);
    for (; q && q->ln_Succ && n > 0; q = q->ln_Succ, i++, n--, y += h) {
        BOOL sel = !t->u.l.only && t->u.l.top + i == t->u.l.sel; ULONG done = LVCB_UNKNOWN; SetDrMd(&rp, JAM1);
        if (t->u.l.hook) { struct LVDrawMsg m; struct RastPort k = rp; m.lvdm_MethodID = LV_DRAW; m.lvdm_RastPort = &k; m.lvdm_DrawInfo = t->vi->di; m.lvdm_Bounds.MinX = x; m.lvdm_Bounds.MinY = y; m.lvdm_Bounds.MaxX = x + w - 1; m.lvdm_Bounds.MaxY = y + h - 1; m.lvdm_State = sel ? off ? LVR_SELECTEDDISABLED : LVR_SELECTED : off ? LVR_NORMALDISABLED : LVR_NORMAL; done = t_hook(t->u.l.hook, q, &m); }
        if (done != LVCB_OK) { const char *s = q->ln_Name; int c; t_box(gb, &rp, x, y, x + w - 1, y + h - 1, pens[sel ? FILLPEN : BACKGROUNDPEN]); c = t_fit(gb, &rp, s, t_len(s), w - 4, FALSE); if (c > 0) { SetAPen(&rp, pens[sel ? FILLTEXTPEN : TEXTPEN]); Move(&rp, x + 2, y + ((h - t->font->tf_YSize) >> 1) + t->font->tf_Baseline); Text(&rp, s, c); } if (off) t_ghost(gb, &rp, pens[BLOCKPEN], x, y, w, h); }
    }
    if (n > 0) { SetDrMd(&rp, JAM1); t_box(gb, &rp, x, y, x + w - 1, y + n * h - 1, pens[BACKGROUNDPEN]); if (off) t_ghost(gb, &rp, pens[BLOCKPEN], x, y, w, n * h); }
}
/* another first line. What stays on the screen is moved */
void t_scroll(G, struct gt *t, struct Window *w, struct Requester *r, LONG top)
{
    LONG d = top - t->u.l.top, n = t->u.l.lines, a = d < 0 ? -d : d; Gad *g = t->rows; struct RastPort *rp, k; if (!d) return; t->u.l.top = top; if (!w) return; rp = r && r->ReqLayer ? r->ReqLayer->rp : w->RPort; if (t->u.l.list == (struct List *)-1) return;
    if (a >= n || !rp->Layer || rp->Layer->ClipRect && rp->Layer->ClipRect->Next || g->Flags & GFLG_DISABLED) { t_rows(gb, t, rp, 0, n); return; }
    k = *rp; k.Mask = t->u.l.mask; SetBPen(&k, t->vi->pens[BACKGROUNDPEN]); ScrollRaster(&k, 0, d * t->u.l.high, g->LeftEdge, g->TopEdge, g->LeftEdge + g->Width - 1, g->TopEdge + g->Height - 1); t_rows(gb, t, rp, d > 0 ? n - a : 0, a);
}
/* line n of the list is the chosen one now */
void t_choose(G, struct gt *t, struct Window *w, struct Requester *r, LONG n)
{
    LONG old = t->u.l.sel; struct Node *q; int i; if (n == old && w) return; t->u.l.sel = n;
    if (w) { struct RastPort *rp = r && r->ReqLayer ? r->ReqLayer->rp : w->RPort; for (i = 0; i < 2; i++) { LONG l = (i ? n : old) - t->u.l.top; if (l >= 0 && l < t->u.l.lines) t_rows(gb, t, rp, l, 1); } }
    if (t->u.l.show && t->u.l.str) { q = find(t, n); t_SetGadgetAttrsA(t->u.l.str, w, r, T(GTST_String, (ULONG)(q && q->ln_Name ? q->ln_Name : "")), gb); }
}

/* ---- palette ---- */
/* of all the ways to share n colours out evenly the one whose fields are nearest to a square on the display */
static BOOL fits(int w, int h, int n, int c, int least, int *p, int *q) { int r = (n + c - 1) / c; *p = (w - 5) / c; *q = (h - 3) / r; return *p >= least && *q > 1; }
BOOL t_palmake(struct mk *k)
{
    struct GB *gb = k->gb; struct gt *t = k->m; LONG v; int n = 2, c, best = 0, p, q, bp, bq, least; LONG x, y, d, off = 0; if (t_tag(gb, GTPA_Depth, k->tags, &v)) n = 1 << (v < 1 ? 1 : v > 8 ? 8 : v); if (t_tag(gb, GTPA_NumColors, k->tags, &v)) n = v; if (n - 1 & ~255) return FALSE;
    t->u.p.n = n; t->u.p.color = 1; t->u.p.mark = GetTagData(GTPA_IndicatorWidth, 0, k->tags) || GetTagData(GTPA_IndicatorHeight, 0, k->tags); x = t->vi->di->dri_Resolution.X; y = t->vi->di->dri_Resolution.Y; if (x < 1) x = y = 1;
    for (least = 7; least > 3 && !best; least -= 3) for (c = 1; c <= n; c++) { if (n % c || !fits(k->w, k->h, n, c, least, &p, &q)) continue; d = (LONG)(p - 3) * 256 / (q - 1) - 256 * y / x; if (d < 0) d = -d; if (!best || d < off) best = c, off = d; }
    if (!best) for (c = n; c && !best; c--) if (fits(k->w, k->h, n, c, 4, &p, &q)) best = c; if (!best) for (best = n; best > 1 && (k->w - 5) / best < 2; best--); 
    t->u.p.cols = best; t->u.p.rows = (n + best - 1) / best; bp = (k->w - 5) / best; bq = (k->h - 3) / t->u.p.rows; if (bp < 1) bp = 1; if (bq < 1) bq = 1; t->u.p.cw = bp; t->u.p.ch = bq; t->p.main->Width = best * bp + 5; t->p.main->Height = t->u.p.rows * bq + 3; return TRUE;
}
static int pen(struct gt *t, int i) { i += t->u.p.off; return t->u.p.table ? t->u.p.table[i] : i; }
static void field(G, Gad *g, struct gt *t, struct RastPort *rp, int i, BOOL mark)
{
    int w = t->u.p.cw - 3, h = t->u.p.ch - 1, x = g->LeftEdge + 4 + i % t->u.p.cols * t->u.p.cw, y = g->TopEdge + 2 + i / t->u.p.cols * t->u.p.ch; t_box(gb, rp, x - 2, y - 1, x + w + 1, y + h, t->vi->pens[BACKGROUNDPEN]);
    if (mark) { t_bevel(gb, rp, t->vi->pens, BBFT_BUTTON, TRUE, x - 2, y - 1, w + 4, h + 2); x++; y++; w -= 2; h -= 2; } t_box(gb, rp, x, y, x + w - 1, y + h - 1, pen(t, i));
}
static void palette(G, Gad *g, struct gt *t, struct RastPort *to, int old)                /* old: only this colour and the new one; -1: all */
{
    struct RastPort rp = *to; int i, m; SetAfPt(&rp, NULL, 0); SetDrMd(&rp, JAM1); rp.Mask = 0xff; if (old < 0) { t_box(gb, &rp, g->LeftEdge + 2, g->TopEdge + 1, g->LeftEdge + g->Width - 3, g->TopEdge + g->Height - 2, t->vi->pens[BACKGROUNDPEN]); t_bevel(gb, &rp, t->vi->pens, BBFT_BUTTON, FALSE, g->LeftEdge, g->TopEdge, g->Width, g->Height); }
    for (m = 0; m < 2; m++) for (i = 0; i < t->u.p.n; i++) { BOOL now = t->u.p.mark && pen(t, i) == t->u.p.color; if (now == m && (old < 0 || now || t->u.p.mark && pen(t, i) == old)) field(gb, g, t, &rp, i, now); } if (old < 0 && g->Flags & GFLG_DISABLED) t_ghost(gb, &rp, t->vi->pens[BLOCKPEN], g->LeftEdge, g->TopEdge, g->Width, g->Height);
}
DISPATCHER(t_pal)
{
    struct GB *gb = (struct GB *)cl->cl_UserData; struct gt *t = INST_DATA(cl, o); Gad *g = (Gad *)o; struct gpInput *in = (struct gpInput *)m; struct RastPort *rp; ULONG res = GMR_MEACTIVE; UBYTE old;
    switch (m[0]) {
    case GM_HITTEST: return GMR_GADGETHIT; case GM_GOINACTIVE: return 0;
    case GM_RENDER: { struct gpRender *q = (struct gpRender *)m; if (g->GadgetText && q->gpr_Redraw == GREDRAW_REDRAW) PrintIText(q->gpr_RPort, (struct IntuiText *)g->GadgetText, g->LeftEdge, g->TopEdge); palette(gb, g, t, q->gpr_RPort, -1); return 0; }
    case GM_GOACTIVE: if (g->Flags & GFLG_DISABLED || !in->gpi_IEvent) return GMR_NOREUSE; t->u.p.was = t->u.p.color; /* fall through */
    case GM_HANDLEINPUT: { int c = (in->gpi_Mouse.X - 3) / t->u.p.cw, r = (in->gpi_Mouse.Y - 1) / t->u.p.ch, i; struct InputEvent *e = in->gpi_IEvent; if (in->gpi_Mouse.X < 3 || c < 0) c = 0; if (in->gpi_Mouse.Y < 1 || r < 0) r = 0; if (c >= t->u.p.cols) c = t->u.p.cols - 1; if (r >= t->u.p.rows) r = t->u.p.rows - 1; i = r * t->u.p.cols + c; if (i >= t->u.p.n) i = t->u.p.n - 1; old = t->u.p.color; t->u.p.color = pen(t, i);
        if (e && e->ie_Class == IECLASS_RAWMOUSE && e->ie_Code == IECODE_RBUTTON) { t->u.p.color = t->u.p.was; res = GMR_NOREUSE; } else if (m[0] == GM_HANDLEINPUT && e && e->ie_Class == IECLASS_RAWMOUSE && e->ie_Code == (IECODE_LBUTTON | IECODE_UP_PREFIX)) { *in->gpi_Termination = t->u.p.color; res = GMR_NOREUSE | GMR_VERIFY; }
        if (old != t->u.p.color && t->u.p.mark && (rp = ObtainGIRPort(in->gpi_GInfo))) { palette(gb, g, t, rp, old); ReleaseGIRPort(rp); } return res; }
    } return super(cl, o, m);
}
