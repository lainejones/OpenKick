/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: sysiclass, the pictures of the system's gadgets, and pointerclass. The symbols are drawn anew each time, from boxes, in whatever size the image has;
   3.1 keeps bitmaps. Sizes, edges and pens are 3.1's, the symbols our own. */
#include "intuition.h"
#include <intuition/pointerclass.h>
#include "screen.h"
#include "window.h"

struct ready;
struct sys { UBYTE which, size, shine, shadow, fill, back, text, detail, block, flat, pad[2]; struct ready *ready; };         /* 16 bytes, like 3.1's */
struct pic { struct IntBase *ib; struct RastPort *rp; int l, t, r, b, w, h, tx; UBYTE bg, lt, rb, k, hi; BOOL sel; const struct sys *s; };

static void __attribute__((noinline)) box(struct pic *p, int x, int y, int x2, int y2, UBYTE pen)
{
    struct IntBase *ib = p->ib; if (x < p->l) x = p->l; if (y < p->t) y = p->t; if (x2 > p->r) x2 = p->r; if (y2 > p->b) y2 = p->b;             /* never outside the image, however small it is */
    if (x2 < x || y2 < y) return; SetAPen(p->rp, pen); RectFill(p->rp, x, y, x2, y2);
}
static void __attribute__((noinline)) filled(struct pic *p, int x, int y, int x2, int y2, UBYTE line, UBYTE in) { box(p, x, y, x2, y2, line); box(p, x + p->tx, y + 1, x2 - p->tx, y2 - 1, in); }

/* behind and in front: a click changes which is which */
static void depth(struct pic *p)
{
    int x = p->l + p->w / 6, y = p->t + p->h / 5, x2 = p->r - p->w / 6, y2 = p->b - p->h / 5, w = p->w * 5 / 12, h = p->h * 4 / 9; UBYTE k = p->k;
    if (p->sel) { filled(p, x2 - w, y2 - h, x2, y2, k, p->hi); filled(p, x, y, x + w, y + h, k, p->bg); } else { filled(p, x, y, x + w, y + h, k, p->bg); filled(p, x2 - w, y2 - h, x2, y2, k, p->hi); }
}
static void zoom(struct pic *p)
{
    int x = p->l + p->w / 5, y = p->t + p->h / 5, x2 = p->r - p->w / 5, y2 = p->b - p->h / 5;
    filled(p, x, y, x2, y2, p->k, p->sel ? p->hi : p->bg); filled(p, x, y, x + (x2 - x) / 2, y + (y2 - y) / 2, p->k, p->sel ? p->bg : p->hi);
}
static void close(struct pic *p)
{
    int x = p->l + p->w * 3 / 8, y = p->t + p->h * 3 / 10, x2 = p->r - 1 - p->w * 3 / 8, y2 = p->b - p->h * 3 / 10;
    box(p, x, y, x2, y2, p->k); box(p, x + 1, y + 1, x2 - 1, y2 - 1, p->s->flat ? p->bg == p->s->fill && !p->sel ? p->s->shine : p->bg : p->sel ? p->s->back : p->hi);
}
/* a corner to pull at */
static void corner(struct pic *p)
{
    int y, y1 = p->t + 2, y2 = p->b - 2, x1 = p->l + p->w / 5, x2 = p->r - 1 - p->tx, x, n = y2 - y1; UBYTE k = p->k, in = p->s->flat ? p->bg : p->hi; if (n < 1) return;
    for (y = 0; y <= n; y++) { x = x2 - p->tx - (x2 - p->tx - x1) * y / n; box(p, x, y1 + y, x2, y1 + y, in); box(p, x, y1 + y, x + p->tx - 1, y1 + y, k); } box(p, x2 - p->tx + 1, y1, x2, y2, k); box(p, x1, y2, x2, y2, k);
}
static void arrow(struct pic *p)
{
    int i, cx = p->l + p->w / 2, cy = p->t + p->h / 2, n = p->h * 2 / 9, a = p->w / 4, x, q = p->s->which, k = p->tx + (p->w > 20 ? 1 : 0); UBYTE pen = p->k; if (q == LEFTIMAGE || q == RIGHTIMAGE) cy = p->t + (p->h - 1) / 2; if (n < 1) return;
    if (q == LEFTIMAGE || q == RIGHTIMAGE) for (i = -n; i <= n; i++) { x = (i < 0 ? -i : i) * a / n - a / 2; if (q == RIGHTIMAGE) x = -x; box(p, cx + x - k / 2, cy + i, cx + x - k / 2 + k, cy + i, pen); }
    else { if (k < 2) k = 2; n = p->h * 3 / 8; for (i = 0; i < n; i++) { x = i * a / n; { int y = q == UPIMAGE ? cy - n / 2 + i : cy + n / 2 - i; box(p, cx - x - k, y, cx - x - 1, y, pen); box(p, cx + x, y, cx + x + k - 1, y, pen); } } }
}
/* a check mark into a box */
static void check(struct pic *p, int x, int y, int x2, int y2, UBYTE pen)
{
    int h = y2 - y, w = x2 - x, k = w / 12 + (w > 5), m = w * 3 / 8, i, a; if (h < 1 || w < 2) { box(p, x, y, x2, y2, pen); return; }
    for (i = 0; i <= h; i++) { a = x2 - k - (w - m - k) * i / h; box(p, a, y + i, a + k, y + i, pen); if (2 * i >= h) { a = x + (m - k + 1) * (2 * i - h) / h; box(p, a, y + i, a + k, y + i, pen); } }
}
/* the key with the slanting A */
static void akey(struct pic *p)
{
    int i, y = p->t + (p->h + 4) / 9, y2 = p->b - (p->h + 4) / 9, h = y2 - y, x = p->l + p->w / 6, xt = p->l + p->w * 5 / 8, xr = p->l + p->w * 3 / 4, k = p->w / 10 + 1, c, a; UBYTE key = p->s->detail, in = p->s->block;
    for (i = 0; i < p->h; i++) { a = i < p->h - 1 - i ? i : p->h - 1 - i; c = p->h > 12 ? 4 : 2; c = a * 4 >= p->h - 4 ? 0 : a ? c / 4 : c / 2 + (p->h > 12); box(p, p->l, p->t + i, p->r, p->t + i, in); box(p, p->l + c, p->t + i, p->r - c, p->t + i, key); }
    if (h < 2) return;
    for (i = 0; i <= h; i++) { a = xt - (xt - x) * i / h; box(p, a, y + i, a + k - 1, y + i, in); } box(p, xr - k, y, xr, y2, in); a = xt - (xt - x) * (h * 2 / 3) / h; box(p, a, y + h * 2 / 3, xr, y + h * 2 / 3 + (h > 10), in);
    box(p, x, y2, x + 2 * k, y2, in); box(p, xr - 2 * k + 1, y2, xr + k, y2, in);
}
static void button(struct pic *p)
{
    int i, a, c; UBYTE lt = p->lt, rb = p->rb, bg = p->bg;
    if (p->s->which == CHECKIMAGE) { box(p, p->l, p->t, p->r, p->b, bg); box(p, p->l, p->t, p->r - 1, p->t, lt); box(p, p->l, p->t, p->l, p->b, lt); box(p, p->l + 1, p->t, p->l + 1, p->b - 1, lt); box(p, p->l + 1, p->b, p->r, p->b, rb); box(p, p->r, p->t, p->r, p->b, rb); box(p, p->r - 1, p->t + 1, p->r - 1, p->b, rb);
        if (p->sel) check(p, p->l + p->w / 4, p->t + (p->h + 5) / 8, p->r - p->w / 4, p->b - (p->h + 5) / 8, p->s->text); return; }
    box(p, p->l, p->t, p->r, p->b, bg);                                                /* the round one */
    for (i = 0; i < p->h; i++) { a = i < p->h - 1 - i ? i : p->h - 1 - i; c = a * 5 >= p->h - 2 ? 0 : a ? p->w / 17 : p->w * 2 / 17; box(p, p->l + c, p->t + i, p->l + c + 1, p->t + i, lt); box(p, p->r - c - 1, p->t + i, p->r - c, p->t + i, rb); if (!i) box(p, p->l + c, p->t, p->r - c - 1, p->t, lt); else if (i == p->h - 1) box(p, p->l + c + 1, p->b, p->r - c, p->b, rb); }
    if (p->sel) for (i = 2; i < p->h - 2; i++) box(p, p->l + 4 + (i == 2 || i == p->h - 3), p->t + i, p->r - 4 - (i == 2 || i == p->h - 3), p->t + i, p->s->fill);
}

static BOOL sysnew(struct IntBase *ib, struct Image *im, struct sys *s, const struct TagItem *l)
{
    static const UBYTE w[3][8] = { { 24, 24, 18, 20, 0, 23 }, { 18, 18, 13, 15, 0, 17 }, { 24, 24, 18, 20, 0, 23 } }; static const UBYTE none[] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2 };
    struct DrawInfo *di = (struct DrawInfo *)GetTagData(SYSIA_DrawInfo, 0, l); struct TextFont *f; const UWORD *pens = (UWORD *)GetTagData(IA_Pens, 0, l); ULONG which = GetTagData(SYSIA_Which, ~0, l), size = GetTagData(SYSIA_Size, SYSISIZE_MEDRES, l); int i, n = 0, h = 11; UWORD pen[11], mask = di && di->dri_Depth < 8 ? (1 << di->dri_Depth) - 1 : 0xff;
    if (which == 4 || which > SDEPTHIMAGE && which < LEFTIMAGE || which > AMIGAKEY) return FALSE; if (size > 2) return FALSE;
    if (di) { if (!pens) { pens = di->dri_Pens; n = di->dri_NumPens; } } if (pens && !n) while (n < 11 && pens[n] != (UWORD)~0) n++; for (i = 0; i < 11; i++) pen[i] = (pens && i < n ? pens[i] : none[i]) & mask;
    s->which = which; s->size = size; s->flat = di && (di->dri_Depth == 1 || !(di->dri_Flags & DRIF_NEWLOOK)); s->shine = pen[SHINEPEN]; s->shadow = pen[SHADOWPEN]; s->fill = pen[FILLPEN]; s->back = pen[BACKGROUNDPEN]; s->text = pen[TEXTPEN]; s->detail = pen[BARDETAILPEN]; s->block = pen[BARBLOCKPEN];
    im->PlanePick = mask; s->ready = 0; im->PlaneOnOff = 0;
    if (which <= SDEPTHIMAGE && which != SIZEIMAGE) { im->Width = w[size][which]; im->Height = GetTagData(IA_Height, h, l); if (which <= ZOOMIMAGE) im->LeftEdge--; return TRUE; }     /* the title bar's: as high as they are asked to be */
    if (which == SIZEIMAGE) { im->Width = w[size][which]; im->Height = size == SYSISIZE_LOWRES ? 11 : 10; return TRUE; }
    if (which <= DOWNIMAGE) { BOOL side = which == LEFTIMAGE || which == RIGHTIMAGE; im->Width = size == SYSISIZE_HIRES ? 23 : side ? 16 : size ? 13 : 18; im->Height = size == SYSISIZE_HIRES ? 22 : side && !size ? 10 : 11; return TRUE; }
    i = which == CHECKIMAGE ? 26 : which == MXIMAGE ? 17 : which == MENUCHECK ? 15 : 23;
    if (which == MXIMAGE) h = 9; if (which >= MENUCHECK) { h = 8; f = (struct TextFont *)GetTagData(SYSIA_ReferenceFont, di ? (ULONG)di->dri_Font : 0, l); if (f && f->tf_Baseline > h) h = f->tf_Baseline; if (f) i = f->tf_XSize * (which == AMIGAKEY ? 2 : 1) + 7; }
    im->Width = GetTagData(IA_Width, i, l); im->Height = GetTagData(IA_Height, h, l); return TRUE;
}
/* the edges: as wide as the window's own lines, so that both make one picture */
static void edges(struct pic *p)
{
    const struct sys *s = p->s; BOOL high = s->which == UPIMAGE || s->which == DOWNIMAGE; box(p, p->l, p->t, p->r, p->b, p->bg); box(p, p->l, p->t, p->l, p->b, p->lt); box(p, p->l, p->t, p->r, p->t, p->lt); box(p, p->r, p->t + (high || s->which == SIZEIMAGE ? 0 : 1), p->r, p->b, p->rb); box(p, p->l + (high || s->which == CLOSEIMAGE ? 1 : 0), p->b, p->r, p->b, p->rb);
    if (high) { box(p, p->r, p->t, p->r, p->t, s->shadow); box(p, p->l, p->b, p->l, p->b, s->shine); }                       /* these belong to the neighbours: a click does not change them */
    if (s->which == CLOSEIMAGE) { box(p, p->r - 1, p->t + 1, p->r - 1, p->b - 1, p->rb); box(p, p->r, p->t, p->r, p->b - 1, s->shine); box(p, p->r, p->b, p->r, p->b, s->shadow); box(p, p->l, p->b, p->l, p->b, s->shine); }
    if (s->which <= ZOOMIMAGE) { box(p, p->l + 1, p->t + 1, p->l + 1, p->b - 1, p->lt); box(p, p->l, p->t, p->l, p->t, s->shine); box(p, p->l, p->t + 1, p->l, p->b, s->shadow); }
}
/* screens without DRIF_NEWLOOK, and those with one colour, where light and shadow are the same: a gadget has the window's fill colour while it is active and not clicked, and is drawn the other way
   round otherwise; a line in the background's colour or the fill colour parts it from its neighbour */
static void flat(struct pic *p, BOOL inactive)
{
    const struct sys *s = p->s; int q = s->which, l = p->l, t = p->t, r = p->r, b = p->b; UBYTE S = s->shine, K = s->shadow, F = s->fill, B = s->back, u = p->lt, d = p->rb; BOOL full = q == SDEPTHIMAGE ? p->sel : !p->sel && !inactive;
    p->bg = full ? q == SDEPTHIMAGE ? K : F : B; p->k = p->hi = full ? B : K; box(p, l, t, r, b, p->bg);
    switch (q) {
    case SDEPTHIMAGE: box(p, l, t, l, b, u); box(p, r, t, r, b, d); box(p, l, t, r, t, u); box(p, l, b, r, b, d); return;
    case DEPTHIMAGE: case ZOOMIMAGE: box(p, l, t, l, t, S); box(p, l, t + 1, l, b, inactive ? B : K); box(p, l + 1, t, r, t, u); box(p, l + 1, t + 1, l + 1, b - 1, inactive ? S : B); box(p, r, t + 1, r, b, d); box(p, l + 1, b, r, b, d); box(p, l, b, l, b, K); return;
    case SIZEIMAGE: box(p, l + 1, t, r - 1, t, inactive ? F : B); box(p, l, t + 1, l, b - 1, inactive ? F : B); box(p, l, t, l, t, S); box(p, r, t, r, b, K); box(p, l, b, r, b, K); return;
    case CLOSEIMAGE: box(p, l, t, r, t, u); box(p, l, t, l, b, u); box(p, l + 1, b, r, b, d); box(p, l, b, l, b, S); box(p, r, t, r, b, S); if (inactive) { box(p, r - 1, t + 1, r - 1, b - 1, K); box(p, r, t + 1, r, b - 1, B); } else if (!p->sel) box(p, r - 1, t + 1, r - 1, b - 1, B); box(p, r, b, r, b, K); return;
    case LEFTIMAGE: case RIGHTIMAGE: box(p, l, t, l, b, inactive ? F : B); box(p, r, t, r, b, inactive ? B : F); box(p, l, t, r, t, u); box(p, l, b, r, b, d); return;
    default: box(p, l, t, r, t, inactive ? F : B); box(p, l, b, r, b, inactive ? B : F); box(p, l, t, l, b, u); box(p, r, t, r, b, d); box(p, l, b, l, b, S); box(p, r, t, r, t, K); return;
    }
}
/* the whole image */
static void paint(struct pic *p, const struct sys *s, int l, int t, ULONG state)
{
    p->s = s; p->l = l; p->t = t; p->r = l + p->w - 1; p->b = t + p->h - 1; p->tx = s->size == SYSISIZE_LOWRES ? 1 : 2; p->sel = state == IDS_SELECTED;
    p->lt = p->sel ? s->shadow : s->shine; p->rb = p->sel ? s->shine : s->shadow; p->bg = state == IDS_INACTIVENORMAL ? s->back : s->fill;
    if (s->which >= MENUCHECK) { if (s->which == AMIGAKEY) akey(p); else { box(p, p->l, p->t, p->r, p->b, s->block); check(p, p->l, p->t, p->r, p->b, s->detail); } return; }
    if (s->which == SDEPTHIMAGE || s->which >= CHECKIMAGE) p->bg = s->back;
    if (s->which >= CHECKIMAGE) { if (s->which == CHECKIMAGE) { p->lt = s->shine; p->rb = s->shadow; } button(p); return; }
    if (s->which == SIZEIMAGE) { p->sel = FALSE; p->lt = s->shine; p->rb = s->shadow; }
    p->k = s->shadow; p->hi = state == IDS_INACTIVENORMAL && s->which != SDEPTHIMAGE ? p->bg : s->shine;
    if (s->flat) flat(p, state == IDS_INACTIVENORMAL); else edges(p);
    switch (s->which) { case DEPTHIMAGE: case SDEPTHIMAGE: depth(p); break; case ZOOMIMAGE: zoom(p); break; case CLOSEIMAGE: close(p); break; case SIZEIMAGE: corner(p); break; default: arrow(p); }
}
/* the picture made ready for the blitter, kept with the object from the first time it is drawn in a state: that costs a little chip memory, and a gadget is drawn several times as fast */
struct ready { struct ready *next; ULONG size; UWORD w, h; UBYTE state, pick, on, pad; };
#define KEEP 6                                  /* pictures per object: three states, and a change of size */
static void forget(struct IntBase *ib, struct sys *s) { struct ready *r; Forbid(); r = s->ready; s->ready = 0; Permit(); while (r) { struct ready *n = r->next; FreeMem(r, r->size); r = n; } }
static struct ready *make(struct IntBase *ib, struct sys *s, int w, int h, ULONG state)
{
    struct sys k = *s; UBYTE *pen = &k.shine, or = 0, and = 0xff; int i, j, n = 0, row = (w + 15 >> 4) * 2; ULONG size; struct ready *r; struct BitMap bm; struct RastPort rp; struct pic p;
    for (i = 0; i < 7; i++) { or |= pen[i]; and &= pen[i]; } or &= ~and; for (i = 0; i < 7; i++) { UBYTE c = 0; n = 0; for (j = 0; j < 8; j++) if (or >> j & 1) c |= (pen[i] >> j & 1) << n++; pen[i] = c; }        /* only the planes in which the pens differ */
    size = sizeof(*r) + (ULONG)row * h * n; if (!(r = AllocMem(size, MEMF_CHIP | MEMF_CLEAR))) return 0; r->size = size; r->w = w; r->h = h; r->state = state; r->pick = or; r->on = and; if (!n) return r;
    InitBitMap(&bm, n, row * 8, h); for (i = 0; i < n; i++) bm.Planes[i] = (UBYTE *)(r + 1) + (ULONG)row * h * i; InitRastPort(&rp); rp.BitMap = &bm; SetDrMd(&rp, JAM1); p.ib = ib; p.rp = &rp; p.w = w; p.h = h; paint(&p, &k, 0, 0, state); WaitBlit(); return r;
}
static struct ready *ready(struct IntBase *ib, struct sys *s, int w, int h, ULONG state)
{
    struct ready *r, *q; int n; for (r = s->ready, n = 0; r; r = r->next, n++) if (r->w == w && r->h == h && r->state == state) return r; if (n >= KEEP || !(r = make(ib, s, w, h, state))) return 0;
    Forbid(); for (q = s->ready; q && !(q->w == w && q->h == h && q->state == state); q = q->next); if (!q) { r->next = s->ready; s->ready = r; } Permit(); if (q) { FreeMem(r, r->size); r = q; } return r;             /* two tasks may draw it at once */
}
DISPATCHER(i_sys)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct sys *s; struct Image *im = (struct Image *)o, k; struct impDraw *d; struct ready *r; ULONG t; int x, y;
    switch (m[0]) {
    case OM_NEW: if (!(o = (Object *)super(cl, o, m))) return 0; if (sysnew(ib, (struct Image *)o, INST_DATA(cl, o), ((struct opSet *)m)->ops_AttrList)) return (ULONG)o; t = OM_DISPOSE; super(cl, o, &t); return 0;
    case OM_DISPOSE: forget(ib, INST_DATA(cl, o)); break;
    case OM_SET: forget(ib, INST_DATA(cl, o)); break;
    case IM_DRAW: case IM_DRAWFRAME:
        d = (struct impDraw *)m; s = INST_DATA(cl, o); if (im->Width <= 0 || im->Height <= 0) return TRUE; x = d->imp_Offset.X + im->LeftEdge; y = d->imp_Offset.Y + im->TopEdge; t = d->imp_State != IDS_SELECTED && d->imp_State != IDS_INACTIVENORMAL || s->which >= MENUCHECK ? 0 : d->imp_State;
        if (im->Width <= 128 && im->Height <= 128 && (r = ready(ib, s, im->Width, im->Height, t))) { k.LeftEdge = k.TopEdge = 0; k.Width = r->w; k.Height = r->h; k.Depth = 8; k.ImageData = (UWORD *)(r + 1); k.PlanePick = r->pick; k.PlaneOnOff = r->on; k.NextImage = 0; classic(ib, d->imp_RPort, &k, x, y); }
        else { struct RastPort c = *d->imp_RPort; struct pic p; c.Mask = 0xff; p.ib = ib; p.rp = &c; p.w = im->Width; p.h = im->Height; SetDrMd(&c, JAM1); SetAfPt(&c, NULL, 0); paint(&p, s, x, y, t); }             /* no memory, or as big as nobody needs it */
        return TRUE;
    }
    return super(cl, o, m);
}

/* what a pointer is made from; the sprite is made when a window gets it */
DISPATCHER(i_pointer)
{
    struct IntBase *ib = cl->cl_Dispatcher.h_Data; struct pointer *p; const struct TagItem *l;
    if (m[0] == OM_SET) return TRUE; if (m[0] != OM_NEW || !(o = (Object *)super(cl, o, m))) return m[0] == OM_NEW ? 0 : super(cl, o, m);
    p = INST_DATA(cl, o); l = ((struct opSet *)m)->ops_AttrList; p->bitmap = (struct BitMap *)GetTagData(POINTERA_BitMap, 0, l); p->x = GetTagData(POINTERA_XOffset, 0, l); p->y = GetTagData(POINTERA_YOffset, 0, l);
    p->words = GetTagData(POINTERA_WordWidth, 1, l); p->xres = GetTagData(POINTERA_XResolution, 0, l); p->yres = GetTagData(POINTERA_YResolution, 0, l); return (ULONG)o;
}
