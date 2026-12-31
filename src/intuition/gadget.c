/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: gadgets: how they are drawn, where they are, the calls about them */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "gadget.h"
#include "input.h"

static void fill(struct IntBase *ib, struct RastPort *rp, WORD x, WORD y, WORD x2, WORD y2, UBYTE pen) { if (x2 < x || y2 < y) return; SetAPen(rp, pen); RectFill(rp, x, y, x2, y2); }

/* ---- where ---- */
/* The border's gadgets of a GimmeZeroZero window, and everything in other windows, count from the window's corner */
/* gi_RastPort is the one of the screen's title bar, as in 3.1: it stays, for datatypes.library keeps a copy of the GadgetInfo and draws with it later, in a process of its own.
   So a gadget has the pens and the font of the screen, whatever the program has set in its window */
static void fresh(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp) { *rp = *gi->gi_RastPort; rp->Layer = gi->gi_Layer; rp->Mask = 0xff; SetDrMd(rp, JAM1); }
void i_ginfo(struct IntBase *ib, struct gi *c, struct Window *w, struct Requester *r, const struct Gadget *g)
{
    struct GadgetInfo *i = &c->gi; struct RastPort *rp = w->RPort; BOOL inner = GZZ(w) && !(g && g->GadgetType & GTYP_GZZGADGET);
    { ULONG *z = (ULONG *)i; WORD k = sizeof(*i) / 4; while (k--) *z++ = 0; } i->gi_Screen = w->WScreen; i->gi_Window = w; i->gi_DrInfo = &SCR(w->WScreen)->di; i->gi_Pens.DetailPen = w->DetailPen; i->gi_Pens.BlockPen = w->BlockPen;
    if (r) { i->gi_Requester = r; i->gi_Domain.Left = r->LeftEdge + (GZZ(w) ? w->BorderLeft : 0); i->gi_Domain.Top = r->TopEdge + (GZZ(w) ? w->BorderTop : 0); i->gi_Domain.Width = r->Width; i->gi_Domain.Height = r->Height; if (r->ReqLayer) rp = r->ReqLayer->rp; }
    else if (inner) { i->gi_Domain.Left = w->BorderLeft; i->gi_Domain.Top = w->BorderTop; i->gi_Domain.Width = w->GZZWidth; i->gi_Domain.Height = w->GZZHeight; }
    else { i->gi_Domain.Width = w->Width; i->gi_Domain.Height = w->Height; if (GZZ(w)) rp = w->BorderRPort; }
    i->gi_RastPort = w->WScreen->BarLayer->rp; i->gi_Layer = rp->Layer; fresh(ib, i, &c->rp);
}
void i_gbox(const struct IBox *d, const struct Gadget *g, struct IBox *b)
{
    b->Left = g->LeftEdge; b->Top = g->TopEdge; b->Width = g->Width; b->Height = g->Height;
    if (g->Flags & GFLG_RELRIGHT) b->Left += d->Width - 1; if (g->Flags & GFLG_RELBOTTOM) b->Top += d->Height - 1; if (g->Flags & GFLG_RELWIDTH) b->Width += d->Width; if (g->Flags & GFLG_RELHEIGHT) b->Height += d->Height;
}

/* ---- drawing ---- */
void i_ghost(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, const struct IBox *b)
{
    static const UWORD dots[] = { 0x4444, 0x1111 }; SetDrMd(rp, JAM1); SetAfPt(rp, dots, 1); fill(ib, rp, b->Left, b->Top, b->Left + b->Width - 1, b->Top + b->Height - 1, gi->gi_Pens.BlockPen); SetAfPt(rp, NULL, 0);
}
static void render(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, const struct Gadget *g, APTR what, const struct IBox *b, ULONG state)
{
    if (!what) return; if (g->Flags & GFLG_GADGIMAGE) i_DrawImageState(rp, what, b->Left, b->Top, state, gi->gi_DrInfo, ib); else i_DrawBorder(rp, what, b->Left, b->Top, ib);
}
static void label(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, const struct Gadget *g, const struct IBox *b, ULONG state)
{
    UWORD k = g->Flags & GFLG_LABELMASK; if (!g->GadgetText) return; if (k == GFLG_LABELITEXT) { struct RastPort t = *rp; i_PrintIText(&t, g->GadgetText, b->Left, b->Top, ib); } else if (k == GFLG_LABELIMAGE) i_DrawImageState(rp, (struct Image *)g->GadgetText, b->Left, b->Top, state, gi->gi_DrInfo, ib);
}
static void light(struct IntBase *ib, struct RastPort *rp, const struct Gadget *g, const struct IBox *b)       /* the complement of the box, or of a frame around it */
{
    WORD x = b->Left, y = b->Top, x2 = x + b->Width - 1, y2 = y + b->Height - 1; UWORD k = g->Flags & GFLG_GADGHIGHBITS; SetDrMd(rp, COMPLEMENT);
    if (k == GFLG_GADGHCOMP) {
        const struct BoolInfo *i = g->SpecialInfo; if (x2 < x || y2 < y) return;
        if (g->Activation & GACT_BOOLEXTEND && i && i->Flags & BOOLMASK && i->Mask) BltPattern(rp, (PLANEPTR)i->Mask, x, y, x2, y2, (b->Width + 15) >> 4 << 1); else RectFill(rp, x, y, x2, y2);
    } else if (k == GFLG_GADGHBOX) { fill(ib, rp, x - 4, y - 2, x2 + 4, y - 1, 1); fill(ib, rp, x - 4, y, x - 1, y2, 1); fill(ib, rp, x2 + 1, y, x2 + 4, y2, 1); fill(ib, rp, x - 4, y2 + 1, x2 + 4, y2 + 2, 1); }
    SetDrMd(rp, JAM1);
}

/* the scale of a proportional gadget, exactly 3.1's */
static ULONG over(ULONG a, ULONG b) { ULONG q, r; UWORD h = a >> 16; if (!h) { __asm("divu.w %2,%0" : "=d" (q) : "0" (a), "d" ((UWORD)b) : "cc"); return (UWORD)q; }      /* 32 by 16 bits, any result */
    __asm("divu.w %2,%0" : "=d" (r) : "0" ((ULONG)h), "d" ((UWORD)b) : "cc"); q = r << 16; r = (r & 0xffff0000) | (UWORD)a; __asm("divu.w %2,%0" : "=d" (r) : "0" (r), "d" ((UWORD)b) : "cc"); return q | (UWORD)r; }
static ULONG mul(UWORD a, UWORD b) { return (ULONG)a * b; }
static WORD knobsize(WORD room, UWORD body, WORD least) { WORD k; if (room <= 0) return 0; k = over(mul(room, body) + 65534, 65535); if (k < least) k = least; return k > room ? room : k; }
static WORD knobpos(WORD room, UWORD pot) { return room <= 0 ? 0 : (mul(room, pot) + room) >> 16; }
static UWORD step(UWORD body) { return body >= 0x8000 ? 0xffff : over((ULONG)body << 16, 0xffff - body); }
/* its fields: the container and the knob's place, which is kept in the knob's image */
static void measure(struct Gadget *g, const struct IBox *b, struct IBox *in, struct IBox *k)
{
    struct PropInfo *p = g->SpecialInfo; struct Image *im = g->GadgetRender; WORD bx = 0, by = 0; if (!(p->Flags & PROPBORDERLESS)) { if (p->Flags & PROPNEWLOOK) bx = by = 1; else { bx = 4; by = 2; } }
    p->CWidth = b->Width; p->CHeight = b->Height; p->LeftBorder = bx; p->TopBorder = by; p->HPotRes = step(p->HorizBody); p->VPotRes = step(p->VertBody);
    in->Left = b->Left + bx; in->Top = b->Top + by; in->Width = b->Width - 2 * bx; in->Height = b->Height - 2 * by; k->Left = k->Top = 0; k->Width = in->Width; k->Height = in->Height;
    if (!(p->Flags & AUTOKNOB)) { if (!im) return; k->Width = im->Width; k->Height = im->Height; } else { if (p->Flags & FREEHORIZ) k->Width = knobsize(in->Width, p->HorizBody, KNOBHMIN); if (p->Flags & FREEVERT) k->Height = knobsize(in->Height, p->VertBody, KNOBVMIN); }
    if (p->Flags & FREEHORIZ) k->Left = knobpos(in->Width - k->Width, p->HorizPot); if (p->Flags & FREEVERT) k->Top = knobpos(in->Height - k->Height, p->VertPot);
    if (im) { if (p->Flags & (AUTOKNOB | FREEHORIZ)) im->LeftEdge = k->Left; if (p->Flags & (AUTOKNOB | FREEVERT)) im->TopEdge = k->Top; if (p->Flags & AUTOKNOB) { im->Width = k->Width; im->Height = k->Height; } }
}
/* in the border it has the border's colour */
static UBYTE own(const struct GadgetInfo *gi, const struct Gadget *g, WORD else_) { return gi->gi_DrInfo->dri_Pens[!(g->Activation & GACT_BORDERSNIFF) ? else_ : gi->gi_Window && gi->gi_Window->Flags & WFLG_WINDOWACTIVE ? FILLPEN : BACKGROUNDPEN]; }
static void ground(struct IntBase *ib, const struct GadgetInfo *gi, const struct Gadget *g, struct RastPort *rp, BOOL look, WORD x, WORD y, WORD x2, WORD y2)
{
    static const UWORD grey[] = { 0x5555, 0xaaaa }; const UWORD *pen = gi->gi_DrInfo->dri_Pens;
    if (look) { SetAfPt(rp, grey, 1); SetDrMd(rp, JAM2); SetBPen(rp, own(gi, g, BACKGROUNDPEN)); fill(ib, rp, x, y, x2, y2, pen[SHADOWPEN]); SetAfPt(rp, NULL, 0); SetDrMd(rp, JAM1); } else fill(ib, rp, x, y, x2, y2, gi->gi_Pens.DetailPen);
}
/* the knob that is held is shown inverted: one of the old look always, a program's own image if it wants to be highlighted that way, one of the new look never. GREDRAW_TOGGLE turns it round */
static BOOL inverts(const struct Gadget *g) { UWORD f = ((struct PropInfo *)g->SpecialInfo)->Flags; return f & AUTOKNOB ? !(f & PROPNEWLOOK) : (g->Flags & GFLG_GADGHIGHBITS) == GFLG_GADGHCOMP; }
static void invert(struct IntBase *ib, struct RastPort *rp, WORD x, WORD y, WORD w, WORD h) { if (w > 0 && h > 0) { SetDrMd(rp, COMPLEMENT); RectFill(rp, x, y, x + w - 1, y + h - 1); SetDrMd(rp, JAM1); } }
static void prop(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, struct Gadget *g, LONG how);
void i_prop(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, struct Gadget *g, LONG how)
{
    struct IBox b, in, k; struct Image *im = g->GadgetRender; BOOL lit = ib->in && ib->in->knob == g && g->SpecialInfo && inverts(g); WORD x, y, w, h; if (!lit || how == GREDRAW_REDRAW) { prop(ib, gi, rp, g, how); return; }
    if (im) { x = im->LeftEdge; y = im->TopEdge; w = im->Width; h = im->Height; } i_gbox(&gi->gi_Domain, g, &b); measure(g, &b, &in, &k); if (how == GREDRAW_TOGGLE) { invert(ib, rp, in.Left + k.Left, in.Top + k.Top, k.Width, k.Height); return; }
    if (im) { if (x == k.Left && y == k.Top && w == k.Width && h == k.Height) return; invert(ib, rp, in.Left + x, in.Top + y, w, h); im->LeftEdge = x; im->TopEdge = y; im->Width = w; im->Height = h; } prop(ib, gi, rp, g, how); invert(ib, rp, in.Left + k.Left, in.Top + k.Top, k.Width, k.Height);
}
/* the ground where the knob was and isn't any more */
static void left(struct IntBase *ib, const struct GadgetInfo *gi, const struct Gadget *g, struct RastPort *rp, BOOL look, WORD x, WORD y, const struct IBox *old, const struct IBox *k)
{
    WORD l = x + old->Left, t = y + old->Top, r = l + old->Width - 1, u = t + old->Height - 1, a = x + k->Left, c = y + k->Top, d = a + k->Width - 1, e = c + k->Height - 1;
    ground(ib, gi, g, rp, look, l, t, r, c - 1 < u ? c - 1 : u); ground(ib, gi, g, rp, look, l, e + 1 > t ? e + 1 : t, r, u); if (t < c) t = c; if (u > e) u = e; ground(ib, gi, g, rp, look, l, t, a - 1 < r ? a - 1 : r, u); ground(ib, gi, g, rp, look, d + 1 > l ? d + 1 : l, t, r, u);
}
static void prop(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, struct Gadget *g, LONG how)
{
    struct PropInfo *p = g->SpecialInfo; const UWORD *pen = gi->gi_DrInfo->dri_Pens; struct IBox b, in, k; WORD x, y, x2, y2, X, Y, X2, Y2; BOOL look, late = FALSE; struct IBox old; if (!p || how == GREDRAW_TOGGLE) return; if (g->GadgetRender) old = *(struct IBox *)g->GadgetRender;
    i_gbox(&gi->gi_Domain, g, &b); measure(g, &b, &in, &k); look = (p->Flags & PROPNEWLOOK) != 0; x = in.Left; y = in.Top; x2 = x + in.Width - 1; y2 = y + in.Height - 1; X = b.Left; Y = b.Top; X2 = X + b.Width - 1; Y2 = Y + b.Height - 1;
    if (g->GadgetRender && !(p->Flags & AUTOKNOB)) { k.Left = ((struct Image *)g->GadgetRender)->LeftEdge; k.Top = ((struct Image *)g->GadgetRender)->TopEdge; }
    if (how == GREDRAW_UPDATE && g->GadgetRender) {
        if (old.Left == k.Left && old.Top == k.Top && old.Width == k.Width && old.Height == k.Height) return; late = (p->Flags & AUTOKNOB) != 0; if (late) { SetAfPt(rp, NULL, 0); SetDrMd(rp, JAM1); } else left(ib, gi, g, rp, look, x, y, &old, &k);
    } else {
        if (!(p->Flags & PROPBORDERLESS)) { UBYTE c = look ? pen[SHADOWPEN] : gi->gi_Pens.BlockPen; WORD n = look ? 1 : 2; fill(ib, rp, X, Y, X2, Y, c); fill(ib, rp, X, Y2, X2, Y2, c); fill(ib, rp, X, Y + 1, X + n - 1, Y2 - 1, c); fill(ib, rp, X2 - n + 1, Y + 1, X2, Y2 - 1, c); X += n; X2 -= n; Y++; Y2--; }
        ground(ib, gi, g, rp, look, X, Y, X2, Y2);
    }
    if (!(p->Flags & AUTOKNOB)) { if (g->GadgetRender) { if (g->Flags & GFLG_GADGIMAGE) i_DrawImage(rp, g->GadgetRender, x, y, ib); } return; }
    x += k.Left; y += k.Top; x2 = x + k.Width - 1; y2 = y + k.Height - 1; X = Y = X2 = Y2 = 0;
    /* every point once, in the colour it keeps, the edges first and what the knob leaves last: else it is seen without them when it moves */
    if (!look) ;
    else if (p->Flags & PROPBORDERLESS || (p->Flags & (FREEHORIZ | FREEVERT)) == (FREEHORIZ | FREEVERT)) {
        X2 = Y2 = 1; if (g->Activation & GACT_BORDERSNIFF) { X = Y = 1; fill(ib, rp, x, y, x2 - 1, y, pen[SHINEPEN]); fill(ib, rp, x, y + 1, x, y2 - 1, pen[SHINEPEN]); }
        fill(ib, rp, x2, y, x2, y2, pen[SHADOWPEN]); fill(ib, rp, x, y2, x2 - 1, y2, pen[SHADOWPEN]);
    } else {
        if (p->Flags & FREEHORIZ) { X = X2 = 1; fill(ib, rp, x, y, x, y2, pen[SHADOWPEN]); fill(ib, rp, x2, y, x2, y2, pen[SHADOWPEN]); }
        if (p->Flags & FREEVERT) { Y = Y2 = 1; fill(ib, rp, x, y, x2, y, pen[SHADOWPEN]); fill(ib, rp, x, y2, x2, y2, pen[SHADOWPEN]); }
    }
    fill(ib, rp, x + X, y + Y, x2 - X2, y2 - Y2, look ? own(gi, g, SHINEPEN) : gi->gi_Pens.BlockPen); if (late) left(ib, gi, g, rp, look, in.Left, in.Top, &old, &k);
}

/* the letters from `from` on, and room for the cursor behind the last one */
static BOOL fits(struct IntBase *ib, struct RastPort *rp, const UBYTE *s, WORD from, WORD to, WORD w) { return (to > from ? TextLength(rp, (STRPTR)s + from, to - from) : 0) <= w; }
void i_string(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, struct Gadget *g)
{
    struct StringInfo *s = g->SpecialInfo; struct StringExtend *x = NULL; struct IBox b; struct TextExtent te; const UBYTE *t; WORD n, h, top, w, at, cur, W; UBYTE fg = 1, bg = 0; BOOL on = (g->Activation & GACT_ACTIVEGADGET) != 0 || g->Flags & GFLG_SELECTED; if (!s || !s->Buffer) return; i_gbox(&gi->gi_Domain, g, &b);
    if (g->Flags & GFLG_STRINGEXTEND || g->Activation & GACT_STRINGEXTEND) x = s->Extension; if (x) { const UBYTE *p = on ? x->ActivePens : x->Pens; fg = p[0]; bg = p[1]; }
    for (t = s->Buffer, n = 0; t[n]; n++); s->NumChars = n; if (s->BufferPos > n) s->BufferPos = n; if (s->BufferPos < 0) s->BufferPos = 0; if (s->DispPos > s->BufferPos) s->DispPos = s->BufferPos; if (s->DispPos < 0) s->DispPos = 0; if (b.Width <= 0 || b.Height <= 0) return;
    if (x && x->Font) SetFont(rp, x->Font); SetSoftStyle(rp, 0, 0xff); h = rp->TxHeight; W = b.Width; if (!x && rp->TxWidth) W -= W % rp->TxWidth;           /* the old kind has whole letters only */
    cur = s->BufferPos == n ? rp->TxWidth : 0; top = x ? (b.Height - h) / 2 : 0; if (top < 0) top = 0;
    while (s->DispPos < s->BufferPos && !fits(ib, rp, t, s->DispPos, cur ? n : s->BufferPos + 1, W - cur)) s->DispPos++; while (s->DispPos && fits(ib, rp, t, s->DispPos - 1, n, W - cur)) s->DispPos--;      /* the cursor is to be seen, and no room wasted */
    t += s->DispPos; at = n - s->DispPos; s->DispCount = at > 0 ? TextFit(rp, (STRPTR)t, at, &te, NULL, 1, W, 0x7fff) : 0; w = s->DispCount ? TextLength(rp, (STRPTR)t, s->DispCount) : 0;
    at = W - w - cur; if (at < 0 || !(g->Activation & (GACT_STRINGCENTER | GACT_STRINGRIGHT))) at = 0; if (g->Activation & GACT_STRINGCENTER) at /= 2; s->CLeft = at; s->CTop = 0;
    fill(ib, rp, b.Left, b.Top, b.Left + W - 1, b.Top + (x ? b.Height : h) - 1, bg); SetAPen(rp, fg); SetBPen(rp, bg); SetDrMd(rp, JAM2); Move(rp, b.Left + at, b.Top + top + rp->TxBaseline); if (s->DispCount) Text(rp, (STRPTR)t, s->DispCount);
    if (on) { n = s->BufferPos - s->DispPos; at += n > 0 ? TextLength(rp, (STRPTR)t, n) : 0; w = n < s->DispCount ? TextLength(rp, (STRPTR)t + n, 1) : rp->TxWidth; SetDrMd(rp, COMPLEMENT); RectFill(rp, b.Left + at, b.Top + top, b.Left + at + w - 1, b.Top + top + h - 1); } SetDrMd(rp, JAM1);
}

void i_system(struct IntBase *ib, struct Window *w, struct RastPort *rp, struct Gadget *g)
{
    BOOL on = (w->Flags & WFLG_WINDOWACTIVE) != 0; if (g->GadgetRender) i_DrawImageState(rp, g->GadgetRender, g->LeftEdge + (g->Flags & GFLG_RELRIGHT ? w->Width - 1 : 0), g->TopEdge + (g->Flags & GFLG_RELBOTTOM ? w->Height - 1 : 0), g->Flags & GFLG_SELECTED ? on ? IDS_SELECTED : IDS_INACTIVESELECTED : on ? IDS_NORMAL : IDS_INACTIVENORMAL, &SCR(w->WScreen)->di, ib);
}
void i_gdraw(struct IntBase *ib, struct gi *c, struct Gadget *g, LONG how)
{
    struct IBox b; UWORD k = KIND(g); BOOL sel = (g->Flags & GFLG_SELECTED) != 0; struct RastPort *rp = &c->own; ULONG state; *rp = c->rp;
    if (g->GadgetType & GTYP_SYSGADGET) { i_system(ib, c->gi.gi_Window, rp, g); return; }
    if (k == GTYP_CUSTOMGADGET) { struct gpRender m; m.MethodID = GM_RENDER; m.gpr_GInfo = &c->gi; m.gpr_RPort = rp; m.gpr_Redraw = how; if (g->MutualExclude) coerce((Class *)g->MutualExclude, g, &m); return; }
    i_gbox(&c->gi.gi_Domain, g, &b); state = IDS_NORMAL; if (how == GREDRAW_TOGGLE) { if (k == GTYP_PROPGADGET) i_prop(ib, &c->gi, rp, g, how); else if (sel && k != GTYP_STRGADGET) light(ib, rp, g, &b); return; }
    if (k == GTYP_PROPGADGET) { i_prop(ib, &c->gi, rp, g, how); *rp = c->rp; if (how != GREDRAW_UPDATE) label(ib, &c->gi, rp, g, &b, state); }
    else if (k == GTYP_STRGADGET) { if (how == GREDRAW_UPDATE) { i_string(ib, &c->gi, rp, g); return; } render(ib, &c->gi, rp, g, g->GadgetRender, &b, state); i_string(ib, &c->gi, rp, g); *rp = c->rp; label(ib, &c->gi, rp, g, &b, state); }
    else { BOOL other = sel && (g->Flags & GFLG_GADGHIGHBITS) == GFLG_GADGHIMAGE; state = i_pale(g, &c->gi) ? sel ? IDS_INACTIVESELECTED : IDS_INACTIVENORMAL : sel ? IDS_SELECTED : IDS_NORMAL; render(ib, &c->gi, rp, g, other ? g->SelectRender : g->GadgetRender, &b, state); label(ib, &c->gi, rp, g, &b, state); }
    if (g->Flags & GFLG_DISABLED && !(g->Flags & GFLG_IMAGEDISABLE)) { *rp = c->rp; i_ghost(ib, &c->gi, rp, &b); }
}

#define ROW 32
void i_glist(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *first, LONG n, UWORD only)
{
    struct Gadget *a[ROW], *g; struct gi c; struct Layer *l = NULL; LONG all = 0, at, i, k; int last = -1; if (r && !r->ReqLayer) return; for (g = first; g && all != n; g = g->NextGadget) all++; if (!all) return;
    for (at = (all - 1) / ROW * ROW; at >= 0; at -= ROW) {
        for (g = first, i = 0; i < at; i++) g = g->NextGadget; for (k = 0; g && k < ROW && at + k < all; k++, g = g->NextGadget) a[k] = g;
        while (k--) { g = a[k]; if (n == USERS && g->GadgetType & GTYP_SYSGADGET) continue; if (only && !(g->Activation & only) || g->GadgetType & GTYP_GZZGADGET && !GZZ(w) && !r) continue; i = GZZ(w) && g->GadgetType & GTYP_GZZGADGET ? 1 : 0;
            if (i != last) { if (l) { if (c.clip) InstallClipRegion(l, c.clip); UnlockLayerRom(l); } i_ginfo(ib, &c, w, r, g); l = c.gi.gi_Layer; LockLayerRom(l); c.clip = l->ClipRegion ? InstallClipRegion(l, NULL) : NULL; last = i; }
            i_gdraw(ib, &c, g, GREDRAW_REDRAW); }
    }
    for (g = first, i = 0; i < all; i++, g = g->NextGadget) if (g->Flags & GFLG_SELECTED && !(g->GadgetType & GTYP_SYSGADGET) && (!only || g->Activation & only) && !(g->GadgetType & GTYP_GZZGADGET && !GZZ(w) && !r)) { struct Region *q; i_ginfo(ib, &c, w, r, g); LockLayerRom(c.gi.gi_Layer); q = c.gi.gi_Layer->ClipRegion ? InstallClipRegion(c.gi.gi_Layer, NULL) : NULL; i_gdraw(ib, &c, g, GREDRAW_TOGGLE); if (q) InstallClipRegion(c.gi.gi_Layer, q); UnlockLayerRom(c.gi.gi_Layer); }       /* and the selected ones once more, as in 3.1 */
    if (l) { if (c.clip) InstallClipRegion(l, c.clip); UnlockLayerRom(l); }
}

/* ---- lists ---- */
static void layout(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *g, ULONG initial)
{
    struct gi c; struct gpLayout m; if (KIND(g) != GTYP_CUSTOMGADGET || g->GadgetType & GTYP_SYSGADGET || !g->MutualExclude) return; i_ginfo(ib, &c, w, r, g); m.MethodID = GM_LAYOUT; m.gpl_GInfo = &c.gi; m.gpl_Initial = initial; coerce((Class *)g->MutualExclude, g, &m);
}
#define NEAR 4                                  /* so far a gadget may reach over the edge and still counts as one of the border */
void i_gadded(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *g, LONG n)
{
    struct IBox d, b; d.Width = w->Width; d.Height = w->Height;
    for (; g && n; g = g->NextGadget, n--) {
        struct Image *im = g->GadgetRender; if (g->GadgetType & GTYP_SYSGADGET || !KIND(g)) continue; if (r) g->GadgetType |= GTYP_REQGADGET;
        if (g->Flags & GFLG_GADGIMAGE && im && im->Depth == CUSTOMIMAGEDEPTH) { ULONG v = FALSE; i_GetAttr(IA_SupportsDisable, im, &v, ib); if (v) g->Flags |= GFLG_IMAGEDISABLE; }
        if (g->Activation & (GACT_RIGHTBORDER | GACT_LEFTBORDER | GACT_TOPBORDER | GACT_BOTTOMBORDER) || g->GadgetType & GTYP_GZZGADGET) g->Activation |= GACT_BORDERSNIFF;
        else if (!r && !GZZ(w)) { i_gbox(&d, g, &b); if (b.Left + b.Width < w->BorderLeft + NEAR || b.Top + b.Height < w->BorderTop + NEAR || b.Left >= w->Width - w->BorderRight - NEAR && b.Left + b.Width <= w->Width + NEAR || b.Top >= w->Height - w->BorderBottom - NEAR && b.Top + b.Height <= w->Height + NEAR) g->Activation |= GACT_BORDERSNIFF; }
        if (g->Flags & RELS) layout(ib, w, r, g, 1);
    }
}
/* what a sized window has to draw again: where the gadgets that go with its edges were, and where they are */
static void hurt(struct IntBase *ib, struct Region *q, const struct IBox *d, const struct Gadget *g, WORD W, WORD H)
{
    struct IBox b; struct Rectangle r; i_gbox(d, g, &b); r.MinX = b.Left < 0 ? 0 : b.Left; r.MinY = b.Top < 0 ? 0 : b.Top; r.MaxX = b.Left + b.Width - 1; r.MaxY = b.Top + b.Height - 1; if (r.MaxX >= W) r.MaxX = W - 1; if (r.MaxY >= H) r.MaxY = H - 1; if (r.MaxX >= r.MinX && r.MaxY >= r.MinY) OrRectRegion(q, &r);
}
void i_gdamage(struct IntBase *ib, struct Window *w, WORD dw, WORD dh)
{
    struct Region *q = w->WLayer->DamageList; struct Gadget *g; UWORD f = 0; if (!q) return; if (dw) f |= GFLG_RELRIGHT | GFLG_RELWIDTH; if (dh) f |= GFLG_RELBOTTOM | GFLG_RELHEIGHT;
    for (g = w->FirstGadget; g; g = g->NextGadget) if (g->Flags & f) { struct gi c; struct IBox d; WORD W, H; i_ginfo(ib, &c, w, NULL, g); if (c.gi.gi_Layer != w->WLayer) continue; d = c.gi.gi_Domain; W = d.Width; H = d.Height; hurt(ib, q, &d, g, W, H); d.Width -= dw; d.Height -= dh; hurt(ib, q, &d, g, W, H); }
}
void i_gsized(struct IntBase *ib, struct Window *w, WORD dw, WORD dh, BOOL before)
{
    struct Gadget *g; BOOL bar = FALSE; UWORD f = 0; if (dw) f |= GFLG_RELRIGHT | GFLG_RELWIDTH; if (dh) f |= GFLG_RELBOTTOM | GFLG_RELHEIGHT;
    if (!before) { for (g = w->FirstGadget; g; g = g->NextGadget) if (!(g->GadgetType & GTYP_SYSGADGET) && (g->Flags & (f | GFLG_RELSPECIAL) || g->Activation & (GACT_LEFTBORDER | GACT_TOPBORDER))) layout(ib, w, NULL, g, 0); return; }
    for (g = w->FirstGadget; g; g = g->NextGadget) { BOOL sys = (g->GadgetType & GTYP_SYSGADGET) != 0; if (sys && (g->GadgetType & GTYP_SYSTYPEMASK) == GTYP_WDRAGGING) bar = TRUE; }
    for (g = w->FirstGadget; g; g = g->NextGadget) if (g->Flags & f) {
        struct gi c; struct IBox b; struct Region *q; WORD x, y, x2, y2, k; BOOL sys = (g->GadgetType & GTYP_SYSGADGET) != 0; if (sys ? GZZ(w) || (g->GadgetType & GTYP_SYSTYPEMASK) == GTYP_WDRAGGING : GZZ(w) && g->GadgetType & GTYP_GZZGADGET) continue;
        i_ginfo(ib, &c, w, NULL, g); i_gbox(&c.gi.gi_Domain, g, &b); x = b.Left; y = b.Top; x2 = x + b.Width - 1; y2 = y + b.Height - 1; if (sys && !bar) x--;
        if (!GZZ(w)) { if (x < w->BorderLeft) x = w->BorderLeft; if (y < w->BorderTop) y = w->BorderTop; k = w->Width + dw - w->BorderRight - 1; if (x2 > k) x2 = k; k = w->Height + dh - w->BorderBottom - 1; if (y2 > k) y2 = k; }      /* the new border is drawn anyway */
        if (x2 < x || y2 < y) continue; q = InstallClipRegion(c.gi.gi_Layer, NULL); EraseRect(&c.rp, x, y, x2, y2); if (q) InstallClipRegion(c.gi.gi_Layer, q);
    }
}
LONG i_AddGList(register struct Window *w R(a0), register struct Gadget *g R(a1), register ULONG pos R(d0), register LONG n R(d1), register struct Requester *r R(a2), IB)
{
    struct Gadget **q, *e; LONG at = 0, k = (WORD)n, i; UWORD p = pos; if (!g) return 0; LOCK; for (q = r ? &r->ReqGadget : &w->FirstGadget; *q && at != p; q = &(*q)->NextGadget) at++;
    for (e = g, i = 1; e->NextGadget && i != k; e = e->NextGadget) i++; e->NextGadget = *q; *q = g; i_gadded(ib, w, r, g, i); UNLOCK; return at;
}
LONG i_AddGadget(register struct Window *w R(a0), register struct Gadget *g R(a1), register ULONG pos R(d0), IB) { return i_AddGList(w, g, pos, 1, NULL, ib); }
LONG i_RemoveGList(register struct Window *w R(a0), register struct Gadget *g R(a1), register LONG n R(d0), IB)
{
    struct Gadget **q, *e; LONG at = 0, k = (WORD)n, i; if (!g || !w) return -1; LOCK; q = &w->FirstGadget; if (g->GadgetType & GTYP_REQGADGET && w->FirstRequest) q = &w->FirstRequest->ReqGadget; for (; *q && *q != g; q = &(*q)->NextGadget) at++;
    if (*q) { for (e = g, i = 1; e->NextGadget && i != k; e = e->NextGadget) i++; { struct Gadget *z; if (ib->in && ib->in->state == GADGET) for (z = g; z; z = z == e ? NULL : z->NextGadget) if (z == ib->in->g) { i_abort(ib); break; } } *q = e->NextGadget; }       /* the last one keeps its link, as in 3.1 */ else at = -1; UNLOCK; return at;
}
LONG i_RemoveGadget(register struct Window *w R(a0), register struct Gadget *g R(a1), IB) { return i_RemoveGList(w, g, 1, ib); }
void i_RefreshGList(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register LONG n R(d0), IB) { n = (WORD)n; LOCK; i_glist(ib, w, g && g->GadgetType & GTYP_REQGADGET ? r : NULL, g, n > 0 ? n : -1, 0); UNLOCK; }
void i_RefreshGadgets(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), IB) { i_RefreshGList(g, w, r, -1, ib); }
void i_OnGadget(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), IB) { LOCK; g->Flags &= ~GFLG_DISABLED; i_RefreshGList(g, w, r, -1, ib); UNLOCK; }
void i_OffGadget(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), IB) { LOCK; g->Flags |= GFLG_DISABLED; i_RefreshGList(g, w, r, -1, ib); UNLOCK; }
void i_NewModifyProp(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register UWORD flags R(d0), register UWORD hp R(d1), register UWORD vp R(d2), register UWORD hb R(d3), register UWORD vb R(d4), register LONG n R(d5), IB)
{
    struct PropInfo *p = g->SpecialInfo; if (!p) return; LOCK; p->Flags = flags; p->HorizPot = hp; p->VertPot = vp; p->HorizBody = hb; p->VertBody = vb;
    if ((WORD)n == 1 && !(g->Flags & GFLG_DISABLED) && KIND(g) == GTYP_PROPGADGET && !(g->GadgetType & GTYP_REQGADGET && r && !r->ReqLayer)) { struct gi c; struct Layer *l; i_ginfo(ib, &c, w, g->GadgetType & GTYP_REQGADGET ? r : NULL, g); LockLayerRom(l = c.gi.gi_Layer); c.clip = l->ClipRegion ? InstallClipRegion(l, NULL) : NULL; i_gdraw(ib, &c, g, GREDRAW_UPDATE); if (c.clip) InstallClipRegion(l, c.clip); UnlockLayerRom(l); } else i_RefreshGList(g, w, r, n, ib); UNLOCK;
}
void i_ModifyProp(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register UWORD flags R(d0), register UWORD hp R(d1), register UWORD vp R(d2), register UWORD hb R(d3), register UWORD vb R(d4), IB) { i_NewModifyProp(g, w, r, flags, hp, vp, hb, vb, -1, ib); }

/* ---- methods ---- */
ULONG i_DoGadgetMethodA(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register ULONG *m R(a3), IB)
{
    struct gi c; ULONG v; int i = m[0] == OM_NEW || m[0] == OM_SET || m[0] == OM_NOTIFY || m[0] == OM_UPDATE ? 2 : 1; if (!g) return 0; if (!w) { m[i] = 0; return send(g, m); }
    LOCK; i_ginfo(ib, &c, w, g->GadgetType & GTYP_REQGADGET ? r : NULL, g); m[i] = (ULONG)&c.gi; v = send(g, m); UNLOCK; return v;
}
ULONG i_SetGadgetAttrsA(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register struct TagItem *tags R(a3), IB) { struct opSet m; m.MethodID = OM_SET; m.ops_AttrList = tags; return i_DoGadgetMethodA(g, w, r, (ULONG *)&m, ib); }

/* a RastPort of its own for every caller: a group's members ask while the group draws */
struct girp { struct RastPort rp; struct Layer *l; struct Region *clip; };
struct RastPort *i_ObtainGIRPort(register struct GadgetInfo *gi R(a0), IB)
{
    struct girp *p; if (!gi || !gi->gi_RastPort || !(p = AllocMem(sizeof(*p), MEMF_PUBLIC))) return NULL; LockLayerRom(p->l = gi->gi_Layer); p->clip = p->l->ClipRegion ? InstallClipRegion(p->l, NULL) : NULL; fresh(ib, gi, &p->rp); return &p->rp;
}
void i_ReleaseGIRPort(register struct RastPort *rp R(a0), IB) { struct girp *p = (struct girp *)rp; if (!p) return; if (p->clip) InstallClipRegion(p->l, p->clip); UnlockLayerRom(p->l); FreeMem(p, sizeof(*p)); }
void i_GadgetMouse(register struct Gadget *g R(a0), register struct GadgetInfo *gi R(a1), register WORD *at R(a2), IB)
{
    struct IBox b; struct Window *w = gi->gi_Window; i_gbox(&gi->gi_Domain, g, &b); at[0] = (w ? w->MouseX : gi->gi_Screen->MouseX) - gi->gi_Domain.Left - b.Left; at[1] = (w ? w->MouseY : gi->gi_Screen->MouseY) - gi->gi_Domain.Top - b.Top;
}
/* the mouse on a slider. start: TRUE if it is on the knob, else it goes a page; then: TRUE if the knob moved. mx, my: from the gadget's corner */
BOOL i_knob(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, WORD mx, WORD my, BOOL start)
{
    struct PropInfo *p = g->SpecialInfo; struct inp *in = ib->in; struct IBox b, c, k, was; WORD x, y, fx, fy; UWORD hr = p->HPotRes, vr = p->VPotRes; LONG v; if (g->GadgetRender) was = *(struct IBox *)g->GadgetRender; i_gbox(&gi->gi_Domain, g, &b); measure(g, &b, &c, &k); x = mx - (c.Left - b.Left); y = my - (c.Top - b.Top);
    if (start) {                                 /* what counts is the knob as it was drawn last */
        if (g->GadgetRender) { k = was; *(struct IBox *)g->GadgetRender = was; } p->Flags &= ~KNOBHIT;
        if (x >= k.Left && y >= k.Top && x < k.Left + k.Width && y < k.Top + k.Height) { in->gx = x - k.Left; in->gy = y - k.Top; p->Flags |= KNOBHIT; return TRUE; }
        if (p->Flags & FREEHORIZ) { v = p->HorizPot; if (x < k.Left) v -= hr; else if (x >= k.Left + k.Width) v += hr; if (v < 0) v = 0; if (v > 0xffff) v = 0xffff; p->HorizPot = v; }
        if (p->Flags & FREEVERT) { v = p->VertPot; if (y < k.Top) v -= vr; else if (y >= k.Top + k.Height) v += vr; if (v < 0) v = 0; if (v > 0xffff) v = 0xffff; p->VertPot = v; } return FALSE;
    }
    fx = c.Width - k.Width; fy = c.Height - k.Height; if (fx < 0) fx = 0; if (fy < 0) fy = 0; x -= in->gx; y -= in->gy; if (x > fx) x = fx; if (y > fy) y = fy; if (x < 0) x = 0; if (y < 0) y = 0; if (x == k.Left && y == k.Top) return FALSE;
    p->HorizPot = fx ? over(mul(x, 0xffff) + (fx >> 1), fx) : 0xffff; p->VertPot = fy ? over(mul(y, 0xffff) + (fy >> 1), fy) : 0xffff; return TRUE;
}
void i_paint(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, LONG how)
{
    struct gi c; struct Layer *l; if (gi->gi_Requester && !gi->gi_Requester->ReqLayer) return; i_ginfo(ib, &c, gi->gi_Window, gi->gi_Requester, g); LockLayerRom(l = c.gi.gi_Layer); c.clip = l->ClipRegion ? InstallClipRegion(l, NULL) : NULL; i_gdraw(ib, &c, g, how); if (c.clip) InstallClipRegion(l, c.clip); UnlockLayerRom(l);
}
