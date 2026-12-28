/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: menus. While one is open the task of input.device has the lock and the screen's layers, so nothing changes under it. What a box covers is kept in a bitmap */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"
#define HELD (HIGHITEM | ISDRAWN | MENUTOGGLED)         /* these stay after a selection, until the next one */
#define NEWLOOK(in) ((in)->mw->Flags & WFLG_NEWLOOKMENUS)

/* ---- the calls ---- */
struct MenuItem *i_ItemAddress(register struct Menu *m R(a0), register ULONG num R(d0), IB)
{
    struct MenuItem *i, *s; WORD a = MENUNUM(num), b = ITEMNUM(num), c = SUBNUM(num); if ((UWORD)num == MENUNULL) return NULL; for (; m && a; a--) m = m->NextMenu; if (!m) return NULL; for (i = m->FirstItem; i && b; b--) i = i->NextItem; if (!i || !i->SubItem || c == NOSUB) return i; for (s = i->SubItem; s && c; c--) s = s->NextItem; return s ? s : i;
}
LONG i_ResetMenuStrip(register struct Window *w R(a0), register struct Menu *m R(a1), IB) { LOCK; w->MenuStrip = m; UNLOCK; return TRUE; }
/* the box round the items, from the menu's corner: worked out once for a menu, in SetMenuStrip, and kept in the fields that have odd names */
static void extent(const struct MenuItem *i, WORD *l, WORD *t, WORD *r, WORD *u)
{
    *l = *t = 0x7fff; *r = *u = -0x7fff; for (; i; i = i->NextItem) { if (i->LeftEdge < *l) *l = i->LeftEdge; if (i->TopEdge < *t) *t = i->TopEdge; if (i->LeftEdge + i->Width > *r) *r = i->LeftEdge + i->Width; if (i->TopEdge + i->Height > *u) *u = i->TopEdge + i->Height; }
}
LONG i_SetMenuStrip(register struct Window *w R(a0), register struct Menu *m R(a1), IB) { struct Menu *k; for (k = m; k; k = k->NextMenu) if (k->FirstItem) extent(k->FirstItem, &k->JazzX, &k->JazzY, &k->BeatX, &k->BeatY); return i_ResetMenuStrip(w, m, ib); }
void i_ClearMenuStrip(register struct Window *w R(a0), IB) { i_ResetMenuStrip(w, NULL, ib); }
static void enable(struct IntBase *ib, struct Window *w, UWORD num, BOOL on)
{
    struct Menu *m; struct MenuItem *i; WORD a = MENUNUM(num); LOCK; if (ITEMNUM(num) == NOITEM) { for (m = w->MenuStrip; m && a; a--) m = m->NextMenu; if (m) { if (on) m->Flags |= MENUENABLED; else m->Flags &= ~MENUENABLED; } }
    else if ((i = i_ItemAddress(w->MenuStrip, num, ib))) { if (on) i->Flags |= ITEMENABLED; else i->Flags &= ~ITEMENABLED; } UNLOCK;
}
void i_OnMenu(register struct Window *w R(a0), register ULONG num R(d0), IB) { enable(ib, w, num, TRUE); }
void i_OffMenu(register struct Window *w R(a0), register ULONG num R(d0), IB) { enable(ib, w, num, FALSE); }

/* ---- boxes ---- */
static BOOL opened(struct IntBase *ib, struct inp *in, WORD n, LONG x, LONG y, LONG w, LONG h)
{
    struct box *b = &in->box[n]; struct BitMap *bm = in->s->RastPort.BitMap; if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > in->s->Width) w = in->s->Width - x; if (y + h > in->s->Height) h = in->s->Height - y; if (w <= 0 || h <= 0) return FALSE;
    if (!(b->under = AllocBitMap(w, h, GetBitMapAttr(bm, BMA_DEPTH), GetBitMapAttr(bm, BMA_FLAGS) & BMF_INTERLEAVED, bm))) return FALSE; if (!(b->l = CreateUpfrontHookLayer(in->li, bm, x, y, x + w - 1, y + h - 1, LAYERSIMPLE, LAYERS_NOBACKFILL, NULL))) { FreeBitMap(b->under); b->under = NULL; return FALSE; }
    b->b.Left = x; b->b.Top = y; b->b.Width = w; b->b.Height = h; BltBitMap(bm, x, y, b->under, 0, 0, w, h, 0xc0, 0xff, NULL); SetFont(b->l->rp, SCR(in->s)->di.dri_Font); return TRUE;
}
static void closed(struct IntBase *ib, struct inp *in, WORD n) { struct box *b = &in->box[n]; if (!b->under) return; DeleteLayer(0, b->l); BltBitMap(b->under, 0, 0, in->s->RastPort.BitMap, b->b.Left, b->b.Top, b->b.Width, b->b.Height, 0xc0, 0xff, NULL); WaitBlit(); FreeBitMap(b->under); b->under = NULL; b->l = NULL; }
/* x and y count from the screen's corner */
static void fill(struct IntBase *ib, struct box *b, LONG x, LONG y, LONG x2, LONG y2, UBYTE pen) { if (x2 < x || y2 < y) return; SetAPen(b->l->rp, pen); RectFill(b->l->rp, x - b->b.Left, y - b->b.Top, x2 - b->b.Left, y2 - b->b.Top); }
static void dots(struct IntBase *ib, struct inp *in, struct box *b, const struct IBox *q) { UWORD grey[2]; WORD i, l = b->b.Left & 3; struct RastPort *rp = b->l->rp; for (i = 0; i < 2; i++) { UWORD p = (i + b->b.Top) & 1 ? 0x4444 : 0x1111; grey[i] = p << l | p >> (16 - l); }      /* the dots lie as on the screen, not as in the box */ SetDrMd(rp, JAM1); SetAfPt(rp, grey, 1); fill(ib, b, q->Left, q->Top, q->Left + q->Width - 1, q->Top + q->Height - 1, in->bpen); SetAfPt(rp, NULL, 0); }

/* ---- the bar ---- */
static void title(struct IntBase *ib, struct inp *in, struct Menu *m, BOOL on, BOOL first)
{
    struct Screen *s = in->s; struct box *b = &in->box[0]; struct RastPort *rp = b->l->rp; const char *t = (const char *)m->MenuName, *e = t; struct IBox q; q.Left = m->LeftEdge + 1; q.Top = 0; q.Width = m->Width; q.Height = s->BarHeight - 1; if (q.Width <= 0) return;
    if (!NEWLOOK(in) && !first) { SetDrMd(rp, COMPLEMENT); fill(ib, b, q.Left, q.Top, q.Left + q.Width - 1, q.Top + q.Height - 1, 1); SetDrMd(rp, JAM1); return; }
    SetDrMd(rp, JAM1); if (!first) fill(ib, b, q.Left, q.Top, q.Left + q.Width - 1, q.Top + q.Height - 1, on ? in->mpen : in->bpen); if (t) { while (*e) e++; SetAPen(rp, on ? in->bpen : in->mpen); Move(rp, m->LeftEdge + s->BarHBorder, s->BarVBorder + rp->TxBaseline); if (e > t) Text(rp, (STRPTR)t, e - t); } if (!(m->Flags & MENUENABLED)) dots(ib, in, b, &q);
}

/* ---- items ---- */
static void place(struct inp *in, const struct MenuItem *i, const struct MenuItem *of, struct IBox *b)     /* of: the item that i is a sub-item of */
{
    struct Screen *s = in->s; b->Left = in->menu->LeftEdge + s->BarHBorder + i->LeftEdge; b->Top = s->BarHeight - 1 + s->MenuVBorder + i->TopEdge; b->Width = i->Width; b->Height = i->Height; if (of) { b->Left += of->LeftEdge; b->Top += of->TopEdge; }
}
static WORD wide(struct IntBase *ib, struct RastPort *rp, UBYTE c) { return TextLength(rp, (STRPTR)&c, 1); }
static void content(struct IntBase *ib, struct inp *in, WORD n, struct MenuItem *i, const struct IBox *b, BOOL on, BOOL clear)
{
    struct box *x = &in->box[n]; struct RastPort *rp = x->l->rp; WORD ox = x->b.Left, oy = x->b.Top; UWORD k = i->Flags & HIGHFLAGS; APTR what = on && k == HIGHIMAGE ? i->SelectFill : i->ItemFill;
    SetDrMd(rp, JAM1); if (clear) fill(ib, x, b->Left, b->Top, b->Left + b->Width - 1, b->Top + b->Height - 1, in->bpen);
    if (what) { if (!(i->Flags & ITEMTEXT)) i_DrawImage(rp, what, b->Left - ox, b->Top - oy, ib); else { struct RastPort r = *rp; i_PrintIText(&r, what, b->Left - ox, b->Top - oy, ib); } }
    if (i->Flags & CHECKIT && i->Flags & CHECKED && in->mw->CheckMark) i_DrawImage(rp, in->mw->CheckMark, b->Left - ox, b->Top + 1 - oy, ib);
    if (i->Flags & COMMSEQ) { struct Image *key = WIN(in->mw)->key; WORD at = b->Left + b->Width - 2 - wide(ib, rp, i->Command) - ox; if (key) i_DrawImage(rp, key, at - 2 - key->Width, b->Top + 1 - oy, ib); SetAPen(rp, in->mpen); SetDrMd(rp, JAM1); Move(rp, at, b->Top + 1 - oy + rp->TxBaseline); Text(rp, (STRPTR)&i->Command, 1); }
    if (!(i->Flags & ITEMENABLED) || !(in->menu->Flags & MENUENABLED)) dots(ib, in, x, b);
}
/* which box it is in, and the box of the item */
static WORD boxof(struct inp *in, const struct MenuItem *i, struct IBox *b) { const struct MenuItem *k; if (in->item && in->box[2].under) for (k = in->item->SubItem; k; k = k->NextItem) if (k == i) { place(in, i, in->item, b); return 2; } place(in, i, NULL, b); return 1; }
static void light(struct IntBase *ib, struct inp *in, struct MenuItem *i, BOOL on)
{
    struct IBox b; WORD n = boxof(in, i, &b), x, y, x2, y2; struct box *q = &in->box[n]; struct RastPort *rp; UWORD k = i->Flags & HIGHFLAGS; if (!q->under || !(i->Flags & ITEMENABLED) || !(in->menu->Flags & MENUENABLED)) return; rp = q->l->rp; x = b.Left; y = b.Top; x2 = x + b.Width - 1; y2 = y + b.Height - 1; i->Flags ^= HIGHITEM;
    if (k == HIGHNONE) return; if (k == HIGHIMAGE) { content(ib, in, n, i, &b, on, TRUE); return; } SetDrMd(rp, COMPLEMENT); if (NEWLOOK(in)) rp->Mask = in->mpen ^ in->bpen;    /* the new look changes one pen into the other, the old one every plane */
    if (k == HIGHCOMP) fill(ib, q, x, y, x2, y2, 1); else { fill(ib, q, x - 4, y - 2, x2 + 4, y - 1, 1); fill(ib, q, x - 4, y, x - 1, y2, 1); fill(ib, q, x2 + 1, y, x2 + 4, y2, 1); fill(ib, q, x - 4, y2 + 1, x2 + 4, y2 + 2, 1); } rp->Mask = 0xff; SetDrMd(rp, JAM1);
}
static BOOL items(struct IntBase *ib, struct inp *in, WORD n, struct MenuItem *list, const struct MenuItem *of)
{
    struct Screen *s = in->s; struct MenuItem *i; struct IBox b; LONG l, t, r, u; WORD el, et, er, eu; struct Menu *m = in->menu; struct box *q = &in->box[n]; if (!list) return FALSE;
    if (n == 1 && m->BeatX > m->JazzX) { el = m->JazzX; et = m->JazzY; er = m->BeatX; eu = m->BeatY; } else extent(list, &el, &et, &er, &eu); place(in, list, of, &b); b.Left -= list->LeftEdge; b.Top -= list->TopEdge; l = b.Left + el; t = b.Top + et; r = b.Left + er; u = b.Top + eu;
    if (n == 1 && t > s->BarHeight - 1 + s->MenuVBorder) t = s->BarHeight - 1 + s->MenuVBorder; l -= s->MenuHBorder; r += s->MenuHBorder - 1; t -= s->MenuVBorder; u += s->MenuVBorder - 1; if (!opened(ib, in, n, l, t, r - l + 1, u - t + 1)) return FALSE;
    SetDrMd(q->l->rp, JAM1); fill(ib, q, l, t, r, u, in->mpen); fill(ib, q, l + 2, t + 1, r - 2, u - 1, in->bpen); for (i = list; i; i = i->NextItem) { place(in, i, of, &b); content(ib, in, n, i, &b, FALSE, FALSE); } return TRUE;
}

/* ---- what the pointer is on ---- */
static void nosub(struct IntBase *ib, struct inp *in) { if (in->sub) { light(ib, in, in->sub, FALSE); in->sub = NULL; } if (in->box[2].under) { closed(ib, in, 2); in->item->Flags &= ~ISDRAWN; } }
static void noitem(struct IntBase *ib, struct inp *in) { nosub(ib, in); if (in->item) { light(ib, in, in->item, FALSE); in->item = NULL; } }
static void nomenu(struct IntBase *ib, struct inp *in) { noitem(ib, in); if (in->menu) { closed(ib, in, 1); title(ib, in, in->menu, FALSE, FALSE); in->menu->Flags &= ~MIDRAWN; in->menu = NULL; } }
static struct MenuItem *on(struct inp *in, struct MenuItem *i, const struct MenuItem *of) { struct IBox b; WORD x = in->s->MouseX, y = in->s->MouseY; for (; i; i = i->NextItem) { place(in, i, of, &b); if (x >= b.Left && y >= b.Top && x < b.Left + b.Width && y < b.Top + b.Height) return i; } return NULL; }
static BOOL within(struct inp *in, WORD n) { const struct box *q = &in->box[n]; WORD x = in->s->MouseX - q->b.Left, y = in->s->MouseY - q->b.Top; return q->under && x >= 0 && y >= 0 && x < q->b.Width && y < q->b.Height; }
static UWORD number(struct inp *in, const struct MenuItem *it, const struct MenuItem *sub, const struct Menu *menu)
{
    const struct Menu *m; const struct MenuItem *i; UWORD a = 0, b = NOITEM, c = NOSUB; for (m = in->strip; m && m != menu; m = m->NextMenu) a++; if (it) for (b = 0, i = menu->FirstItem; i && i != it; i = i->NextItem) b++; if (sub) for (c = 0, i = it->SubItem; i && i != sub; i = i->NextItem) c++; return SHIFTMENU(a) | SHIFTITEM(b) | SHIFTSUB(c);
}
/* the marks of an item that is chosen; list: the ones beside it */
static void marks(struct IntBase *ib, struct inp *in, struct MenuItem *list, struct MenuItem *i, BOOL shown)
{
    struct MenuItem *k; LONG bit; struct IBox b; if (!(i->Flags & CHECKIT)) return; if (i->Flags & CHECKED) { if (!(i->Flags & MENUTOGGLE)) return; i->Flags &= ~CHECKED; } else i->Flags |= CHECKED; i->Flags |= MENUTOGGLED;
    if (i->Flags & CHECKED) for (k = list, bit = 1; k && bit; k = k->NextItem, bit <<= 1) if (i->MutualExclude & bit && k != i && k->Flags & CHECKED) { k->Flags &= ~CHECKED; if (shown) { WORD n = boxof(in, k, &b); content(ib, in, n, k, &b, FALSE, TRUE); } }
    if (shown) { i->Flags &= ~HIGHITEM; { WORD n = boxof(in, i, &b); content(ib, in, n, i, &b, FALSE, TRUE); } light(ib, in, i, TRUE); i->Flags &= ~HIGHITEM; }
}
static void choose(struct IntBase *ib, struct inp *in, BOOL shown)
{
    struct MenuItem *i = in->sub ? in->sub : in->item, *k; UWORD num, n; WORD max = 100; if (!i || !in->sub && i->SubItem || !(i->Flags & ITEMENABLED) || !(in->item->Flags & ITEMENABLED) || !(in->menu->Flags & MENUENABLED)) return;
    num = number(in, in->item, in->sub, in->menu); for (n = in->first; n != MENUNULL && max--; n = k->NextSelect) { if (n == num) return; if (!(k = i_ItemAddress(in->strip, n, ib))) break; }
    if (in->first == MENUNULL) in->first = num; else if ((k = i_ItemAddress(in->strip, in->last, ib))) k->NextSelect = num; in->last = num; i->NextSelect = MENUNULL; marks(ib, in, in->sub ? in->item->SubItem : in->menu->FirstItem, i, shown);
}
void i_menumove(struct IntBase *ib)
{
    struct inp *in = ib->in; struct MenuItem *i; struct Menu *m; WORD x = in->s->MouseX, y = in->s->MouseY; if (!in->shown) return;
    if (within(in, 2)) { i = on(in, in->item->SubItem, in->item); if (i == in->sub) return; if (in->sub) light(ib, in, in->sub, FALSE); if ((in->sub = i)) light(ib, in, i, TRUE); if (i && in->sel) choose(ib, in, TRUE); return; }
    if (within(in, 1)) { i = on(in, in->menu->FirstItem, NULL); if (i == in->item) { if (in->sub) { light(ib, in, in->sub, FALSE); in->sub = NULL; } return; } noitem(ib, in); if (!(in->item = i)) return; light(ib, in, i, TRUE); if (i->SubItem && items(ib, in, 2, i->SubItem, i)) i->Flags |= ISDRAWN; if (in->sel) choose(ib, in, TRUE); return; }
    if (y >= 0 && y < in->s->BarHeight) for (m = in->strip; m; m = m->NextMenu) if (x > m->LeftEdge && x <= m->LeftEdge + m->Width) { if (m == in->menu) break; nomenu(ib, in); in->menu = m; m->Flags |= MIDRAWN; title(ib, in, m, TRUE, FALSE); items(ib, in, 1, m->FirstItem, NULL); return; }
    noitem(ib, in);
}

/* ---- beginning and end ---- */
static void clean(struct Menu *m) { struct MenuItem *i, *s; for (; m; m = m->NextMenu) { m->Flags &= ~MIDRAWN; for (i = m->FirstItem; i; i = i->NextItem) { i->Flags &= ~HELD; for (s = i->SubItem; s; s = s->NextItem) s->Flags &= ~HELD; } } }
static void begin(struct IntBase *ib, struct inp *in)
{
    struct Window *w = in->mw; struct Screen *s = w->WScreen; struct Menu *m; WORD h = s->BarHeight; in->state = MENU; in->s = s; in->strip = w->MenuStrip; in->menu = NULL; in->item = in->sub = NULL; in->first = in->last = MENUNULL; in->shown = in->sel = FALSE; in->mpen = w->DetailPen; in->bpen = w->BlockPen; if (NEWLOOK(in)) { in->mpen = SCR(s)->pens[BARDETAILPEN]; in->bpen = SCR(s)->pens[BARBLOCKPEN]; } w->Flags |= WFLG_MENUSTATE; if (!in->strip) return; clean(in->strip);
    if (!in->li && !(in->li = NewLayerInfo())) return; LOCK; LockLayers(&s->LayerInfo); if (!opened(ib, in, 0, 0, 0, s->Width, h + 1)) { UnlockLayers(&s->LayerInfo); UNLOCK; return; } in->shown = TRUE;
    SetDrMd(in->box[0].l->rp, JAM1); fill(ib, &in->box[0], 0, 0, s->Width - 1, h - 1, in->bpen); fill(ib, &in->box[0], 0, h, s->Width - 1, h, SCR(s)->pens[BARTRIMPEN]); for (m = in->strip; m; m = m->NextMenu) title(ib, in, m, FALSE, TRUE); i_menumove(ib);
}
/* The active window is asked first, and may say no; then the others hear that a menu comes */
void i_menupoll(struct IntBase *ib)
{
    struct inp *in = ib->in; struct Window *w; if (!i_back(in)) return;
    if (!in->hot) { UWORD code = in->ver ? in->ver->Code : MENUHOT; in->ver = NULL; if (code == MENUCANCEL) { in->state = IDLE; return; } in->hot = TRUE; for (w = in->mw->WScreen->FirstWindow; w; w = w->NextWindow) if (w != in->mw) i_post(ib, w, IDCMP_MENUVERIFY, MENUWAITING, w); in->mw->Flags |= WFLG_MENUSTATE; in->waited = 0; }
    for (w = in->mw->WScreen->FirstWindow; w; w = w->NextWindow) if (i_count(w, IDCMP_MENUVERIFY, 0)) return; begin(ib, in);
}
/* three seconds without an answer: from the window that the menu belongs to, no menu; from another one, it is opened all the same */
void i_menuexpired(struct IntBase *ib) { struct inp *in = ib->in; if (in->hot) begin(ib, in); else { in->ver = NULL; in->state = IDLE; i_post(ib, in->mw, IDCMP_MENUPICK, MENUNULL, NULL); } }
void i_menudown(struct IntBase *ib, struct Window *w)
{
    struct inp *in = ib->in; if (WIN(w)->lend) w = WIN(w)->lend; in->mw = w; in->hot = in->mup = FALSE; in->waited = 0; in->state = VERIFY; in->ver = i_post(ib, w, IDCMP_MENUVERIFY, MENUHOT, NULL) ? w->MessageKey : NULL; i_menupoll(ib);
}
void i_menuclick(struct IntBase *ib, BOOL down) { struct inp *in = ib->in; if (!in->shown) return; in->sel = down; if (down) choose(ib, in, TRUE); }
void i_menuup(struct IntBase *ib)
{
    struct inp *in = ib->in; struct Window *w = in->mw; UWORD code = in->mup && in->menu ? number(in, in->item, in->sub, in->menu) : MENUNULL; if (in->shown && !in->mup) choose(ib, in, FALSE);
    if (in->shown) { closed(ib, in, 2); closed(ib, in, 1); closed(ib, in, 0); in->shown = FALSE; UnlockLayers(&in->s->LayerInfo); UNLOCK; } w->Flags &= ~WFLG_MENUSTATE; in->state = IDLE; if (w == in->dmw && !in->mup && in->first == MENUNULL && i_twice(ib)) { in->late = w; return; } i_post(ib, w, in->mup ? IDCMP_MENUHELP : IDCMP_MENUPICK, in->mup ? code : in->first, NULL); in->mup = FALSE;
}
/* a key with the right Amiga key: TRUE if it belongs to an item */
static UBYTE upper(UBYTE c) { return c >= 'a' && c <= 'z' || c >= 0xe0 && c != 0xf7 && c != 0xff ? c - 32 : c; }
BOOL i_menukey(struct IntBase *ib, struct Window *w, struct InputEvent *e)
{
    struct inp *in = ib->in; struct Menu *m; struct MenuItem *i, *s = NULL; struct InputEvent k = *e; UBYTE c; UWORD num; if (WIN(w)->lend) w = WIN(w)->lend; if (!w->MenuStrip) return FALSE; k.ie_Qualifier &= ~(IEQUALIFIER_RCOMMAND | IEQUALIFIER_LCOMMAND); if (!i_key(ib, &k, &c)) return FALSE; c = upper(c); in->strip = w->MenuStrip;
    for (m = in->strip; m; m = m->NextMenu) for (i = m->FirstItem; i; i = i->NextItem) { if (!i->SubItem) { if (i->Flags & COMMSEQ && upper(i->Command) == c) goto found; } else for (s = i->SubItem; s; s = s->NextItem) if (s->Flags & COMMSEQ && upper(s->Command) == c) goto found; s = NULL; } return FALSE;
found: num = MENUNULL; clean(in->strip); if (m->Flags & MENUENABLED && i->Flags & ITEMENABLED && (!s || s->Flags & ITEMENABLED)) { struct MenuItem *it = s ? s : i; num = number(in, i, s, m); it->NextSelect = MENUNULL; marks(ib, in, s ? i->SubItem : m->FirstItem, it, FALSE); } i_post(ib, w, IDCMP_MENUPICK, num, NULL); return TRUE;
}
