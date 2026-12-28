/* SPDX-License-Identifier: MPL-2.0 */
/* gadtools.library: what gadgets look like. Edges and texts are 3.1's to the point, the signs in cycle and arrow buttons are our own drawings */
#include "gadtools.h"

int t_len(const char *s) { const char *e = s; if (!s) return 0; while (*e) e++; return e - s; }
void t_box(G, struct RastPort *rp, int x, int y, int x2, int y2, int pen) { if (x2 < x || y2 < y) return; SetAPen(rp, pen); RectFill(rp, x, y, x2, y2); }
void t_ghost(G, struct RastPort *rp, int pen, int x, int y, int w, int h) { static const UWORD dots[] = { 0x4444, 0x1111 }; SetDrMd(rp, JAM1); SetAfPt(rp, dots, 1); t_box(gb, rp, x, y, x + w - 1, y + h - 1, pen); SetAfPt(rp, NULL, 0); }
/* how many letters fit in, from the start or from the end */
int t_fit(G, struct RastPort *rp, const char *s, int len, int w, BOOL back) { struct TextExtent e; if (len <= 0 || w <= 0) return 0; return TextFit(rp, back ? s + len - 1 : s, len, &e, NULL, back ? -1 : 1, w, 0x7fff); }

static void edge(G, struct RastPort *rp, int lt, int rb, BOOL thin, int x, int y, int w, int h)
{
    int r = x + w - 1, b = y + h - 1; t_box(gb, rp, x, y, r - 1, y, lt); t_box(gb, rp, x, y, x, b - thin, lt); if (!thin) t_box(gb, rp, x + 1, y + 1, x + 1, b - 1, lt); t_box(gb, rp, x + 1, b, r, b, rb); t_box(gb, rp, r, y + thin, r, b, rb); if (!thin) t_box(gb, rp, r - 1, y + 1, r - 1, b - 1, rb);
}
void t_bevel(G, struct RastPort *rp, const UWORD *pens, int type, BOOL sunk, int x, int y, int w, int h)
{
    int lt = pens[sunk ? SHADOWPEN : SHINEPEN], rb = pens[sunk ? SHINEPEN : SHADOWPEN]; if (w < 2 || h < 2) return; edge(gb, rp, lt, rb, !type, x, y, w, h);
    if (type == BBFT_RIDGE && w > 5 && h > 3) edge(gb, rp, rb, lt, 0, x + 2, y + 1, w - 4, h - 2); if (type == BBFT_ICONDROPBOX && w > 9 && h > 5) edge(gb, rp, rb, lt, 0, x + 4, y + 2, w - 8, h - 4);
}

/* a loop with an arrow head on its right side */
static void loop(G, struct RastPort *rp, int x, int y, int h, int pen)
{
    int t = y + 2, b = y + h - 3, m = (t + b) / 2, i; if (b < t + 3) return; t_box(gb, rp, x + 7, t, x + 13, t, pen); t_box(gb, rp, x + 7, b, x + 13, b, pen); t_box(gb, rp, x + 6, t + 1, x + 7, b - 1, pen); t_box(gb, rp, x + 13, t + 1, x + 14, m, pen);
    for (i = 0; i < 3 && m + i < b; i++) t_box(gb, rp, x + 11 + i, m + i, x + 16 - i, m + i, pen); if (b - 1 > m + 2) t_box(gb, rp, x + 13, b - 1, x + 14, b - 1, pen);
}
static void arrow(G, struct RastPort *rp, int type, int x, int y, int w, int h, int pen)
{
    int n = h - 4, i, d, a; if (n < 2) return; y += 2;
    if (type >= UP) { a = w / 2 - 5; for (i = 0; i < n; i++) { d = (type == UP ? i : n - 1 - i) * a / (n - 1); t_box(gb, rp, x + w / 2 - 1 - d, y + i, x + w / 2 - d, y + i, pen); t_box(gb, rp, x + w / 2 - 1 + d, y + i, x + w / 2 + d, y + i, pen); } return; }
    a = w / 2 - 3; for (i = 0; i < n; i++) { d = i < n / 2 ? n / 2 - 1 - i : i - (n + 1) / 2; d = n > 3 ? d * (a - 1) / (n / 2 - 1) : 0; if (type == LEFT) t_box(gb, rp, x + w / 2 - a / 2 - 1 + d, y + i, x + w / 2 - a / 2 + d, y + i, pen); else t_box(gb, rp, x + w / 2 + a / 2 - 1 - d, y + i, x + w / 2 + a / 2 - d, y + i, pen); }
}
/* one line in the middle of a box, with its underlined letter */
static void middle(G, struct RastPort *rp, struct TextFont *f, const char *s, int style, int under, int x, int y, int w, int h, int where, int pen)
{
    int n = t_len(s), tw, dx, dy; if (!n) return; SetFont(rp, f); SetSoftStyle(rp, style, 0xff); SetDrMd(rp, JAM1); SetAPen(rp, pen); tw = TextLength(rp, s, n); t_place(where, w, h, tw, f->tf_YSize, &dx, &dy); x += dx; y += dy + f->tf_Baseline; Move(rp, x, y); Text(rp, s, n); 
    if (under >= 0) { SetSoftStyle(rp, style | FSF_UNDERLINED, 0xff); Move(rp, x + t_width(gb, f, s, under), y); Text(rp, s + under, 1); }
}

struct Image *t_newimage(G, struct vi *vi, struct gt *gt, int type, int x, int y, int w, int h)
{
    struct Image *im = NewObjectA(gb->img, NULL, T(IA_Left, x, IA_Top, y, IA_Width, w, IA_Height, h)); struct img *i; if (!im) return NULL; i = INST_DATA(gb->img, im); i->vi = vi; i->gt = gt; i->type = type; im->PlanePick = im->PlaneOnOff = 0; if (type >= CYCLE) im->ImageData = (UWORD *)i; return im;
}
DISPATCHER(t_img)
{
    struct GB *gb = (struct GB *)cl->cl_UserData; struct impDraw *d = (struct impDraw *)m; struct Image *im = (struct Image *)o; struct img *i; struct RastPort rp; const UWORD *p; int x, y, w, h; BOOL sel;
    if (m[0] != IM_DRAW && m[0] != IM_DRAWFRAME) return super(cl, o, m);
    i = INST_DATA(cl, o); p = i->vi->pens; rp = *d->imp_RPort; SetDrMd(&rp, JAM1); SetAfPt(&rp, NULL, 0); rp.AreaPtSz = 0; x = d->imp_Offset.X + im->LeftEdge; y = d->imp_Offset.Y + im->TopEdge; w = im->Width; h = im->Height; if (m[0] == IM_DRAWFRAME) w = d->imp_Dimensions.Width, h = d->imp_Dimensions.Height; sel = d->imp_State == IDS_SELECTED || d->imp_State == IDS_INACTIVESELECTED;
    if (i->type < BUTTON) { t_bevel(gb, &rp, p, i->type == RIDGE ? BBFT_RIDGE : BBFT_BUTTON, i->type == SUNK, x, y, w, h); return TRUE; }
    t_box(gb, &rp, x + 2, y + 1, x + w - 3, y + h - 2, p[sel ? FILLPEN : BACKGROUNDPEN]); t_bevel(gb, &rp, p, BBFT_BUTTON, sel, x, y, w, h); { int pen = p[sel ? FILLTEXTPEN : TEXTPEN]; struct gt *t = i->gt;
    if (i->type == BUTTON) middle(gb, &rp, t->font, t->label, t->style, t->it[1].LeftEdge, x, y, w, h, t->where, t->where & 15 ? p[TEXTPEN] : pen);
    else if (i->type == CYCLE) { loop(gb, &rp, x, y, h, pen); t_box(gb, &rp, x + 20, y + 2, x + 20, y + h - 3, p[sel ? SHINEPEN : SHADOWPEN]); t_box(gb, &rp, x + 21, y + 2, x + 21, y + h - 3, p[sel ? SHADOWPEN : SHINEPEN]); if (t->u.y.labels && t->u.y.count) middle(gb, &rp, t->font, t->u.y.labels[t->u.y.active], t->style, -1, x + 22, y, w - 24, h, 0, pen); }
    else arrow(gb, &rp, i->type, x, y, w, h, pen); } return TRUE;
}
