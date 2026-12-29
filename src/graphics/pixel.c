/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: single pixels, pixel arrays, scaling. Written from the autodocs and what 3.1's calls answer (docs/graphics.md) */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <graphics/scale.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include "graphics.h"
#include <inline/graphics.h>
#include "walk.h"
#define MUL(a, b) ((LONG)(WORD)(a) * (WORD)(b))
void p_in(register const UBYTE *c R(a0), register UBYTE *s R(a1), register LONG n R(d0), register LONG step R(d1), register LONG np R(d2));
void p_out(register const UBYTE *s R(a0), register UBYTE *c R(a1), register LONG n R(d0), register LONG step R(d1), register LONG np R(d2));
void p_map(register const UBYTE *s R(a0), register UBYTE *d R(a1), register const WORD *skip R(a2), register LONG n R(d0));
static LONG wide(const struct BitMap *b) { return (b->pad == 0x805c && b->Depth ? b->BytesPerRow / b->Depth : b->BytesPerRow) * 8; }

/* one row of pixels to planes in a strip and back; lead: bits of the first byte that are not ours */
#define ROOM 200
static void rowin(const UBYTE *c, UBYTE *s, WORD lead, WORD n, LONG step, LONG np)
{
    ULONG eight[2]; UBYTE *e = (UBYTE *)eight; WORD k, i;
    if (lead) { k = 8 - lead; if (k > n) k = n; n -= k; for (i = lead; k--; ) e[i++] = *c++; p_in(e, s++, 1, step, np); }
    if ((k = n >> 3)) { p_in(c, s, k, step, np); s += k; c += n & ~7; }
    if ((n &= 7)) { for (i = 0; n--; ) e[i++] = *c++; p_in(e, s, 1, step, np); }
}
static void rowout(const UBYTE *s, UBYTE *c, WORD lead, WORD n, LONG step, LONG np)
{
    ULONG eight[2]; UBYTE *e = (UBYTE *)eight; WORD k, i;
    if (lead) { k = 8 - lead; if (k > n) k = n; n -= k; p_out(s++, e, 1, step, np); for (i = lead; k--; ) *c++ = e[i++]; }
    if ((k = n >> 3)) { p_out(s, c, k, step, np); s += k; c += n & ~7; }
    if ((n &= 7)) { p_out(s, e, 1, step, np); for (i = 0; n--; ) *c++ = e[i++]; }
}
/* n x h pixels between an array and a bitmap, through a strip with the same place in a word as in the bitmap. Bits of mask that are 0: planes left alone */
static void carry(UBYTE *c, LONG mod, const struct BitMap *b, LONG x, LONG y, LONG n, LONG h, WORD np, UBYTE mask, BOOL in)
{
    ULONG room[ROOM]; WORD all = 4, bpr = b->BytesPerRow; if (np > 4) all = 8;
    while (n > 0) {
        WORD ph = x & 15, k = 384 - ph, row, fit, left = h; LONG Y = ROW(y, bpr); UBYTE *a = c; if (k > n) k = n; row = (ph + k + 31 >> 5) * 4; fit = (UWORD)(ROOM * 4 - 4) / (UWORD)(row * all);
        while (left > 0) {
            WORD r = fit, i, p; LONG step; UBYTE *s = (UBYTE *)room, m = mask; if (r > left) r = left; step = MUL(row, r);
            if (in) { s += ph >> 3; for (i = r; i--; s += row, a += mod) rowin(a, s, ph & 7, k, step, np); s = (UBYTE *)room; for (p = 0; p < np; p++, m >>= 1, s += step) if (m & 1) t_plane(s, row, ph, b->Planes[p] + Y, bpr, x, k, r, 3); }
            else { for (p = 0; p < all; p++, s += step) if (p < np) t_plane(b->Planes[p] + Y, bpr, x, s, row, ph, k, r, 3); else { ULONG *z = (ULONG *)s; for (i = step >> 2; i--; ) *z++ = 0; } s = (UBYTE *)room + (ph >> 3); for (i = r; i--; s += row, a += mod) rowout(s, a, ph & 7, k, step, np); }
            left -= r; Y += MUL(bpr, r);
        }
        c += k; x += k; n -= k;
    }
}
static void zero(UBYTE *a, LONG mod, LONG w, LONG h) { for (; h > 0; h--, a += mod) { UBYTE *p = a; LONG i; for (i = w; i--; ) *p++ = 0; } }
/* an array to a rectangle of a RastPort, or back. Hidden pixels that nobody keeps are read as 0. np: as many planes at the most */
static void block(struct GfxBase *GfxBase, struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, UBYTE *a, LONG mod, WORD np, BOOL in)
{
    struct Walk k; struct Part p; Rect all; struct BitMap *b; BOOL first = TRUE, any = TRUE; if (w <= 0 || h <= 0 || !np) return;
    all.MinX = x; all.MinY = y; { LONG e = 32767; if (w <= e - x) e = x + w - 1; all.MaxX = e; e = 32767; if (h <= e - y) e = y + h - 1; all.MaxY = e; } k.all = all; begin(&k, rp);
    b = k.l ? k.l->SuperBitMap : rp->BitMap; if (b) { Rect r; r.MinX = r.MinY = 0; r.MaxX = wide(b) - 1; r.MaxY = b->Rows ? b->Rows - 1 : 32767; any = cut(&k.all, &k.all, &r); }
    OwnBlitter(); WaitBlit();
    while (any && part(&k, rp, &p)) {
        WORD d = planes(p.bm); if (d > np) d = np; if (first && !in && (p.r.MinX != all.MinX || p.r.MaxX != all.MaxX || p.r.MinY != all.MinY || p.r.MaxY != all.MaxY)) zero(a, mod, w, h); first = FALSE;
        carry(a + (p.r.MinY - all.MinY) * mod + (p.r.MinX - all.MinX), mod, p.bm, p.r.MinX + p.x, p.r.MinY + p.y, p.r.MaxX - p.r.MinX + 1, p.r.MaxY - p.r.MinY + 1, d, rp->Mask, in);
    }
    DisownBlitter(); end(&k); if (first && !in) zero(a, mod, w, h);
}
LONG g_ReadPixelLine8(register struct RastPort *rp R(a0), register LONG x R(d0), register LONG y R(d1), register LONG n R(d2), register UBYTE *a R(a2), register struct RastPort *t R(a1), register struct GfxBase *x0 R(a6))
{ block(x0, rp, (WORD)x, (WORD)y, (UWORD)n, 1, a, 0, planes(t->BitMap), FALSE); return (UWORD)n; }
LONG g_WritePixelLine8(register struct RastPort *rp R(a0), register LONG x R(d0), register LONG y R(d1), register LONG n R(d2), register UBYTE *a R(a2), register struct RastPort *t R(a1), register struct GfxBase *x0 R(a6))
{ block(x0, rp, (WORD)x, (WORD)y, (UWORD)n, 1, a, 0, planes(t->BitMap), TRUE); return (UWORD)n; }
static LONG array(struct GfxBase *GfxBase, struct RastPort *rp, WORD x, WORD y, WORD X, WORD Y, UBYTE *a, struct RastPort *t, BOOL in)
{ LONG w = (LONG)X - x + 1, h = (LONG)Y - y + 1; if (w <= 0 || h <= 0) return 0; block(GfxBase, rp, x, y, w, h, a, w + 15 & ~15, planes(t->BitMap), in); return w * h; }
LONG g_ReadPixelArray8(register struct RastPort *rp R(a0), register LONG x R(d0), register LONG y R(d1), register LONG X R(d2), register LONG Y R(d3), register UBYTE *a R(a2), register struct RastPort *t R(a1), register struct GfxBase *x0 R(a6))
{
    struct GfxBase *GfxBase = x0; if (PATCHED(0x300)) { WORD w = X - x + 1, k = y; if (w > 0) for (; k <= (WORD)Y; k++, a += w + 15 & ~15) ReadPixelLine8(rp, x, k, w, a, t); return w > 0 && (WORD)Y >= (WORD)y ? w * ((WORD)Y - (WORD)y + 1L) : 0; }
    return array(x0, rp, x, y, X, Y, a, t, FALSE);
}
LONG g_WritePixelArray8(register struct RastPort *rp R(a0), register LONG x R(d0), register LONG y R(d1), register LONG X R(d2), register LONG Y R(d3), register UBYTE *a R(a2), register struct RastPort *t R(a1), register struct GfxBase *x0 R(a6))
{ return array(x0, rp, x, y, X, Y, a, t, TRUE); }
void g_WriteChunkyPixels(register struct RastPort *rp R(a0), register LONG x R(d0), register LONG y R(d1), register LONG X R(d2), register LONG Y R(d3), register const UBYTE *a R(a2), register LONG mod R(d4), register struct GfxBase *x0 R(a6))
{ block(x0, rp, (WORD)x, (WORD)y, (LONG)(WORD)X - (WORD)x + 1, (LONG)(WORD)Y - (WORD)y + 1, (UBYTE *)a, mod, 8, TRUE); }

/* pixel i of the result is source pixel (i * s + r) / d, r half of d if it gets smaller, half of s - 1 if not */
struct Step { UWORD whole, rest, d; LONG e; };          /* e: rest so far, at */
static void ratio(struct Step *t, UWORD s, UWORD d) { t->whole = s / d; t->rest = s % d; t->d = d; t->e = s > d ? d >> 1 : s - 1 >> 1; }
static UWORD next(struct Step *t) { UWORD n = t->whole; if ((t->e += t->rest) >= t->d) { t->e -= t->d; n++; } return n; }
void g_BitMapScale(register struct BitScaleArgs *x0 R(a0), register struct GfxBase *x1 R(a6))
{
    struct BitScaleArgs *q = x0; struct GfxBase *GfxBase = x1; const struct BitMap *a = q->bsa_SrcBitMap, *b = q->bsa_DestBitMap; UWORD xs = q->bsa_XSrcFactor, xd = q->bsa_XDestFactor, ys = q->bsa_YSrcFactor, yd = q->bsa_YDestFactor, sw = q->bsa_SrcWidth, w, h, j, rep; WORD np = planes(a), p; LONG sy, dy, i, size; UBYTE *from, *to; WORD *skip; struct Step t;
    q->bsa_DestWidth = w = ScalerDiv(sw, xd, xs); q->bsa_DestHeight = h = ScalerDiv(q->bsa_SrcHeight, yd, ys); if (!w || !h || !xd || !yd) return; if (np > planes(b)) np = planes(b);
    if (xs == xd && ys == yd) { BltBitMap((struct BitMap *)a, q->bsa_SrcX, q->bsa_SrcY, (struct BitMap *)b, q->bsa_DestX, q->bsa_DestY, w, h, 0xc0, 0xff, NULL); return; }
    size = (LONG)sw + 16 + 3 * (LONG)w; if (!(skip = AllocMem(size, MEMF_PUBLIC))) return; to = (UBYTE *)(skip + w); from = (UBYTE *)((ULONG)to + w + 1 & ~1);
    ratio(&t, xs, xd); for (i = 0; i < w; i++) skip[i] = next(&t);
    ratio(&t, ys, yd); sy = q->bsa_SrcY; dy = q->bsa_DestY;
    if (xs == xd) {                                 /* only up and down: whole rows by the blitter, as many at once as follow each other */
        for (j = h; j; ) { LONG y = sy; WORD n = 0; do { sy += next(&t); j--; n++; } while (j && sy == y + n); BltBitMap((struct BitMap *)a, q->bsa_SrcX, y, (struct BitMap *)b, q->bsa_DestX, dy, w, n, 0xc0, 0xff, NULL); dy += n;
            for (rep = 0; j && sy < y + n; rep++, j--) sy += next(&t); if (!rep) continue;
            OwnBlitter(); WaitBlit(); { LONG o = ROW(dy - 1, b->BytesPerRow); for (p = 0; p < np; p++) t_plane(b->Planes[p] + o, 0, q->bsa_DestX, b->Planes[p] + o + b->BytesPerRow, b->BytesPerRow, q->bsa_DestX, w, rep, 3); } DisownBlitter(); dy += rep; }
        FreeMem(skip, size); return;
    }
    for (j = h; j; ) {
        LONG y = sy, Y = dy; UBYTE *src = from; for (rep = 0; j && y == sy; rep++, j--) sy += next(&t);
        dy += rep; WaitBlit(); carry(src, 0, a, q->bsa_SrcX, y, sw, 1, np, 0xff, FALSE); p_map(from, to, skip, w); src = to;
        OwnBlitter(); WaitBlit(); carry(src, 0, b, q->bsa_DestX, Y, w, 1, np, 0xff, TRUE);
        if (rep > 1) { LONG o = ROW(Y, b->BytesPerRow); for (p = 0; p < np; p++) t_plane(b->Planes[p] + o, 0, q->bsa_DestX, b->Planes[p] + o + b->BytesPerRow, b->BytesPerRow, q->bsa_DestX, w, rep - 1, 3); }
        DisownBlitter();
    }
    FreeMem(skip, size);
}
