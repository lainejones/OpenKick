/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the blitter calls. Everything goes through run(): a rectangle, edges and pattern in A (never fetched), one source in B */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include "graphics.h"
#include <inline/graphics.h>
#include <inline/layers.h>
#include "walk.h"

/* the 68000 multiplies 16 bits */
static LONG times(LONG a, LONG b) { return a == (WORD)a && b == (WORD)b ? (LONG)(WORD)a * (WORD)b : a * b; }
#define USESB(t) ((t) >> 2 ^ (t)) & 0x33
#define USESC(t) ((t) >> 1 ^ (t)) & 0x55

void run(register struct GfxBase *GfxBase R(a6), register struct Job *j R(a0));
/* the first w pixels and the rest, the one on the side that the picture moves to first */
static void split(struct GfxBase *GfxBase, const struct Job *j, UWORD w, BOOL cross)
{
    struct Job p = *j; BOOL right = j->dx > j->sx; WORD i;
    for (i = 0; i < 2; i++) {
        if (right ^ i) { p.dx = j->dx + w; p.sx = j->sx + w; p.w = j->w - w; if (cross) p.down = 0; } else { p.dx = j->dx; p.sx = j->sx; p.w = w; if (cross) p.down = 1; }
        if (cross) p.tied = 1; p.ready = 0;
        run(GfxBase, &p);
    }
}
/* parameters in registers, few memory accesses: this is what a small fill or a character spends its time in */
static void __attribute__((noinline)) start(register struct Job *j R(a0), register UBYTE *d R(d0), register UBYTE *s R(d1), register struct GfxBase *GfxBase R(a6))
{
    volatile struct Custom *c = hw; UWORD a = j->a, con0 = j->con0; UBYTE t = j->term;
    if (a != 0xffff) { UWORD k = j->k; con0 |= SRCC; if (k) a = j->back ? a >> k | a << (16 - k) : a << k | a >> (16 - k); }
    if (!(con0 & SRCC)) { t = t & 0xf0 | t >> 4; if ((USESC(t))) con0 |= SRCC; }        /* A is 1 everywhere: no need to read what is lost */
    con0 |= t;
    (void)c->dmaconr; if (c->dmaconr & 0x4000) WaitBlit();      /* read twice: the first look can come too early */
    c->bltcon0 = con0; c->bltadat = a; if (s) c->bltbpt = s; else c->bltbdat = j->b;
    c->bltcpt = d; c->bltdpt = d;
    if ((a = j->size)) c->bltsize = a; else { c->bltsizv = j->rows; c->bltsizh = j->n & 2047; }
}
/* the next plane */
#define NEXT(j) if ((j)->ready) start(j, (j)->d + (j)->dp, (j)->s ? (j)->s + (j)->sp : 0, GfxBase); else run(GfxBase, j)
void run(register struct GfxBase *GfxBase R(a6), register struct Job *j R(a0))
{
    j->ready = 0;
    UWORD first = j->dx & 15, last = (j->dx + j->w - 1) & 15, n = (first + j->w - 1 >> 4) + 1, sf = j->sx & 15, sl = (j->sx + j->w - 1) & 15, con0 = 0, con1 = 0, k = 0, m1, m2, k1, cols, rows, big = GfxBase->ChipRevBits0 & 1;
    UBYTE *d = j->d + (j->dx >> 4) * 2, *s = j->s; BOOL down = j->down, more = FALSE; ULONG h = j->h, now; LONG dm = j->dmod, sm = j->smod;
    m1 = 0xffff >> first; m2 = 0xffff << (15 - last); k1 = last - first;
    if (s) {
        s += (j->sx >> 4) * 2;
        if (!j->tied) {
            down = first < sf && sl >= last;
            if (first < sf && sl < last && !(j->dx >> 4) && ((j->dx + j->w >> 4) + 1) * 2 >= (dm < 0 ? -dm : dm) && n > 2) { split(GfxBase, j, (n >> 1) * 16 - first, TRUE); return; }        /* else a word outside would be rewritten */
        }
        more = down ? sl < last : first < sf;
        if (more) {                             /* one word before the first one; the edge comes from shifting A, its first word is 0 */
            if ((n + 1) * 2 > (dm < 0 ? -dm : dm)) {    /* that word belongs to the next row, and its last write would come after our read */
                if (n > 2) { split(GfxBase, j, (n >> 1) * 16 - first, FALSE); return; }
                if (h > 1) { struct Job p = *j; ULONG i; p.ready = 0; if (!j->tied) { p.dmod = dm + dm; p.smod = sm + sm; p.h = h + 1 >> 1; run(GfxBase, &p); p.ready = 0; p.d = j->d + dm; p.s = j->s + sm; p.h = h >> 1; run(GfxBase, &p); return; }      /* every other row: then it belongs to nobody */ p.h = 1; for (i = 0; i < h; i++) { ULONG y = down ? h - 1 - i : i; p.d = j->d + y * dm; p.s = j->s + y * sm; run(GfxBase, &p); } return; }
            }
            if (last + 1 < first) { split(GfxBase, j, 16 - first, FALSE); return; }
            n++; m1 = 0; if (down) { k = 15 - last; m2 = k1 == 0xffff ? 0 : 0xffff >> (15 - k1); } else { k = first; m2 = k1 == 0xffff ? 0 : 0xffff << (15 - k1); }
        }
        con1 = (down ? sf - first : first - sf) << 12; con0 = SRCB | k << 12;
    } else down = FALSE;
    if (n > (cols = big ? 2048 : 63)) { split(GfxBase, j, (n >> 1) * 16 - first, FALSE); return; }
    if (down) {
        con1 |= BLITREVERSE; if (!more) { UWORD x = m1; m1 = m2; m2 = x; }
        d += times(h - 1, dm) + (first + j->w - 1 >> 4) * 2 + more * 2; if (s) s += times(h - 1, sm) + (sf + j->w - 1 >> 4) * 2;
        dm = -dm; sm = -sm;
    } else if (more) d -= 2;
    con0 |= DEST; if ((m1 & m2) != 0xffff) con0 |= SRCC;
    j->con0 = con0; j->n = n; j->k = k; j->back = down; j->b1 = s != 0; j->dp = d - j->d; j->sp = s ? s - j->s : 0;
    rows = big ? 32767 : 1023; more = h <= rows;                /* in one go: the other planes need less */
    (void)hw->dmaconr; if (hw->dmaconr & 0x4000) WaitBlit();
    hw->bltcon1 = con1; hw->bltafwm = m1; hw->bltalwm = m2; if (s) hw->bltbmod = (down ? -sm : sm) - n * 2; hw->bltcmod = (down ? -dm : dm) - n * 2; hw->bltdmod = (down ? -dm : dm) - n * 2;
    while (h) {
        now = h > rows ? rows : h; h -= now; j->rows = now; j->size = now < 1024 && n < 64 ? now << 6 | n : 0; start(j, d, s, GfxBase);
        if (h) { d += times(now, dm); if (s) s += times(now, sm); }
    }
    j->ready = more;
}

/* one tall blit does all planes */
static BOOL whole(const struct BitMap *b) { return b->pad == 0x805c; }
static LONG g_blt(struct GfxBase *GfxBase, const struct BitMap *s, LONG sx, LONG sy, struct BitMap *d, LONG dx, LONG dy, LONG w, LONG h, UBYTE minterm, UBYTE mask)
{
    struct Job j; LONG n = d->Depth, i, count = 0, row; BOOL useb;              /* LONG: with WORD gcc 6.5 takes planes[i] with a garbage upper half, tools/halfcheck.py */ UBYTE *p;
    if (w <= 0 || h <= 0) return 0;
    if (!(minterm & 0xf0) && whole(d)) s = d;                   /* clear: as 3.1, all planes of an interleaved bitmap, whatever the source has */
    if (s->Depth < n) n = s->Depth; if (n > 8) n = 8;
    j.term = minterm & 0xf0 | 0x0a; useb = USESB(minterm >> 4); j.a = 0xffff; j.dx = dx; j.sx = sx; j.w = w; j.h = h; j.down = j.tied = j.ready = 0;
    j.dmod = d->BytesPerRow; j.smod = s->BytesPerRow;
    for (i = 0; i < n && !(mask >> i & 1); i++) ;
    if (i < n && useb) { UBYTE *a = s->Planes[i], *b = d->Planes[i];     /* the same memory? */
        if (a && a != (UBYTE *)-1) { a += ROW(sy, j.smod); b += ROW(dy, j.dmod); if (a < b + ROW(h, j.dmod) && b < a + ROW(h, j.smod)) { j.tied = 1; j.down = b > a || b == a && dx > sx; } } }
    OwnBlitter();
    if (n > 1 && whole(d) && whole(s) && s->Depth == n && d->Depth == n && (mask & (1 << n) - 1) == (1 << n) - 1 && ROW(h, n) < 32768) {
        row = (UWORD)j.dmod / (UWORD)n; j.dmod = row; j.smod = (UWORD)j.smod / (UWORD)n; j.h = ROW(h, n); j.d = d->Planes[0] + ROW(dy, d->BytesPerRow); j.s = useb ? s->Planes[0] + ROW(sy, s->BytesPerRow) : 0; j.b = 0; run(GfxBase, &j); count = mask == 0xff ? 1 : n;       /* 3.1 counts blits */
    } else { LONG dy_ = ROW(dy, j.dmod), sy_ = ROW(sy, j.smod); UWORD a = dx & 15, b = sx & 15; UBYTE two = 0;
        /* a narrow, tightly packed target and a shift that needs a word more: every other row, then that word belongs to nobody at the time */
        if (useb && !j.tied && h > 1 && a < b && (b + w - 1 & 15) < (a + w - 1 & 15) && ((a + w - 1 >> 4) + 2) * 2 > j.dmod) { two = 1; j.dmod += j.dmod; j.smod += j.smod; j.h = h + 1 >> 1; }
    again: for (i = 0; i < n; i++) if (mask >> i & 1) {
        p = s->Planes[i]; j.b = p ? 0xffff : 0; j.d = d->Planes[i] + dy_; j.s = useb && p && p != (UBYTE *)-1 ? p + sy_ : 0; if (!j.s != !j.b1) j.ready = 0; NEXT(&j); if (two < 2) count++;
    } if (two == 1) { two = 2; dy_ += d->BytesPerRow; sy_ += s->BytesPerRow; j.h = h >> 1; j.ready = 0; goto again; } }
    DisownBlitter();
    return count;
}
/* everything that blitfast.S leaves */
LONG g_BlitAny(register const struct BitMap *x0 R(a0), register LONG x1 R(d0), register LONG x2 R(d1), register struct BitMap *x3 R(a1), register LONG x4 R(d2), register LONG x5 R(d3),
    register LONG x6 R(d4), register LONG x7 R(d5), register ULONG x8 R(d6), register ULONG x9 R(d7), register UWORD *temp R(a2), register struct GfxBase *g R(a6))
{
    return g_blt(g, x0, (WORD)x1, (WORD)x2, x3, (WORD)x4, (WORD)x5, (WORD)x6, (WORD)x7, x8, x9);
}

/* n words of value; the CPU has nothing to do with it, as programs count on */
void g_ClearAny(register UBYTE *x0 R(a1), register ULONG x1 R(d0), register ULONG x2 R(d1), register struct GfxBase *x3 R(a6))
{
    struct GfxBase *GfxBase = x3; struct Job j; ULONG n = x1, flags = x2; UBYTE *m = x0;
    if (!(flags & 2)) {                                                 /* so many bytes: one blit up to 2046, else 1024 rows, then what is left */
        n >>= 1; OwnBlitter();
        while (n) {
            UWORD w = 1, h = n; if (n >= 1024) { h = 1024; w = n >= 65536 ? 64 : (UWORD)n >> 10; }
            WAIT
            *(volatile ULONG *)&hw->bltcon0 = 0x01f00000; *(volatile ULONG *)&hw->bltafwm = ~0; hw->bltadat = flags & 4 ? flags >> 16 : 0; hw->bltdmod = 0; hw->bltdpt = m; hw->bltsize = h << 6 | w & 63;
            { ULONG c = (ULONG)w * h; n -= c; m += c * 2; }
        }
        if (flags & 1) WaitBlit(); DisownBlitter(); return;
    }
    j.s = 0; j.a = 0xffff; j.b = flags & 4 ? flags >> 16 : 0; j.term = 0xca; j.down = j.tied = j.ready = 0; j.dx = j.sx = 0; j.smod = 0; j.d = m;
    j.dmod = (UWORD)n & ~1; j.w = j.dmod * 8; j.h = n >> 16;
    OwnBlitter();
    if (j.w && j.h) run(GfxBase, &j);
    if (flags & 1) WaitBlit();
    DisownBlitter();
}

/* ---- RastPorts ---- */
/* the parts of a rectangle of a RastPort, one after the other: where they are, and what to add to get to the bitmap's coordinates */
BOOL cut(register Rect *t R(a0), register const Rect *a R(a1), register const Rect *b R(d0))
{
    t->MinX = a->MinX > b->MinX ? a->MinX : b->MinX; t->MinY = a->MinY > b->MinY ? a->MinY : b->MinY; t->MaxX = a->MaxX < b->MaxX ? a->MaxX : b->MaxX; t->MaxY = a->MaxY < b->MaxY ? a->MaxY : b->MaxY;
    return t->MinX <= t->MaxX && t->MinY <= t->MaxY;
}
void begin(register struct Walk *w R(a0), register struct RastPort *rp R(a1))
{
    struct Layer *l = rp->Layer;
    w->l = l; w->super = w->once = 0; if (l) { ObtainSemaphore(&l->Lock); w->c = l->ClipRect; w->ox = l->bounds.MinX - l->Scroll_X; w->oy = l->bounds.MinY - l->Scroll_Y; }
}
void end(register struct Walk *w R(a0)) { if (w->l) ReleaseSemaphore(&w->l->Lock); }
BOOL part(register struct Walk *w R(a0), register struct RastPort *rp R(a1), register struct Part *p R(d0))
{
    struct ClipRect *c; struct Layer *l = w->l;
    if (!l) { if (w->once) return FALSE; w->once = 1; p->r = w->all; p->bm = rp->BitMap; p->x = p->y = 0; p->end = 32767; return TRUE; }
    for (;;) {
        while ((c = w->c)) {
            w->c = c->Next;
            if (w->super) { if (cut(&p->r, &c->bounds, &w->all)) { p->bm = l->SuperBitMap; p->x = p->y = 0; p->end = c->bounds.MaxX; return TRUE; } continue; }
            if (c->obscured && !c->BitMap) continue;
            { WORD a, b, o = w->oy; a = c->bounds.MinY - o; if (a > w->all.MaxY) continue; b = c->bounds.MaxY - o; if (b < w->all.MinY) continue; p->r.MinY = a > w->all.MinY ? a : w->all.MinY; p->r.MaxY = b < w->all.MaxY ? b : w->all.MaxY;
              o = w->ox; a = c->bounds.MinX - o; if (a > w->all.MaxX) continue; b = c->bounds.MaxX - o; if (b < w->all.MinX) continue; p->r.MinX = a > w->all.MinX ? a : w->all.MinX; p->r.MaxX = b < w->all.MaxX ? b : w->all.MaxX; p->end = b; }
            if (c->BitMap) { p->bm = c->BitMap; p->x = w->ox - (c->bounds.MinX & ~15); p->y = w->oy - c->bounds.MinY; } else { p->bm = rp->BitMap; p->x = w->ox; p->y = w->oy; }
            return TRUE;
        }
        if (w->super || !l->SuperBitMap) return FALSE;
        w->super = 1; w->c = l->SuperClipRect;
    }
}

/* mask: one bit for each pixel, the first one for xl. As 3.1 to 3.2.3: a piece of the screen that has the whole width, and what a super bitmap keeps, is drawn in whole words, as many as lie between
   the words of xl and maxx; other pieces as they are. A mask that is just as wide as the words of the rectangle: exactly the rectangle. Not past the piece, where 3.1 writes into the next window. mask 0: all pixels */
void g_PatternAny(register struct RastPort *x0 R(a1), register UBYTE *x1 R(a0), register LONG x2 R(d0), register LONG x3 R(d1), register LONG x4 R(d2), register LONG x5 R(d3), register LONG x6 R(d4), register struct GfxBase *x7 R(a6))
{
    struct GfxBase *GfxBase = x7; struct RastPort *rp = x0; UBYTE *mask = x1, t, u; struct Walk w; struct Part p; struct Job j; WORD i, k, n, sz = rp->AreaPtrn ? rp->AreaPtSz : 0, r, q; UWORD ph, *pat, v, lg = sz < 0 ? -sz : sz; LONG bytes = (WORD)x6, dm, dy; ULONG h; UBYTE *mask1 = 0;
    w.all.MinX = x2; w.all.MinY = x3; w.all.MaxX = x4; w.all.MaxY = x5; if (w.all.MaxX < w.all.MinX || w.all.MaxY < w.all.MinY) return;
    ph = 1 << lg; begin(&w, rp); OwnBlitter(); j.down = j.tied = 0;
    while (part(&w, rp, &p)) {
        if (!mask && !rp->AreaPtrn && solid(GfxBase, &p, rp->Mask, rp->minterms)) continue;
        dm = p.bm->BytesPerRow; j.dx = p.r.MinX + p.x; j.w = p.r.MaxX - p.r.MinX + 1; h = p.r.MaxY - p.r.MinY + 1; r = p.x & 15; k = 0; j.sx = p.r.MinX - w.all.MinX;
        if (mask && bytes != ((w.all.MaxX + p.x >> 4) - (w.all.MinX + p.x >> 4) + 1) * 2 && (w.super || p.bm == rp->BitMap && p.r.MinX == w.all.MinX && p.r.MaxX == w.all.MaxX)) { LONG e = w.all.MinX + ((w.all.MaxX + p.x >> 4) - (w.all.MinX + p.x >> 4)) * 16 - 1; if (e > p.end) e = p.end; if (e < p.r.MinX) continue; j.w = e - p.r.MinX + 1; }
        n = planes(p.bm); dy = ROW(p.r.MinY + p.y, dm); if (mask) mask1 = mask + ROW(p.r.MinY - w.all.MinY, bytes); j.dmod = dm << lg; j.smod = bytes << lg;
        for (q = 0; q < ph && q < h; q++, dy += dm, mask1 += bytes) {
            j.h = h - q + ph - 1 >> lg; j.ready = 0; k = 0; v = 0xffff; pat = rp->AreaPtrn;
            if (pat && sz >= 0) { v = pat[p.r.MinY + q & ph - 1]; if (r) v = v >> r | v << (16 - r); }
            for (i = 0; i < n; i++) if (rp->Mask >> i & 1) {
                t = rp->minterms[i]; if (sz < 0) { v = pat[(p.r.MinY + q & ph - 1) + (k++ << lg)]; if (r) v = v >> r | v << (16 - r); }         /* k: planes that the mask leaves out have no pattern, as in 3.1 */
                j.d = p.bm->Planes[i] + dy;
                if (!mask) { j.s = 0; j.a = 0xffff; j.b = v; j.term = t & 0xf0 | 0x0a; if (j.term != 0xaa) { NEXT(&j); } continue; }
                j.s = mask1;
                /* A = where the pattern is 1: the mask in B takes the place of A; then where it is 0 */
                u = (t >> 6 & 3) << 6 | (t >> 2 & 3) << 4 | 0x0a; j.a = v; j.term = u; if (v && u != 0xaa) { NEXT(&j); }
                u = (t >> 4 & 3) << 6 | (t & 3) << 4 | 0x0a; j.a = ~v; j.term = u; if (j.a && u != 0xaa) { NEXT(&j); }
            }
        }
    }
    DisownBlitter(); end(&w);
}
void g_RectAny(register struct RastPort *x0 R(a1), register LONG x2 R(d0), register LONG x3 R(d1), register LONG x4 R(d2), register LONG x5 R(d3), register struct GfxBase *x7 R(a6))
{
    struct GfxBase *GfxBase = x7; struct RastPort *rp = x0; WORD x = x2, y = x3, X = x4, Y = x5;
    BltPattern(rp, NULL, x, y, X, Y, 0);
    if (rp->Flags & AREAOUTLINE) { UBYTE pen = rp->FgPen, mode = rp->DrawMode, cnt; UWORD flags; SetABPenDrMd(rp, rp->AOlPen, rp->BgPen, JAM1); Move(rp, x, y); Draw(rp, X, y); Draw(rp, X, Y); Draw(rp, x, Y); Draw(rp, x, y); cnt = rp->linpatcnt; flags = rp->Flags; SetABPenDrMd(rp, pen, rp->BgPen, mode); rp->linpatcnt = cnt; rp->Flags = flags; }
}
/* a piece of a template that needs more than one blit for a plane. arg: BltTemplate's registers, d0 to d7, a0, a1 */
void b_part(register const struct Part *p R(a0), register const LONG *arg R(a1), register struct GfxBase *x R(a6))
{
    struct GfxBase *GfxBase = x; const struct RastPort *rp = (const struct RastPort *)arg[9]; LONG mod = (WORD)arg[1], dy; struct Job j; WORD i, n;
    j.down = j.tied = j.ready = 0; j.a = 0xffff; j.smod = mod; j.dmod = p->bm->BytesPerRow; j.dx = p->r.MinX + p->x; j.sx = arg[0] + p->r.MinX - arg[2]; j.w = p->r.MaxX - p->r.MinX + 1; j.h = p->r.MaxY - p->r.MinY + 1;
    j.s = (UBYTE *)arg[8] + ROW(p->r.MinY - arg[3], mod); dy = ROW(p->r.MinY + p->y, j.dmod);
    for (i = 0, n = planes(p->bm); i < n; i++) if (rp->Mask >> i & 1) { j.term = rp->minterms[i] & 0xf0 | 0x0a; j.d = p->bm->Planes[i] + dy; if (j.term != 0xaa) { NEXT(&j); } }
}
LONG g_BltBitMapRastPort(register struct BitMap *x0 R(a0), register LONG x1 R(d0), register LONG x2 R(d1), register struct RastPort *x3 R(a1), register LONG x4 R(d2), register LONG x5 R(d3), register LONG x6 R(d4), register LONG x7 R(d5), register ULONG x8 R(d6), register struct GfxBase *x9 R(a6))
{
    struct GfxBase *GfxBase = x9; struct RastPort *rp = x3; struct BitMap *s = x0; WORD sx = x1, sy = x2; UBYTE term = x8; struct Walk w; struct Part p;
    w.all.MinX = x4; w.all.MinY = x5; if ((WORD)x6 <= 0 || (WORD)x7 <= 0) return TRUE; w.all.MaxX = (WORD)x4 + x6 - 1; w.all.MaxY = (WORD)x5 + x7 - 1; sx -= w.all.MinX; sy -= w.all.MinY;
    begin(&w, rp); while (part(&w, rp, &p)) BltBitMap(s, p.r.MinX + sx, p.r.MinY + sy, p.bm, p.r.MinX + p.x, p.r.MinY + p.y, p.r.MaxX - p.r.MinX + 1, p.r.MaxY - p.r.MinY + 1, term, rp->Mask, NULL);
    end(&w); return TRUE;
}
/* mask in A, source in B, what is there in C: one blit for each plane. The edges are cut in the mask, before it is shifted. FALSE: that cannot be done in one go */
static BOOL masked(struct GfxBase *GfxBase, const struct BitMap *s, UBYTE *mask, const struct Part *p, WORD sx, WORD sy, UBYTE todo)
{
    volatile struct Custom *c = hw; struct BitMap *b = p->bm; UWORD x = p->r.MinX + p->x, w = p->r.MaxX - p->r.MinX, h = p->r.MaxY - p->r.MinY + 1, first = x & 15, sf, sl, n, nd, k, m1, m2, con1 = 0, size; LONG so, dst, sm = s->BytesPerRow, dm = b->BytesPerRow, i, d; BOOL down = FALSE, set = FALSE;
    sx += p->r.MinX; sf = sx & 15; sl = sf + w & 15; n = (sf + w >> 4) + 1; nd = (first + w >> 4) + 1; m1 = 0xffff >> sf; m2 = 0xffff0000UL >> (sl + 1); so = ROW(p->r.MinY + sy, sm) + (sx >> 4) * 2; dst = ROW(p->r.MinY + p->y, dm) + (x >> 4) * 2;
    if (nd > n) { n = nd; k = first - sf; if (sl == 15) m2 = 0; else if (!sf) { down = TRUE; k = 16 - k; so -= 2; m1 = 0; } else return FALSE; }
    else if (first < sf) { if (nd < n && n * 2 > dm) return FALSE; /* the word more would be the next row's, not written yet */ down = TRUE; k = sf - first; } else k = first - sf;
    if (n > 63 || h > 1023) return FALSE;
    d = b->Depth; if (s->Depth < d) d = s->Depth; if (d > 8) d = 8;
    for (i = 0; i < d; i++) { UBYTE *u = b->Planes[i] + dst - 2, *e = u + ROW(h, dm) + 4, *q = s->Planes[i]; if (q && q != (UBYTE *)-1 && (q += so) < e && u < q + ROW(h, sm)) return FALSE; if (mask + so < e && u < mask + so + ROW(h, sm)) return FALSE; }
    if (down) { UWORD t = m1; m1 = m2; m2 = t; so += ROW(h - 1, sm) + (n - 1) * 2; dst += ROW(h - 1, dm) + (n - 1) * 2; con1 = BLITREVERSE; }
    k <<= 12; con1 |= k; k |= SRCA | SRCC | DEST | 0xca; size = h << 6 | n; mask += so; sm -= n * 2; dm -= n * 2;
    OwnBlitter();
    for (i = 0; i < d; i++) if (todo >> i & 1) { UBYTE *q = s->Planes[i], *u = b->Planes[i] + dst; WAIT
        if (!set) { set = TRUE; c->bltafwm = m1; c->bltalwm = m2; c->bltamod = sm; c->bltbmod = sm; c->bltcmod = dm; c->bltdmod = dm; }
        if (q && q != (UBYTE *)-1) { c->bltcon0 = k | SRCB; c->bltcon1 = con1; c->bltbpt = q + so; } else { c->bltcon0 = k; c->bltcon1 = con1 & 0xfff; c->bltbdat = q ? 0xffff : 0; }      /* no shift: the old word would come in from the side */
        c->bltapt = mask; c->bltcpt = u; c->bltdpt = u; c->bltsize = size; }
    DisownBlitter(); return TRUE;
}
/* minterm: bits 7 and 6 say what comes inside the mask, 5 and 4 outside: 0 the source inverted, 1 the background inverted, 2 the background, 3 the source. Three blits, as in 3.1: equal, the minterm with the mask, equal */
void g_BltMaskBitMapRastPort(register struct BitMap *x0 R(a0), register LONG x1 R(d0), register LONG x2 R(d1), register struct RastPort *x3 R(a1), register LONG x4 R(d2), register LONG x5 R(d3), register LONG x6 R(d4), register LONG x7 R(d5), register ULONG x8 R(d6), register UBYTE *xa R(a2), register struct GfxBase *x9 R(a6))
{
    struct GfxBase *GfxBase = x9; struct RastPort *rp = x3; struct BitMap *s = x0, m; WORD sx = x1, sy = x2, i, k, W, H; UBYTE term = x8; UBYTE *mask = xa; struct Walk w; struct Part p;
    w.all.MinX = x4; w.all.MinY = x5; if ((WORD)x6 <= 0 || (WORD)x7 <= 0) return; w.all.MaxX = (WORD)x4 + x6 - 1; w.all.MaxY = (WORD)x5 + x7 - 1; sx -= w.all.MinX; sy -= w.all.MinY;
    m = *s; m.pad = 0; for (i = 0; i < 8; i++) m.Planes[i] = mask;            /* with the source's BytesPerRow, all planes together if they are interleaved: up to 3.1 so, and programs allow for it */
    begin(&w, rp);
    while (part(&w, rp, &p)) if ((term & 0xf0) != 0xe0 || !masked(GfxBase, s, mask, &p, sx, sy, rp->Mask)) for (k = 0; k < 3; k++) {
        W = p.r.MaxX - p.r.MinX + 1; H = p.r.MaxY - p.r.MinY + 1;
        BltBitMap(k == 1 ? &m : s, p.r.MinX + sx, p.r.MinY + sy, p.bm, p.r.MinX + p.x, p.r.MinY + p.y, W, H, k == 1 ? term : 0x90, rp->Mask, NULL);
    }
    end(&w);
}
void g_SetRast(register struct RastPort *x0 R(a1), register ULONG x1 R(d0), register struct GfxBase *x2 R(a6))
{
    struct GfxBase *GfxBase = x2; struct RastPort *rp = x0; UBYTE pen = x1; struct Walk w; struct Part p; struct Job j; struct Layer *l = rp->Layer; WORD i, n; LONG dy; UBYTE terms[8];
    begin(&w, rp);
    if (!l) { struct BitMap *b = rp->BitMap; w.all.MinX = w.all.MinY = 0; w.all.MaxX = GetBitMapAttr(b, BMA_WIDTH) - 1; w.all.MaxY = b->Rows - 1; }
    else { w.all.MinX = w.all.MinY = -32768; w.all.MaxX = w.all.MaxY = 32767; }
    for (i = 0; i < 8; i++) terms[i] = pen >> i & 1 ? 0xf0 : 0;
    OwnBlitter(); j.s = 0; j.a = 0xffff; j.down = j.tied = 0; j.term = 0xca;
    while (part(&w, rp, &p)) {
        if (solid(GfxBase, &p, rp->Mask, terms)) continue;
        j.dmod = p.bm->BytesPerRow; j.dx = p.r.MinX + p.x; j.w = p.r.MaxX - p.r.MinX + 1; j.h = p.r.MaxY - p.r.MinY + 1; j.ready = 0; dy = ROW(p.r.MinY + p.y, j.dmod);
        for (i = 0, n = planes(p.bm); i < n; i++) if (rp->Mask >> i & 1) { j.b = pen >> i & 1 ? 0xffff : 0; j.d = p.bm->Planes[i] + dy; NEXT(&j); }
    }
    DisownBlitter(); end(&w);
}
void g_EraseRect(register struct RastPort *x0 R(a1), register LONG x2 R(d0), register LONG x3 R(d1), register LONG x4 R(d2), register LONG x5 R(d3), register struct GfxBase *x7 R(a6))
{
    struct GfxBase *GfxBase = x7; struct RastPort *rp = x0; Rect r;
    r.MinX = x2; r.MinY = x3; r.MaxX = x4; r.MaxY = x5;
    if (rp->Layer) { struct Library *LayersBase = (struct Library *)GfxBase->gb_LayersBase; DoHookClipRects(rp->Layer->BackFill, rp, &r); }
    else BltBitMap(rp->BitMap, r.MinX, r.MinY, rp->BitMap, r.MinX, r.MinY, r.MaxX - r.MinX + 1, r.MaxY - r.MinY + 1, 0, rp->Mask, NULL);
}

/* ---- from RastPort to RastPort ---- */
struct Piece { struct BitMap *s, *d; WORD sx, sy, dx, dy, w, h; };      /* s 0: done */
static BOOL meet(const struct Piece *a, const struct Piece *b)          /* does b write where a reads? */
{
    return a->s == b->d && a->sx < b->dx + b->w && b->dx < a->sx + a->w && a->sy < b->dy + b->h && b->dy < a->sy + a->h;
}
/* all pieces of dst's part of the rectangle that src has something for. Those are parts of one picture that moves by one distance, so there is always one that writes nowhere where another one still has to read */
static void move(struct GfxBase *GfxBase, struct RastPort *src, WORD x, WORD y, struct RastPort *dst, const Rect *r, UBYTE term, UBYTE mask)
{
    struct Walk w, v; struct Part p, q; struct Piece few[6], *all = few, *t; Rect c; UWORD n = 0, room = 6, i, k; struct Layer *l1 = src->Layer, *l2 = dst->Layer;
    if (l1 && l2 && l1 > l2) { ObtainSemaphore(&l2->Lock); begin(&w, src); begin(&v, dst); ReleaseSemaphore(&l2->Lock); } else { begin(&w, src); begin(&v, dst); }
again:
    n = 0; if (l2) v.c = l2->ClipRect; v.super = v.once = 0; v.all = *r;
    while (part(&v, dst, &p)) {
        w.all.MinX = p.r.MinX + x; w.all.MaxX = p.r.MaxX + x; w.all.MinY = p.r.MinY + y; w.all.MaxY = p.r.MaxY + y; if (l1) w.c = l1->ClipRect; w.super = w.once = 0;
        while (part(&w, src, &q)) {
            if (n < room) { c = q.r; t = all + n; t->s = q.bm; t->d = p.bm; t->sx = c.MinX + q.x; t->sy = c.MinY + q.y; t->dx = c.MinX - x + p.x; t->dy = c.MinY - y + p.y; t->w = c.MaxX - c.MinX + 1; t->h = c.MaxY - c.MinY + 1; }
            n++;
        }
    }
    if (n > room && all == few) { if ((t = AllocMem((ULONG)n * sizeof(*t), MEMF_PUBLIC))) { all = t; room = n; goto again; } }
    if (n > room) n = room;
    for (k = n; k; k--) {
        struct Piece *best = 0;
        for (t = all, i = n; i && !best; i--, t++) if (t->s) { struct Piece *u = all; UWORD m; for (m = n; m; m--, u++) if (u != t && u->s && meet(u, t)) break; if (!m) best = t; }
        if (!best) for (best = all; !best->s; best++) ;
        BltBitMap(best->s, best->sx, best->sy, best->d, best->dx, best->dy, best->w, best->h, term, mask, NULL); best->s = 0;
    }
    if (all != few) FreeMem(all, (ULONG)room * sizeof(*all));
    end(&v); end(&w);
}
void g_ClipBlit(register struct RastPort *x0 R(a0), register LONG x1 R(d0), register LONG x2 R(d1), register struct RastPort *x3 R(a1), register LONG x4 R(d2), register LONG x5 R(d3), register LONG x6 R(d4), register LONG x7 R(d5), register ULONG x8 R(d6), register struct GfxBase *x9 R(a6))
{
    struct RastPort *d = x3; Rect r; UBYTE term = x8;
    r.MinX = x4; r.MinY = x5; if ((WORD)x6 <= 0 || (WORD)x7 <= 0) return; r.MaxX = (WORD)x4 + x6 - 1; r.MaxY = (WORD)x5 + x7 - 1;
    move(x9, x0, (WORD)x1 - r.MinX, (WORD)x2 - r.MinY, d, &r, term, d->Mask);
}
/* a rectangle in the background pen, without changing the RastPort. FALSE: too large for one blit */
static BOOL blank(struct GfxBase *GfxBase, struct RastPort *rp, WORD x, WORD y, WORD X, WORD Y)
{
    struct Walk w; struct Part p; UBYTE t[8], b = rp->BgPen; WORD i;
    if (X - x > 960 || Y - y > 1000 || PATCHED(0x138)) return FALSE;
    if (x > X || y > Y) return TRUE;
    for (i = 0; i < 8; i++, b >>= 1) t[i] = b & 1 ? 0xf0 : 0;
    w.all.MinX = x; w.all.MinY = y; w.all.MaxX = X; w.all.MaxY = Y; begin(&w, rp); OwnBlitter(); while (part(&w, rp, &p)) solid(GfxBase, &p, rp->Mask, t); DisownBlitter(); end(&w); return TRUE;
}
static void vacated(struct GfxBase *GfxBase, struct RastPort *rp, WORD x, WORD y, WORD X, WORD Y, BOOL erase)
{
    struct Walk w; struct Part p;
    if (x > X || y > Y) return;
    if (erase && rp->Layer && rp->Layer->SuperBitMap) {         /* the hook is for EraseRect: as in 3.1, cleared here, and with the mask */
        begin(&w, rp); w.all.MinX = x; w.all.MinY = y; w.all.MaxX = X; w.all.MaxY = Y;
        while (part(&w, rp, &p)) BltBitMap(p.bm, p.r.MinX + p.x, p.r.MinY + p.y, p.bm, p.r.MinX + p.x, p.r.MinY + p.y, p.r.MaxX - p.r.MinX + 1, p.r.MaxY - p.r.MinY + 1, 0, rp->Mask, NULL);
        end(&w);
    } else if (erase) EraseRect(rp, x, y, X, Y);
    else if (!blank(GfxBase, rp, x, y, X, Y)) { BYTE pen = rp->FgPen; UBYTE mode = rp->DrawMode; UWORD *pat = rp->AreaPtrn; SetABPenDrMd(rp, rp->BgPen, rp->BgPen, JAM1); rp->AreaPtrn = NULL; BltPattern(rp, NULL, x, y, X, Y, 0); SetABPenDrMd(rp, pen, rp->BgPen, mode); rp->AreaPtrn = pat; }
}
/* the usual scroll: nothing hidden, one piece */
static BOOL simple(const struct RastPort *rp, WORD x, WORD y, WORD X, WORD Y, WORD *ox, WORD *oy)
{
    const struct Layer *l = rp->Layer; const struct ClipRect *c; WORD a, b; if (!l) { *ox = *oy = 0; return TRUE; }
    c = l->ClipRect; if (l->SuperBitMap || !c || c->Next || c->obscured) return FALSE;
    *ox = a = l->bounds.MinX - l->Scroll_X; *oy = b = l->bounds.MinY - l->Scroll_Y; return x + a >= c->bounds.MinX && X + a <= c->bounds.MaxX && y + b >= c->bounds.MinY && Y + b <= c->bounds.MaxY;
}
/* simple refresh: what became visible in r came from a hidden place dx, dy further, so it has to be drawn again */
static void hidden(struct GfxBase *GfxBase, struct Layer *l, const Rect *r, WORD dx, WORD dy)
{
    struct ClipRect *c, *v; struct Region *moved; Rect q, t; WORD ox = l->bounds.MinX - l->Scroll_X, oy = l->bounds.MinY - l->Scroll_Y;
    if (l->DamageList->RegionRectangle && (moved = NewRegion())) {          /* what is still to be drawn has moved as well */
        if (OrRegionRegion(l->DamageList, moved)) {
            q = *r; q.MinX += dx; q.MaxX += dx; q.MinY += dy; q.MaxY += dy; AndRectRegion(moved, &q); moved->bounds.MinX -= dx; moved->bounds.MaxX -= dx; moved->bounds.MinY -= dy; moved->bounds.MaxY -= dy;
            for (v = l->ClipRect; v; v = v->Next) if (!v->obscured) { struct RegionRectangle *m; t = v->bounds; t.MinX -= ox; t.MaxX -= ox; t.MinY -= oy; t.MaxY -= oy;
                for (m = moved->RegionRectangle; m; m = m->Next) { Rect u = m->bounds; u.MinX += moved->bounds.MinX; u.MaxX += moved->bounds.MinX; u.MinY += moved->bounds.MinY; u.MaxY += moved->bounds.MinY; if (cut(&u, &u, &t)) OrRectRegion(l->DamageList, &u); } }
        }
        DisposeRegion(moved);
    }
    for (c = l->ClipRect; c; c = c->Next) if (c->obscured && !c->BitMap) {
        q = c->bounds; q.MinX -= ox + dx; q.MaxX -= ox + dx; q.MinY -= oy + dy; q.MaxY -= oy + dy; if (!cut(&q, &q, r)) continue;
        for (v = l->ClipRect; v; v = v->Next) if (!v->obscured) { t = v->bounds; t.MinX -= ox; t.MaxX -= ox; t.MinY -= oy; t.MaxY -= oy; if (cut(&t, &t, &q) && OrRectRegion(l->DamageList, &t)) l->Flags |= LAYERREFRESH | LAYERIREFRESH | LAYERIREFRESH2; }
    }
}
static void scroll(struct GfxBase *GfxBase, struct RastPort *rp, WORD dx, WORD dy, WORD x, WORD y, WORD X, WORD Y, BOOL erase)
{
    struct Layer *l = rp->Layer; Rect r; LONG w, h; WORD ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy; WORD ox, oy;
    if ((!l || l->SuperBitMap) && (ax > X - x || ay > Y - y)) return;           /* further than the rectangle: 3.1 leaves it as it is, but not in simple and smart layers */
    if (l) { ObtainSemaphore(&l->Lock); w = l->Width; h = l->Height; if (l->SuperBitMap) { w = GetBitMapAttr(l->SuperBitMap, BMA_WIDTH); h = l->SuperBitMap->Rows; } }
    else { w = GetBitMapAttr(rp->BitMap, BMA_WIDTH); h = rp->BitMap->Rows; }
    if (X >= w) X = w - 1; if (Y >= h) Y = h - 1;
    if (x <= X && y <= Y && (dx || dy)) {
        {
            r.MinX = dx < 0 ? x + ax : x; r.MaxX = dx > 0 ? X - ax : X; r.MinY = dy < 0 ? y + ay : y; r.MaxY = dy > 0 ? Y - ay : Y;
            if (r.MinX > r.MaxX || r.MinY > r.MaxY) ; else if (simple(rp, x, y, X, Y, &ox, &oy)) BltBitMap(rp->BitMap, r.MinX + dx + ox, r.MinY + dy + oy, rp->BitMap, r.MinX + ox, r.MinY + oy, r.MaxX - r.MinX + 1, r.MaxY - r.MinY + 1, 0xc0, rp->Mask, NULL); else move(GfxBase, rp, dx, dy, rp, &r, 0xc0, rp->Mask);
            if (r.MinX <= r.MaxX && r.MinY <= r.MaxY && l && l->Flags & LAYERSIMPLE && l->DamageList) hidden(GfxBase, l, &r, dx, dy);
            if (ay > Y - y + 1) ay = Y - y + 1; if (ax > X - x + 1) ax = X - x + 1;            /* 3.1 clears past the rectangle */
            if (dy) vacated(GfxBase, rp, x, dy > 0 ? Y - ay + 1 : y, X, dy > 0 ? Y : y + ay - 1, erase);
            if (dx) vacated(GfxBase, rp, dx > 0 ? X - ax + 1 : x, y, dx > 0 ? X : x + ax - 1, Y, erase);
        }
    }
    if (l) ReleaseSemaphore(&l->Lock);
}
void g_ScrollRaster(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register LONG x2 R(d1), register LONG x3 R(d2), register LONG x4 R(d3), register LONG x5 R(d4), register LONG x6 R(d5), register struct GfxBase *x7 R(a6)) { scroll(x7, x0, x1, x2, x3, x4, x5, x6, FALSE); }
void g_ScrollRasterBF(register struct RastPort *x0 R(a1), register LONG x1 R(d0), register LONG x2 R(d1), register LONG x3 R(d2), register LONG x4 R(d3), register LONG x5 R(d4), register LONG x6 R(d5), register struct GfxBase *x7 R(a6)) { scroll(x7, x0, x1, x2, x3, x4, x5, x6, TRUE); }
