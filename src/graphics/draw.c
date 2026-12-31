/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: lines, ellipses, filled areas, Flood */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include "graphics.h"
#include <inline/graphics.h>
#include "walk.h"

/* ---- lines ---- */
/* From x, y in max steps along the longer way; the other coordinate moves on min times, at step k it has done m(k) = floor((2 * k * min + max) / (2 * max)): what the blitter does by itself when
   a line is drawn whole. A piece in the middle starts with the numbers that it would have there, so a line has the same pixels however it is cut. */

static ULONG quot(ULONG a, UWORD b, UWORD *rest) { ULONG q = a; __asm("divu.w %1,%0" : "+d" (q) : "d" (b) : "cc"); if (rest) *rest = q >> 16; return (UWORD)q; }       /* if it is known to fit in 16 bits */
static UWORD moved(const struct Line *l, UWORD k) { UWORD r; ULONG q; if (!l->max) return 0; q = quot((ULONG)k * l->min, l->max, &r); return q + (r >= l->max - r); }
static LONG reach(const struct Line *l, UWORD m)        /* the first step with m(k) >= m; 0 < m <= min */
{
    ULONG a = (ULONG)m * l->max - (l->max + 1 >> 1); return l->max & 1 ? quot(a, l->min, 0) + 1 : quot(a + l->min - 1, l->min, 0);
}
static void setline(struct Line *l, WORD x, WORD y, WORD X, WORD Y)
{
    LONG dx = (LONG)X - x, dy = (LONG)Y - y; l->x = x; l->y = y; l->sx = l->sy = 1; if (dx < 0) dx = -dx, l->sx = -1; if (dy < 0) dy = -dy, l->sy = -1;
    l->steep = dy > dx; if (l->steep) l->max = dy, l->min = dx; else l->max = dx, l->min = dy; l->first = 0; l->dots = 0; l->cnt = 15; l->pat = 0xffff;
}
/* steps from to to, all in the piece: steps() in blitfast.S does what is one blit */
void stepsAny(register const struct Line *l R(a0), register const struct Part *p R(a1), register LONG x2 R(d0), register LONG x3 R(d1), register LONG x4 R(d2), register const UBYTE *terms R(a2), register struct GfxBase *x5 R(a6))
{
    struct GfxBase *GfxBase = x5; UWORD from = x2, to = x3; UBYTE todo = x4;
    volatile struct Custom *c = hw; struct BitMap *b = p->bm; ULONG k = from, end = to;
    while (k <= end) {
        UWORD m = k ? moved(l, k) : 0, n = end - k + 1, max = l->max, min = l->min, bpr = b->BytesPerRow, con0, con1, size, i; LONG e; WORD x, y; UBYTE **pl = b->Planes; const UBYTE *t = terms; UBYTE left = todo; LONG o;
        if (l->dots && !l->steep && k && moved(l, k - 1) == m) { if (m >= min) break; k = reach(l, m + 1); continue; }      /* this row had its dot, or would have it outside the piece */
        if (n > 1000) n = 1000;
        if (max > 8000) {                       /* too long for the blitter's 16 bits: one straight run after the other */
            if (m < min) { LONG next = reach(l, m + 1) - k; if (next < n) n = next; } max = n; min = 0; e = -2 * (LONG)max;
        } else if (!k) e = ((LONG)(min + min) - max) * 2; else e = 4 * (LONG)((ULONG)(UWORD)(k + 1) * min - (ULONG)m * max) - 2 * (LONG)max;
        if (l->steep) { y = l->y + (l->sy < 0 ? -(LONG)k : k); x = l->x + (l->sx < 0 ? -(LONG)m : m); con1 = (l->sx < 0 ? SUL : 0) | (l->sy < 0 ? AUL : 0); }
        else { x = l->x + (l->sx < 0 ? -(LONG)k : k); y = l->y + (l->sy < 0 ? -(LONG)m : m); con1 = SUD | (l->sy < 0 ? SUL : 0) | (l->sx < 0 ? AUL : 0); }
        x += p->x; y += p->y; o = ROW(y, bpr) + (x >> 4) * 2; con0 = x << 12 | SRCA | SRCC | DEST | 0x0a; con1 |= LINEMODE | (e < 0 ? SIGNFLAG : 0) | (l->dots ? ONEDOT : 0) | (UWORD)(l->cnt - k) << 12; size = n << 6 | 2;
        WAIT; c->bltafwm = c->bltalwm = 0xffff; c->bltamod = 4 * ((LONG)min - max); c->bltbmod = 4 * min; c->bltcmod = bpr; c->bltdmod = bpr;
        for (i = planes(b); i; i--, pl++, t++, left >>= 1) if (left & 1) {
            UBYTE *d = *pl + o; WAIT; c->bltcon1 = con1; c->bltcon0 = con0 | *t & 0xf0; c->bltadat = 0x8000; c->bltbdat = l->pat; c->bltapt = (APTR)e; c->bltcpt = d; c->bltdpt = d; c->bltsize = size;
        }
        k += n;
    }
}
/* what of the line lies in the piece */
static void within(struct GfxBase *GfxBase, const struct Line *l, const struct Part *p, UBYTE todo, const UBYTE *terms)
{
    LONG a, b, c, d; const Rect *q = &p->r; WORD x = l->x, y = l->y, X, Y;
    if (l->max < 1000) {                        /* wholly inside: nothing to work out */
        if (l->steep) X = l->sx > 0 ? x + l->min : x - l->min, Y = l->sy > 0 ? y + l->max : y - l->max; else X = l->sx > 0 ? x + l->max : x - l->max, Y = l->sy > 0 ? y + l->min : y - l->min;
        if (x >= q->MinX && x <= q->MaxX && y >= q->MinY && y <= q->MaxY && X >= q->MinX && X <= q->MaxX && Y >= q->MinY && Y <= q->MaxY) { if (l->first <= l->max) steps(l, p, l->first, l->max, todo, terms, GfxBase); return; }
    }
    /* along the longer way, the other way */
    if (l->sx > 0) a = (LONG)p->r.MinX - l->x, b = (LONG)p->r.MaxX - l->x; else a = (LONG)l->x - p->r.MaxX, b = (LONG)l->x - p->r.MinX;
    if (l->sy > 0) c = (LONG)p->r.MinY - l->y, d = (LONG)p->r.MaxY - l->y; else c = (LONG)l->y - p->r.MaxY, d = (LONG)l->y - p->r.MinY;
    if (l->steep) { LONG t = a; a = c; c = t; t = b; b = d; d = t; }
    if (d < 0 || c > l->min) return;
    if (c > 0 && (c = reach(l, c)) > a) a = c;
    if (d < l->min && (d = reach(l, d + 1) - 1) < b) b = d;
    if (a < l->first) a = l->first; if (b > l->max) b = l->max;
    if (a <= b) steps(l, p, a, b, todo, terms, GfxBase);
}
static void span(Rect *r, WORD x, WORD y, WORD X, WORD Y) { if (x < X) r->MinX = x, r->MaxX = X; else r->MinX = X, r->MaxX = x; if (y < Y) r->MinY = y, r->MaxY = Y; else r->MinY = Y, r->MaxY = y; }

static void dot(const struct Part *p, LONG x, LONG y, UBYTE todo, const UBYTE *t);
/* what g_Draw() in blitfast.S leaves: lines in several pieces, very long ones, COMPLEMENT without the first dot. 3.1 leaves nothing out: it draws that dot once more, as if the pattern were set there, and then the whole line */
void g_DrawAny(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register LONG x2 R(d1), register struct GfxBase *x3 R(a6))
{
    struct GfxBase *GfxBase = x3; struct RastPort *rp = x0; WORD X = x1, Y = x2; struct Walk w; struct Part p; struct Line l; BOOL flat, again;
    begin(&w, rp); setline(&l, rp->cp_x, rp->cp_y, X, Y); l.pat = rp->LinePtrn; l.cnt = rp->linpatcnt; l.dots = rp->Flags & ONE_DOT; again = (rp->DrawMode & (COMPLEMENT | JAM2)) == COMPLEMENT && !(rp->Flags & FRST_DOT);
    span(&w.all, l.x, l.y, X, Y); flat = !l.min && !l.steep && !again && !l.dots && l.pat == 0xffff && l.max > 15;
    OwnBlitter();
    while (part(&w, rp, &p)) { if (again) { WAIT; dot(&p, l.x, l.y, rp->Mask, rp->minterms); } if (!flat || !solid(GfxBase, &p, rp->Mask, rp->minterms)) within(GfxBase, &l, &p, rp->Mask, rp->minterms); }
    DisownBlitter();
    rp->cp_x = X; rp->cp_y = Y; rp->linpatcnt -= l.max; rp->Flags &= ~FRST_DOT;
    end(&w);
}
void g_PolyDraw(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register WORD *x2 R(a0), register struct GfxBase *x3 R(a6))
{
    struct GfxBase *GfxBase = x3; struct RastPort *rp = x0; WORD n = x1, *p = x2;
    for (; n > 0; n--, p += 2) Draw(rp, p[0], p[1]);
}

/* ---- ellipses ---- */
/* From the side to the top: of the three points that can be next the one that is off the ellipse the least, |b*b*x*x + a*a*y*y - a*a*b*b|. As 3.1's in all sizes tried */
struct Round { LONG x, y, b; BOOL small; long long e, ex, ey, ax, ay; LONG e_, ex_, ey_, ax_, ay_; };          /* e: how far off; ex, ey: what a step left or up changes; ax, ay: by how much those change. small: the ones in 32 bits */
static void setround(struct Round *r, UWORD a, UWORD b)
{
    r->x = a; r->y = 0; r->b = b;
    if ((r->small = a <= 400 && b <= 400)) { r->e_ = 0; r->ay_ = r->ey_ = (LONG)a * a; r->ax_ = (ULONG)b * b; r->ex_ = r->ax_ * (2 * (LONG)a - 1); r->ax_ += r->ax_; r->ay_ += r->ay_; return; }
    r->e = 0; r->ay = (ULONG)a * a; r->ey = r->ay; r->ax = (ULONG)b * b; r->ex = r->ax * (2 * (LONG)a - 1); r->ax += r->ax; r->ay += r->ay;
}
#define AWAY(v) ((v) < 0 ? -(v) : (v))
#define STEP(T, E, EX, EY, AX, AY) { T e = r->E + r->EY, g = r->E - r->EX, f = e - r->EX; \
    if (f < 0) { if (AWAY(e) <= AWAY(f)) left = FALSE; } else if (AWAY(g) <= AWAY(f)) up = FALSE; \
    if (up) { r->y++; r->E += r->EY; r->EY += r->AY; } \
    if (left) { r->x--; r->E -= r->EX; r->EX -= r->AX; } }
static BOOL next(struct Round *r)
{
    BOOL up = TRUE, left = TRUE;
    if (r->x <= 0) return ++r->y <= r->b;
    if (r->small) STEP(LONG, e_, ex_, ey_, ax_, ay_) else STEP(long long, e, ex, ey, ax, ay)
    return TRUE;
}
static void dot(const struct Part *p, LONG x, LONG y, UBYTE todo, const UBYTE *t)
{
    struct BitMap *b = p->bm; UBYTE **pl = b->Planes, bit; LONG o; WORD i;
    if (x < p->r.MinX || x > p->r.MaxX || y < p->r.MinY || y > p->r.MaxY) return;
    x += p->x; y += p->y; bit = 128 >> (x & 7); o = ROW(y, b->BytesPerRow) + (x >> 3);
    for (i = planes(b); i; i--, pl++, t++, todo >>= 1) if (todo & 1) { UBYTE *d = *pl + o; switch (*t & 0xc0) { case 0xc0: *d |= bit; break; case 0: *d &= ~bit; break; case 0x40: *d ^= bit; } }
}
/* all of it in the piece? */
static BOOL inside(const struct Part *p, LONG cx, LONG cy, LONG a, LONG b) { return cx - a >= p->r.MinX && cx + a <= p->r.MaxX && cy - b >= p->r.MinY && cy + b <= p->r.MaxY; }
static void ellipse(const struct Part *p, WORD cx, WORD cy, UWORD a, UWORD b, BOOL one, UBYTE todo, const UBYTE *t)
{
    struct Round r; LONG last = -1; BOOL whole = inside(p, cx, cy, a, b); setround(&r, a, b);
    do { if (one && (!r.x || r.y == last)) continue; last = r.y; if (whole && r.x && r.y) { dots(p, t, cx - r.x, cx + r.x, cy - r.y, cy + r.y, todo); continue; }
        dot(p, cx + r.x, cy + r.y, todo, t); if (r.x) dot(p, cx - r.x, cy + r.y, todo, t); if (r.y) { dot(p, cx + r.x, cy - r.y, todo, t); if (r.x) dot(p, cx - r.x, cy - r.y, todo, t); } } while (next(&r));
}
void g_DrawEllipse(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register LONG x2 R(d1), register LONG x3 R(d2), register LONG x4 R(d3), register struct GfxBase *x5 R(a6))
{
    struct GfxBase *GfxBase = x5; struct RastPort *rp = x0; WORD cx = x1, cy = x2, a = x3, b = x4; struct Walk w; struct Part p; LONG v;
    if (a < 0 || b < 0) return;
    /* a graphics card: Picasso96 leaves ellipses in windows to this function, and has WritePixel() for the dots, which is what 3.1 calls */
    if (PATCHED(0x144)) { struct Round r; LONG last = -1; setround(&r, a, b); do { if (rp->Flags & ONE_DOT && (!r.x || r.y == last)) continue; last = r.y; WritePixel(rp, cx + r.x, cy + r.y); if (r.x) WritePixel(rp, cx - r.x, cy + r.y); if (r.y) { WritePixel(rp, cx + r.x, cy - r.y); if (r.x) WritePixel(rp, cx - r.x, cy - r.y); } } while (next(&r)); return; }
#define EDGE(m, x) v = (x); w.all.m = v < -32768 ? -32768 : v > 32767 ? 32767 : v
    begin(&w, rp); EDGE(MinX, (LONG)cx - a); EDGE(MaxX, (LONG)cx + a); EDGE(MinY, (LONG)cy - b); EDGE(MaxY, (LONG)cy + b);
    OwnBlitter(); WaitBlit(); while (part(&w, rp, &p)) ellipse(&p, cx, cy, a, b, rp->Flags & ONE_DOT, rp->Mask, rp->minterms);
    DisownBlitter(); end(&w);
}

/* ---- areas ---- */
/* The list: points in VctrTbl, for each a byte in FlagTbl: 0 a polygon starts, 2 a line to here at the same height, 3 a line to here; an ellipse takes two, the corners of its box: 0x83 and 2; plus 4 if the outline was on */
static LONG add(struct AreaInfo *a, WORD x, WORD y, BYTE f)
{
    if (a->Count >= a->MaxCount) return -1;
    a->Count++; *a->VctrPtr++ = x; *a->VctrPtr++ = y; *a->FlagPtr++ = f; return 0;
}
static BOOL round_(const struct AreaInfo *a) { return a->Count > 1 && a->FlagPtr[-2] < 0; }      /* is the last one an ellipse? */
static LONG lineto(struct AreaInfo *a, WORD x, WORD y, UBYTE line) { return add(a, x, y, (a->Count && a->VctrPtr[-1] == y ? 2 : 3) | line); }
#define LINE(rp) ((rp)->Flags & AREAOUTLINE ? 4 : 0)
static LONG closed(struct AreaInfo *a, UBYTE line)
{
    if (a->Count && a->FlagPtr[-1] && !round_(a) && (a->VctrPtr[-2] != a->FirstX || a->VctrPtr[-1] != a->FirstY)) return lineto(a, a->FirstX, a->FirstY, line);
    return 0;
}
LONG g_AreaDraw(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register LONG x2 R(d1), register struct GfxBase *x3 R(a6)) { return lineto(x0->AreaInfo, x1, x2, LINE(x0)); }
LONG g_AreaMove(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register LONG x2 R(d1), register struct GfxBase *x3 R(a6))
{
    struct AreaInfo *a = x0->AreaInfo; WORD x = x1, y = x2;
    if (a->Count && !a->FlagPtr[-1]) { a->Count--; a->VctrPtr -= 2; a->FlagPtr--; }         /* a start with nothing after it */
    else if (closed(a, LINE(x0))) return -1;
    if (add(a, x, y, 0)) return -1;
    a->FirstX = x; a->FirstY = y; return 0;
}
LONG g_AreaEllipse(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register LONG x2 R(d1), register LONG x3 R(d2), register LONG x4 R(d3), register struct GfxBase *x5 R(a6))
{
    struct AreaInfo *a = x0->AreaInfo; WORD x = x1, y = x2, h = x3, v = x4;
    if (a->Count && !a->FlagPtr[-1]) { a->Count--; a->VctrPtr -= 2; a->FlagPtr--; }
    else if (closed(a, LINE(x0))) return -1;
    if (a->Count + 2 > a->MaxCount) return -1;
    add(a, x - h, y - v, 0x83 | LINE(x0)); return add(a, x + h, y + v, 2);
}
/* a one-plane bitmap in the TmpRas: rows y to Y of what begins at column x, a multiple of 16 */
static void tmp(struct Part *p, struct BitMap *b, struct TmpRas *t, WORD x, WORD y, WORD X, WORD Y, UWORD bpr)
{
    b->BytesPerRow = bpr; b->Rows = Y - y + 1; b->Depth = 1; b->Flags = 0; b->pad = 0; b->Planes[0] = (PLANEPTR)t->RasPtr; p->bm = b; p->r.MinX = x; p->r.MaxX = X; p->r.MinY = y; p->r.MaxY = Y; p->x = -(LONG)x; p->y = -(LONG)y;
}
/* from each pixel that is set to the next one in its row */
static void fill(struct GfxBase *GfxBase, struct BitMap *b)
{
    volatile struct Custom *c = hw; UWORD n = b->BytesPerRow >> 1, h = b->Rows; UBYTE *e = b->Planes[0] + ROW(h, n) * 2 - 2;
    WAIT;
    if (n < 64) { c->bltcon0 = SRCA | DEST | 0xf0; c->bltcon1 = FILL_OR | BLITREVERSE; c->bltafwm = c->bltalwm = 0xffff; c->bltamod = 0; c->bltdmod = 0; c->bltapt = e; c->bltdpt = e; c->bltsize = h << 6 | n; }
    else { UWORD *p = (UWORD *)e; for (; h; h--) { UWORD k, in = 0; for (k = n; k; k--, p--) { UWORD v = *p, x = v; x ^= x << 1; x ^= x << 2; x ^= x << 4; x ^= x << 8; if (in) x = ~x; *p = x | v; in = x >> 15; } } }
}
static const UBYTE flip = 0x50;
/* everything in the list; whole: it all lies in the piece. line 0 one pixel in each row for each side, to fill between them; else the outlines with this minterm */
static void shapes(struct GfxBase *GfxBase, const struct AreaInfo *a, struct Part *p, const UBYTE *line, BOOL whole)
{
    const WORD *v = a->VctrTbl; const BYTE *f = a->FlagTbl; WORD n = a->Count, x = 0, y = 0; struct Line l;
    for (; n > 0; n--, v += 2, f++) {
        if (*f < 0 && n > 1) { WORD cx = (LONG)v[0] + v[2] >> 1, cy = (LONG)v[1] + v[3] >> 1, h = v[2] - cx, i = v[3] - cy; struct Round r;
            n--; v += 2; f++; x = v[0]; y = v[1]; if (h < 0 || i < 0) continue; WAIT;
            if (line) { ellipse(p, cx, cy, h, i, FALSE, 1, line); continue; }
            setround(&r, h, i); { LONG last = -1; BOOL whole = inside(p, cx, cy, h, i); do if (r.y != last) { last = r.y; if (whole && r.x && r.y) dots(p, &flip, cx - r.x, cx + r.x, cy - r.y, cy + r.y, 1); else if (r.x) { dot(p, cx + r.x, cy + r.y, 1, &flip); dot(p, cx - r.x, cy + r.y, 1, &flip); if (r.y) { dot(p, cx + r.x, cy - r.y, 1, &flip); dot(p, cx - r.x, cy - r.y, 1, &flip); } } } while (next(&r)); }
            continue; }
        if (*f && whole && (!line && y == v[1] || side(p, line ? line : &flip, x, y, v[0], v[1], line != 0, GfxBase))) ;
        else if (*f) { setline(&l, x, y, v[0], v[1]);
            if (line) within(GfxBase, &l, p, 1, line);
            else if (y != v[1]) { struct Part q = *p; LONG top = (y < v[1] ? y : v[1]) + 1; if (top > q.r.MinY) q.r.MinY = top; l.dots = 1; if (top <= q.r.MaxY) within(GfxBase, &l, &q, 1, &flip); } }
        x = v[0]; y = v[1];
    }
}
/* what of the RastPort can be seen or is kept, in its coordinates */
static void reachable(struct GfxBase *GfxBase, struct RastPort *rp, Rect *r)
{
    struct Layer *l = rp->Layer; struct BitMap *b = rp->BitMap;
    if (l && !l->SuperBitMap) { r->MinX = l->Scroll_X; r->MinY = l->Scroll_Y; r->MaxX = r->MinX + l->bounds.MaxX - l->bounds.MinX; r->MaxY = r->MinY + l->bounds.MaxY - l->bounds.MinY; return; }
    if (l) b = l->SuperBitMap; r->MinX = r->MinY = 0; r->MaxX = GetBitMapAttr(b, BMA_WIDTH) - 1; r->MaxY = b->Rows - 1;
}
LONG g_AreaEnd(register struct RastPort *x0 R(a1), register struct GfxBase *x3 R(a6))
{
    struct GfxBase *GfxBase = x3; struct RastPort *rp = x0; struct AreaInfo *a = rp->AreaInfo; struct TmpRas *t = rp->TmpRas; LONG err = 0, rows; WORD i, y; Rect r, s; const WORD *v; UWORD bpr; struct Part p; struct BitMap b;
    static const UBYTE put = 0xf0, clear = 0; BOOL whole = TRUE, bare = rp->DrawMode == JAM1 && rp->AreaPtSz == 2 && !(rp->Flags & AREAOUTLINE);        /* 3.1 leaves out the edge then, also without a pattern */
    if (a->Count > 1) {
        err = closed(a, LINE(x0)); r.MinX = r.MinY = 32767; r.MaxX = r.MaxY = -32768;
        for (i = a->Count, v = a->VctrTbl; i; i--, v += 2) { if (v[0] < r.MinX) r.MinX = v[0]; if (v[0] > r.MaxX) r.MaxX = v[0]; if (v[1] < r.MinY) r.MinY = v[1]; if (v[1] > r.MaxY) r.MaxY = v[1]; }
        if (rp->Layer) ObtainSemaphore(&rp->Layer->Lock);
        reachable(GfxBase, rp, &s); if (s.MinY > r.MinY) r.MinY = s.MinY, whole = FALSE; if (s.MaxY < r.MaxY) r.MaxY = s.MaxY, whole = FALSE;
        r.MinX &= ~15; bpr = ((UWORD)(r.MaxX - r.MinX) >> 4) + 1 << 1; rows = !t ? 0 : t->Size / bpr; if (rows > 1000) rows = 1000; if (rows < 1) err = -1; if (rows < (LONG)r.MaxY - r.MinY + 1) whole = FALSE;
        if (rows > 0 && r.MinX <= s.MaxX && r.MaxX >= s.MinX) for (y = r.MinY; y <= r.MaxY; y += rows) {       /* as much at a time as the TmpRas has room for; 3.1 writes behind it */
            if (rows > (LONG)r.MaxY - y + 1) rows = (LONG)r.MaxY - y + 1;
            tmp(&p, &b, t, r.MinX, y, r.MaxX, y + rows - 1, bpr); BltClear(t->RasPtr, rows << 16 | bpr, 2);
            OwnBlitter(); shapes(GfxBase, a, &p, NULL, whole); fill(GfxBase, &b); shapes(GfxBase, a, &p, bare ? &clear : &put, whole); DisownBlitter();
            BltPattern(rp, (UBYTE *)t->RasPtr, r.MinX, y, r.MaxX, p.r.MaxY, bpr);
        }
        if (rp->Flags & AREAOUTLINE) { BYTE pen = rp->FgPen, mode = rp->DrawMode, cnt = rp->linpatcnt; UWORD pat = rp->LinePtrn; const BYTE *f = a->FlagTbl; WORD n;
            SetABPenDrMd(rp, rp->AOlPen, rp->BgPen, JAM1); rp->linpatcnt = cnt; rp->LinePtrn = -1;
            for (n = a->Count, v = a->VctrTbl; n > 0; n--, v += 2, f++) { if (*f < 0 && n > 1) { WORD cx = (LONG)v[0] + v[2] >> 1, cy = (LONG)v[1] + v[3] >> 1; if (*f & 4) DrawEllipse(rp, cx, cy, v[2] - cx, v[3] - cy); n--; v += 2; f++; } else if (*f & 4) Draw(rp, v[0], v[1]); else Move(rp, v[0], v[1]); }
            i = rp->linpatcnt; n = rp->Flags; SetABPenDrMd(rp, pen, rp->BgPen, mode); rp->linpatcnt = i; rp->Flags = n; rp->LinePtrn = pat; }
        if (rp->Layer) ReleaseSemaphore(&rp->Layer->Lock);
    }
    a->Count = 0; a->VctrPtr = a->VctrTbl; a->FlagPtr = a->FlagTbl; return err;
}

/* ---- Flood ---- */
/* s grows within m, sideways through the whole word */
static UWORD spread(UWORD s, UWORD m)
{
    UWORD p = m, u = s; u |= p & u << 1; p &= p << 1; u |= p & u << 2; p &= p << 2; u |= p & u << 4; p &= p << 4; u |= p & u << 8;
    p = m; s |= p & s >> 1; p &= p >> 1; s |= p & s >> 2; p &= p >> 2; s |= p & s >> 4; p &= p >> 4; return u | s | p & s >> 8;
}
/* a row: what it has, and what it gets from the one beside it. TRUE if there is more now */
static BOOL grow(UWORD *f, const UWORD *m, const UWORD *from, UWORD n, BOOL more)
{
    UWORD i, in = 0;
    for (i = 0; i < n; i++) { UWORD s = f[i], w = (s | from[i] | in) & m[i]; if (w != s && w != m[i]) w = spread(w, m[i]); if (w != s) { f[i] = w; more = TRUE; } in = w << 15; }
    if (more) for (in = 0, i = n; i--; ) { UWORD s = f[i], w = (s | in) & m[i]; if (w != s) f[i] = w = spread(w, m[i]); in = w >> 15; }
    return more;
}
LONG g_Flood(register struct RastPort *x0 R(a1), register ULONG x1 R(d2), register LONG x2 R(d0), register LONG x3 R(d1), register struct GfxBase *x4 R(a6))
{
    struct GfxBase *GfxBase = x4; struct RastPort *rp = x0; ULONG mode = x1; WORD x = x2, y = x3, i, h; struct TmpRas *t = rp->TmpRas; Rect r; UWORD n; ULONG words, size, k; UWORD *m, *f, *c; LONG done = FALSE; struct Walk w; struct Part p; struct Job j; ULONG pen;
    if (rp->Layer) ObtainSemaphore(&rp->Layer->Lock);
    reachable(GfxBase, rp, &r); if (x < r.MinX || x > r.MaxX || y < r.MinY || y > r.MaxY) goto out;
    pen = mode ? ReadPixel(rp, x, y) : (UBYTE)rp->AOlPen; if (pen == ~0UL) { done = TRUE; goto out; }        /* a hidden pixel */
    r.MinX &= ~15; n = (r.MaxX - r.MinX >> 4) + 1; h = r.MaxY - r.MinY + 1; words = ROW(n, h); size = words * 2; if (!t || t->Size < size || !(m = AllocMem(size * 2, MEMF_PUBLIC))) goto out;
    f = m + words; BltClear(t->RasPtr, (ULONG)h << 16 | n * 2, 2);
    /* a one for each pixel that has that colour */
    j.dmod = n * 2; j.down = j.tied = 0; j.a = 0xffff; w.all = r; OwnBlitter();
    for (k = !rp->Layer || !rp->Layer->SuperBitMap; k < 2; k++) for (begin(&w, rp); part(&w, rp, &p) || (end(&w), FALSE); ) {       /* the super bitmap first: what can be seen counts */
        if (k == w.super) continue;
        j.d = (UBYTE *)t->RasPtr + ROW(p.r.MinY - r.MinY, n * 2); j.dx = p.r.MinX - r.MinX; j.w = p.r.MaxX - p.r.MinX + 1; j.h = p.r.MaxY - p.r.MinY + 1; j.ready = 0; j.s = 0; j.b = 0xffff; j.term = 0xca; run(GfxBase, &j);
        j.ready = 0; j.sx = p.r.MinX + p.x; j.smod = p.bm->BytesPerRow;
        for (i = 0; i < planes(p.bm); i++) { j.s = p.bm->Planes[i] + ROW(p.r.MinY + p.y, p.bm->BytesPerRow); j.term = pen >> i & 1 ? 0x8a : 0x2a; j.ready = 0; run(GfxBase, &j); }
    }
    WaitBlit(); DisownBlitter();
    for (k = 0, c = (UWORD *)t->RasPtr; k < words; k++) { m[k] = mode ? c[k] : ~c[k]; f[k] = 0; }
    if (!mode) { UWORD last = 0xffff0000UL >> (r.MaxX - r.MinX & 15) + 1;      /* not 0xffff << (15 - ...): there gcc 6.5 forgets to load the constant */ for (i = 0; i < h; i++) m[ROW(i, n) + n - 1] &= last; }
    x -= r.MinX; y -= r.MinY; k = ROW(y, n); i = x >> 4; f[k + i] = 0x8000 >> (x & 15) & m[k + i];
    if (f[k + i]) {
        WORD lo = y, hi = y, q; BOOL more;
        f[k + i] = spread(f[k + i], m[k + i]); grow(f + k, m + k, f + k, n, TRUE);
        do { more = FALSE;
            for (q = lo; q < h; q++) { k = ROW(q, n); if (q > lo && grow(f + k, m + k, f + k - n, n, FALSE)) { more = TRUE; if (q > hi) hi = q; } else if (q > hi) break; }
            for (q = hi; q >= 0; q--) { k = ROW(q, n); if (q < hi && grow(f + k, m + k, f + k + n, n, FALSE)) { more = TRUE; if (q < lo) lo = q; } else if (q < lo) break; }
        } while (more);
        for (k = 0; k < words; k++) c[k] = f[k];
        BltPattern(rp, (UBYTE *)c, r.MinX, r.MinY, r.MaxX, r.MaxY, n * 2);
    }
    done = TRUE; FreeMem(m, size * 2);
out:
    if (rp->Layer) ReleaseSemaphore(&rp->Layer->Lock);
    return done;
}
