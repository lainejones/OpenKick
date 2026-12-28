/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: regions. A region is a list of rectangles that do not overlap, relative to the region's bounds, which are the smallest box around them.
   Every call works out the new list first and swaps it in at the end: with too little memory the region stays as it was (3.1 left it half done). */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/regions.h>
#include "graphics.h"

typedef struct Rectangle Rect; typedef struct RegionRectangle RR;

static BOOL apart(const Rect *a, const Rect *b) { return a->MinX > b->MaxX || b->MinX > a->MaxX || a->MinY > b->MaxY || b->MinY > a->MaxY; }
static BOOL inside(const Rect *a, const Rect *b) { return a->MinX >= b->MinX && a->MaxX <= b->MaxX && a->MinY >= b->MinY && a->MaxY <= b->MaxY; }
static BOOL good(const Rect *r) { return r->MinX <= r->MaxX && r->MinY <= r->MaxY; }
static void move(Rect *r, WORD x, WORD y) { r->MinX += x; r->MaxX += x; r->MinY += y; r->MaxY += y; }      /* may wrap round: so does the way back */
static void cut(Rect *a, const Rect *b) { if (a->MinX < b->MinX) a->MinX = b->MinX; if (a->MinY < b->MinY) a->MinY = b->MinY; if (a->MaxX > b->MaxX) a->MaxX = b->MaxX; if (a->MaxY > b->MaxY) a->MaxY = b->MaxY; }

static void drop(RR *l) { RR *n; for (; l; l = n) { n = l->Next; FreeMem(l, sizeof(RR)); } }
static BOOL add(RR **l, const Rect *r) { RR *n = AllocMem(sizeof(RR), MEMF_PUBLIC); if (!n) return FALSE; n->bounds = *r; n->Next = *l; *l = n; return TRUE; }
/* a copy of the region's rectangles with their real places */
static BOOL load(const struct Region *g, RR **l)
{
    RR *q; Rect r;
    for (q = g->RegionRectangle; q; q = q->Next) { r = q->bounds; move(&r, g->bounds.MinX, g->bounds.MinY); if (!add(l, &r)) return FALSE; }
    return TRUE;
}
/* the list without r: what overlaps it leaves up to four pieces */
static BOOL minus(RR **l, const Rect *r)
{
    RR *q, *left = NULL, **p = l; Rect a, b;
    while ((q = *p)) {
        if (apart(&q->bounds, r)) { p = &q->Next; continue; }
        a = q->bounds; *p = q->Next; q->Next = left; left = q;                        /* its node is used again for the first piece */
#define PIECE(cond, set) if (cond) { b = a; set; if (left) { q = left; left = q->Next; q->bounds = b; q->Next = *l; if (p == l) p = &q->Next; *l = q; } else { q = *l; if (!add(l, &b)) return FALSE; if (p == l) p = &(*l)->Next; } }
        PIECE(a.MinY < r->MinY, (b.MaxY = r->MinY - 1, a.MinY = r->MinY))
        PIECE(a.MaxY > r->MaxY, (b.MinY = r->MaxY + 1, a.MaxY = r->MaxY))
        PIECE(a.MinX < r->MinX, b.MaxX = r->MinX - 1)
        PIECE(a.MaxX > r->MaxX, b.MinX = r->MaxX + 1)
    }
    drop(left); return TRUE;
}
static BOOL minuslist(RR **l, const RR *m) { for (; m; m = m->Next) if (!minus(l, &m->bounds)) return FALSE; return TRUE; }
/* Neighbours are not made into one: 3.1's layers.library loses parts of windows when the pieces are larger than 3.1's own (tests/laytest.py win with GFX=1) */
/* the list becomes the region's */
static LONG store(struct Region *g, RR *l, BOOL ok)
{
    RR *q, *back; Rect all;
    if (!ok) { drop(l); return FALSE; }
    drop(g->RegionRectangle); g->RegionRectangle = l; all.MinX = all.MinY = all.MaxX = all.MaxY = 0;
    if (l) {
        all = l->bounds;
        for (q = l->Next; q; q = q->Next) { if (q->bounds.MinX < all.MinX) all.MinX = q->bounds.MinX; if (q->bounds.MinY < all.MinY) all.MinY = q->bounds.MinY; if (q->bounds.MaxX > all.MaxX) all.MaxX = q->bounds.MaxX; if (q->bounds.MaxY > all.MaxY) all.MaxY = q->bounds.MaxY; }
        for (back = (RR *)&g->RegionRectangle, q = l; q; back = q, q = q->Next) { q->Prev = back; move(&q->bounds, -all.MinX, -all.MinY); }
    }
    g->bounds = all; return TRUE;
}

struct Region *g_NewRegion(void) { return AllocMem(sizeof(struct Region), MEMF_PUBLIC | MEMF_CLEAR); }
void g_ClearRegion(register struct Region *g R(a0)) { drop(g->RegionRectangle); g->RegionRectangle = NULL; g->bounds.MinX = g->bounds.MinY = g->bounds.MaxX = g->bounds.MaxY = 0; }
void g_DisposeRegion(register struct Region *g R(a0)) { drop(g->RegionRectangle); FreeMem(g, sizeof(struct Region)); }

LONG g_OrRectRegion(register struct Region *g R(a0), register const Rect *x0 R(a1))
{
    RR *l = NULL, *q; Rect r = *x0, s;
    if (!good(&r)) return TRUE;
    s = r; move(&s, -g->bounds.MinX, -g->bounds.MinY);
    if (g->RegionRectangle && inside(&r, &g->bounds)) for (q = g->RegionRectangle; q; q = q->Next) if (inside(&s, &q->bounds)) return TRUE;
    return store(g, l, load(g, &l) && minus(&l, &r) && add(&l, &r));
}
LONG g_ClearRectRegion(register struct Region *g R(a0), register const Rect *x0 R(a1))
{
    RR *l = NULL; Rect r = *x0;
    if (!g->RegionRectangle || !good(&r) || apart(&r, &g->bounds)) return TRUE;
    return store(g, l, load(g, &l) && minus(&l, &r));
}
LONG g_XorRectRegion(register struct Region *g R(a0), register const Rect *x0 R(a1))
{
    struct Region t; RR q; if (!good(x0)) return TRUE;
    t.bounds = *x0; t.RegionRectangle = &q; q.Next = NULL; q.bounds.MinX = q.bounds.MinY = 0; q.bounds.MaxX = x0->MaxX - x0->MinX; q.bounds.MaxY = x0->MaxY - x0->MinY;
    return g_XorRegionRegion(&t, g);
}
/* only makes smaller: needs no memory */
void g_AndRectRegion(register struct Region *g R(a0), register const Rect *x0 R(a1))
{
    RR *q, **p; Rect r = *x0;
    if (!g->RegionRectangle || inside(&g->bounds, &r)) return;
    for (p = &g->RegionRectangle; (q = *p); ) {
        move(&q->bounds, g->bounds.MinX, g->bounds.MinY);
        if (!good(&r) || apart(&q->bounds, &r)) { *p = q->Next; FreeMem(q, sizeof(RR)); } else { cut(&q->bounds, &r); p = &q->Next; }
    }
    q = g->RegionRectangle; g->RegionRectangle = NULL; store(g, q, TRUE);
}
LONG g_OrRegionRegion(register const struct Region *s R(a0), register struct Region *g R(a1))
{
    RR *l = NULL, *m = NULL, *q; BOOL ok;
    if (!s->RegionRectangle || s == g) return TRUE;
    ok = load(g, &l) && load(s, &m) && minuslist(&l, m);
    if (m) { for (q = m; q->Next; q = q->Next) ; q->Next = l; l = m; }
    return store(g, l, ok);
}
LONG g_XorRegionRegion(register const struct Region *s R(a0), register struct Region *g R(a1))
{
    RR *l = NULL, *m = NULL, *o = NULL, *q; BOOL ok;
    if (s == g) { g_ClearRegion(g); return TRUE; }
    ok = load(g, &l) && load(g, &o) && load(s, &m) && minuslist(&l, m) && minuslist(&m, o);
    drop(o); if (m) { for (q = m; q->Next; q = q->Next) ; q->Next = l; l = m; }
    return store(g, l, ok);
}
LONG g_AndRegionRegion(register const struct Region *s R(a0), register struct Region *g R(a1))
{
    RR *l = NULL, *a, *b; Rect r, t; BOOL ok = TRUE;
    if (s == g) return TRUE;
    for (a = g->RegionRectangle; a && ok; a = a->Next) {
        r = a->bounds; move(&r, g->bounds.MinX, g->bounds.MinY);
        for (b = s->RegionRectangle; b && ok; b = b->Next) { t = b->bounds; move(&t, s->bounds.MinX, s->bounds.MinY); if (!apart(&t, &r)) { cut(&t, &r); ok = add(&l, &t); } }
    }
    return store(g, l, ok);
}
