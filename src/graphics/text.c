/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: text and fonts. Written from the autodocs, graphics/text.h and what 3.1's calls answer (docs/graphics.md) */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/text.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include <utility/tagitem.h>
#include "graphics.h"
#include <inline/graphics.h>
#include "walk.h"

typedef struct TextFont Font; typedef struct TextFontExtension Ext;
#define MATCH 0x4e1b
#define SIMPLE 4                                   /* tfe_Flags0: no kerning, all letters as wide as tf_XSize */
#define EXT(f) ((Ext *)(f)->tf_Extension)
static BOOL extended(const Font *f) { Ext *x = EXT(f); return x && !((ULONG)x & 1) && TypeOfMem(x) && x->tfe_MatchWord == MATCH && x->tfe_BackPtr == f; }

/* the 68000's own instructions, where the numbers fit: the compiler calls a routine for LONGs */
#define MUL(a, b) ((LONG)(WORD)(a) * (WORD)(b))
static inline LONG over(ULONG a, UWORD b) { if (a < 0x8000) return (UWORD)a / b; return a / b; }
/* number of the letter in the tables */
#define GLYPH(f, c) ((c) < (f)->tf_LoChar || (c) > (f)->tf_HiChar ? (f)->tf_HiChar - (f)->tf_LoChar + 1 : (c) - (f)->tf_LoChar)

/* where a text reaches, from the position on: the pen's way counts as well as the letters */
struct Reach { LONG w, x0, x1; };
static LONG width(const struct RastPort *rp, const UBYTE *s, LONG n)
{
    const Font *f = rp->Font; const WORD *sp = f->tf_CharSpace, *ke = f->tf_CharKern; LONG w = 0; UWORD lo = f->tf_LoChar, hi = f->tf_HiChar;
    if (!sp && !ke) return MUL(n, f->tf_XSize + rp->TxSpacing);
    w = MUL(n, rp->TxSpacing); if (!sp) w += MUL(n, f->tf_XSize);
    while (n--) { UWORD c = *s++; LONG k = c < lo || c > hi ? hi - lo + 1 : c - lo; if (sp) w += sp[k]; if (ke) w += ke[k]; }
    return w;
}
/* one more letter */
static void more(struct Reach *e, const struct RastPort *rp, UWORD c)
{
    const Font *f = rp->Font; LONG k = GLYPH(f, c), a = e->w, z;
    if (a < e->x0) e->x0 = a; if (a - 1 > e->x1) e->x1 = a - 1;
    if (f->tf_CharKern) a += ((WORD *)f->tf_CharKern)[k]; z = a + ((UWORD *)f->tf_CharLoc)[2 * k + 1] - 1;
    if (a < e->x0) e->x0 = a; if (z > e->x1) e->x1 = z;
    a += f->tf_CharSpace ? ((WORD *)f->tf_CharSpace)[k] : (WORD)f->tf_XSize; e->w = a + rp->TxSpacing;
    if (e->w < e->x0) e->x0 = e->w; if (e->w - 1 > e->x1) e->x1 = e->w - 1;
}
/* bold and italic reach further */
static void styled(struct Reach *e, const struct RastPort *rp)
{
    const Font *f = rp->Font;
    if (rp->AlgoStyle & FSF_BOLD) e->x1 += f->tf_BoldSmear;
    if (rp->AlgoStyle & FSF_ITALIC) { e->x1 += f->tf_Baseline >> 1; e->x0 -= f->tf_YSize - f->tf_Baseline + 1 >> 1; }
}
static void reach(struct Reach *e, const struct RastPort *rp, const UBYTE *s, LONG n)
{
    const Font *f = rp->Font; e->w = e->x0 = 0; e->x1 = -1;
    if (!f->tf_CharSpace && !f->tf_CharKern && f->tf_XSize + rp->TxSpacing > 0) { if (n) { e->w = MUL(n, f->tf_XSize + rp->TxSpacing); e->x1 = e->w - 1; if (rp->TxSpacing < 0) e->x1 -= rp->TxSpacing; } }
    else {                                          /* as more(), without going back and forth */
        const WORD *sp = f->tf_CharSpace, *ke = f->tf_CharKern; const UWORD *loc = f->tf_CharLoc; LONG a = 0, x0 = 0, x1 = 0, gap = rp->TxSpacing, xs = f->tf_XSize; UWORD lo = f->tf_LoChar, span = f->tf_HiChar - lo;
        for (loc++; n--; ) {                        /* x1: one more than the last column */
            UWORD k = *s++; LONG z; k -= lo; if (k > span) k = span + 1;
            if (ke) { a += ke[k]; if (a < x0) x0 = a; } z = a + *(const UWORD *)((const UBYTE *)loc + ((ULONG)k << 2)); if (z > x1) x1 = z;
            if (sp) a += sp[k]; else a += xs; a += gap; if (a < x0) x0 = a; if (a > x1) x1 = a;
        }
        e->w = a; e->x0 = x0; e->x1 = x1 - 1;
    }
    styled(e, rp);
}
static void answer(struct TextExtent *t, const struct Reach *e, const Font *f) { if (!f) { t->te_Width = t->te_Height = t->te_Extent.MinX = t->te_Extent.MinY = 0; t->te_Extent.MaxX = t->te_Extent.MaxY = -1; return; } t->te_Width = e->w; t->te_Height = f->tf_YSize; t->te_Extent.MinX = e->x0; t->te_Extent.MaxX = e->x1; t->te_Extent.MinY = -f->tf_Baseline; t->te_Extent.MaxY = f->tf_YSize - f->tf_Baseline - 1; }

LONG g_TextLength(register struct RastPort *rp R(a1), register const UBYTE *s R(a0), register ULONG n R(d0)) { return (WORD)width(rp, s, (UWORD)n); }
LONG g_TextExtent(register struct RastPort *rp R(a1), register const UBYTE *s R(a0), register LONG n R(d0), register struct TextExtent *t R(a2))
{
    struct Reach e; reach(&e, rp, s, (UWORD)n); answer(t, &e, (UWORD)n ? rp->Font : NULL); return (WORD)e.w;
}
/* MaxX itself is already too far: so it is in 3.1 */
static BOOL fits(const struct Reach *a, LONG size, const struct TextExtent *c, LONG w) { return size <= w && !(c && (a->x0 < c->te_Extent.MinX || a->x1 >= c->te_Extent.MaxX || a->w > (WORD)c->te_Width)); }
/* direction -1: s is the last letter, the ones before it are added in front */
ULONG g_TextFit(register struct RastPort *x0 R(a1), register const UBYTE *x1 R(a0), register ULONG x2 R(d0), register struct TextExtent *x3 R(a2), register const struct TextExtent *x4 R(a3), register LONG x5 R(d1), register ULONG x6 R(d2), register ULONG x7 R(d3))
{
    struct RastPort *rp = x0; const UBYTE *s = x1; const Font *f = rp->Font; const struct TextExtent *c = x4; LONG n = (UWORD)x2, dir = (WORD)x5, w = (UWORD)x6, h = (UWORD)x7, k = 0, size = 0; BOOL simple; struct Reach e, a, ok; WORD y0 = -f->tf_Baseline, y1 = f->tf_YSize + y0 - 1; BOOL high;
    e.w = e.x0 = 0; e.x1 = -1; ok = e; styled(&ok, rp); high = n && f->tf_YSize <= h && !(c && (c->te_Extent.MinY > y0 || c->te_Extent.MaxY < y1)) && fits(&ok, 0, c, w);
    simple = extended(f) ? EXT(f)->tfe_Flags0 & SIMPLE : !f->tf_CharKern && !f->tf_CharSpace;
    if (n && simple && (a.w = f->tf_XSize + rp->TxSpacing) > 0) {      /* 3.1 calculates here; a box narrower than the slant alone is no limit at all */
        LONG room, wide = rp->TxSpacing < 0 ? -rp->TxSpacing : 0; room = w - (ok.x1 - ok.x0 + 1) - wide; high = f->tf_YSize <= h;
        if (c) { LONG m = c->te_Extent.MaxX - (ok.x1 + 1) - wide; if (m < room) room = m; if (c->te_Extent.MinY > y0 || c->te_Extent.MaxY < y1 || c->te_Extent.MinX > ok.x0) high = FALSE; }
        room = (UWORD)room; if (c && c->te_Width < room) room = c->te_Width; k = high ? over(room, a.w) : 0; if (k > n) k = n; if (c && c->te_Width < a.w) high = FALSE; ok.w = MUL(k, a.w); ok.x1 += ok.w + wide;
    } else if (high) for (; k < n; k++, s += dir) {
        if (dir >= 0) more(&e, rp, *s);
        else { LONG g = GLYPH(f, *s), q = f->tf_CharKern ? ((WORD *)f->tf_CharKern)[g] : 0, z = q + ((UWORD *)f->tf_CharLoc)[2 * g + 1] - 1, p = f->tf_XSize, left; if (f->tf_CharSpace) p = ((WORD *)f->tf_CharSpace)[g]; p += q + rp->TxSpacing; left = k && e.x0 + p < q ? e.x0 + p : q; size = e.x1 + 1 + p - (left < -1 ? left : -1); if (size < z + 1 - left) size = z + 1 - left; e.x0 += p; e.x1 += p; e.w += p; if (e.x0 > 0) e.x0 = 0; if (e.x1 < -1) e.x1 = -1; if (q < e.x0) e.x0 = q; if (e.x1 < z) e.x1 = z; }
        a = e; styled(&a, rp); if (dir >= 0 || simple) size = e.x1 - e.x0 + 1;        /* backwards 3.1 wants one more, but not for the first letter's own pixels */
        if (!fits(&a, size + a.x1 - a.x0 - (e.x1 - e.x0), c, w)) break; ok = a; }
    answer(x3, &ok, high ? f : NULL); return k;
}
void g_FontExtent(register const Font *f R(a0), register struct TextExtent *t R(a1))
{
    LONG k, n = f->tf_HiChar - f->tf_LoChar + 1, w = 0, x0 = 0, x1 = -1;
    for (k = 0; k < n; k++) { LONG a = f->tf_CharKern ? ((WORD *)f->tf_CharKern)[k] : 0, z = a + ((UWORD *)f->tf_CharLoc)[2 * k + 1] - 1, s = a + (f->tf_CharSpace ? ((WORD *)f->tf_CharSpace)[k] : (WORD)f->tf_XSize); if (a < x0) x0 = a; if (z > x1) x1 = z; if (f->tf_Flags & FPF_REVPATH ? s < w : s > w) w = s; }
    t->te_Width = w; t->te_Height = f->tf_YSize; t->te_Extent.MinX = x0; t->te_Extent.MaxX = x1; t->te_Extent.MinY = -f->tf_Baseline; t->te_Extent.MaxY = f->tf_YSize - f->tf_Baseline - 1;
}

/* ---- drawing: the letters are put together in a small buffer, then the processor brings them into the planes ---- */
enum { ROOM = 200 };                               /* longs: 80 letters of 8x8 and more; what does not fit comes in several strips. Callers have small stacks */
struct Strip { ULONG *buf; LONG x; WORD row; WORD y, h; };   /* x: the text's column in the first bit; y, h: which rows */

/* textfast.S */
void t_letter(register const UBYTE *s R(a0), register UBYTE *d R(a1), register LONG mod R(d0), register LONG row R(d1), register LONG h R(d2));
LONG t_run(register const UBYTE *s R(a0), register UBYTE *d R(a1), register const UBYTE *data R(a2), register const UWORD *loc R(a3), register LONG n R(d0), register LONG lo R(d1), register LONG span R(d2), register LONG mod R(d3), register LONG row R(d4), register LONG h R(d5));
void t_clear(register ULONG *q R(a0), register LONG n R(d0));
void t_slide(register ULONG *q R(a0), register LONG all R(d0), register LONG n R(d1), register LONG k R(d2));
void t_block(register const UBYTE *s R(a0), register UBYTE *d R(a1), register LONG smod R(d0), register LONG dmod R(d1), register LONG c R(d2), register LONG h R(d3), register LONG how R(d4));
void t_edge(register const UBYTE *s R(a0), register UBYTE *d R(a1), register LONG smod R(d0), register LONG dmod R(d1), register ULONG m R(d2), register LONG h R(d3), register LONG how R(d4));
void t_edgew(register const UBYTE *s R(a0), register UBYTE *d R(a1), register LONG smod R(d0), register LONG dmod R(d1), register ULONG m R(d2), register LONG h R(d3), register LONG how R(d4));
/* a piece of a letter: w bits from bit o on, to bit x of the strip */
static void piece(const UBYTE *s, LONG mod, LONG o, LONG w, UBYTE *d, LONG row, LONG x, LONG h)
{
    s += (o >> 4) * 2; o &= 15; d += (x >> 4) * 2; x &= 15;
    for (; w > 0; w -= 16, s += 2, d += 2) {
        ULONG m = (w >= 16 ? 0xffff0000UL : ~(0xffffffffUL >> w)) >> x; const UBYTE *p = s; UBYTE *q = d; WORD i = h, k = x - o;
        if (k >= 0) do { ULONG v = *(const ULONG *)p; p += mod; v >>= k; v &= m; *(ULONG *)q |= v; q += row; } while (--i);
        else { k = -k; do { ULONG v = *(const ULONG *)p; p += mod; v <<= k; v &= m; *(ULONG *)q |= v; q += row; } while (--i); }
    }
}
/* letters that are whole bytes, as topaz 8 */
static BOOL bytes(const Font *f, WORD step) { return !f->tf_CharSpace && !f->tf_CharKern && f->tf_XSize == 8 && step > 0 && !(step & 7); }
/* the letters that touch columns x..z of the text, upright, rows as the strip says */
static void letters(struct Strip *t, const struct RastPort *rp, const UBYTE *data, const UBYTE *s, LONG n, LONG x, LONG z)
{
    const Font *f = rp->Font; const WORD *sp = f->tf_CharSpace, *ke = f->tf_CharKern; const UWORD *loc = f->tf_CharLoc; LONG pen = 0, mod = f->tf_Modulo, i; UWORD lo = f->tf_LoChar, hi = f->tf_HiChar; WORD step = f->tf_XSize + rp->TxSpacing; BOOL even = bytes(f, step); 
    t_clear(t->buf, MUL(t->row >> 2, t->h));
    data += MUL(t->y, mod);
    if (!sp && !ke && step > 0 && x > 0) { i = over(x, step); if (i) { s += i; n -= i; pen = MUL(i, step); } }              /* nothing reaches out of its cell here */
    for (; n > 0; n--) {
        UWORD c = *s++; LONG k = c < lo || c > hi ? hi - lo + 1 : c - lo, a = pen, w, o; const UWORD *l = loc + 2 * k; o = l[0]; w = l[1];
        if (even && w == 8 && !(o & 7) && a >= t->x) {
            if (a > z) break; pen = a + step; t_letter(data + (o >> 3), (UBYTE *)t->buf + (a - t->x >> 3), mod, t->row, t->h);
            continue;
        }
        if (ke) a += ke[k]; pen = a + rp->TxSpacing; if (sp) pen += sp[k]; else pen += f->tf_XSize;
        if (a > z) { if (!sp && !ke && step > 0) break; continue; }
        if (a < x) { o += x - a; w -= x - a; a = x; } if (a + w - 1 > z) w = z - a + 1;
        if (w > 0) piece(data, mod, o, w, (UBYTE *)t->buf, t->row, a - t->x, t->h);
    }
}
/* a row of n longs moved by k pixels, to the right or (below 0) to the left. also: what was there stays */
static void slide(ULONG *q, WORD n, LONG k, BOOL also)
{
    WORD i, far = k >> 5, b = k & 31; ULONG v;
    if (!far && !also) { t_slide(q, n, n, b); return; }
    if (k >= 0) for (i = n - 1; i >= 0; i--) { v = i >= far ? q[i - far] >> b : 0; if (b && i > far) v |= q[i - far - 1] << (32 - b); q[i] = also ? q[i] | v : v; }
    else for (i = 0; i < n; i++) { v = i - far < n ? q[i - far] >> b : 0; if (b && i - far - 1 < n) v |= q[i - far - 1] << (32 - b); q[i] = v; }          /* far is below 0 */
}
/* bold, italic, and to its place in the words: k pixels to the right */
static void shape(struct Strip *t, const struct RastPort *rp, LONG k)
{
    const Font *f = rp->Font; UBYTE style = rp->AlgoStyle; ULONG *q = t->buf; WORD n = t->row >> 2, y;
    if (!(style & (FSF_BOLD | FSF_ITALIC))) { if (k) t_slide(q, MUL(n, t->h), n, k); return; }
    for (y = t->y; y < t->y + t->h; y++, q += n) { LONG m = k; if (style & FSF_ITALIC) { WORD v = f->tf_Baseline - y; m += v >> 1; } if (style & FSF_BOLD) slide(q, n, f->tf_BoldSmear, TRUE); if (m) slide(q, n, m, FALSE); }
}
/* a line below the letters, with a gap of one pixel beside each. The strip has a column more on both sides, unless the text ends there: x..z */
static void underline(struct Strip *t, LONG x, LONG z)
{
    ULONG *p = t->buf + (t->row >> 2) * (t->h - 1), prev = 0, v; LONG i, n = t->row >> 2, a = x - t->x, b = z - t->x;
    for (i = 0; i < n; i++, p++) { ULONG m = 0xffffffffUL, next = i + 1 < n ? p[1] : 0; v = *p; if (i == a >> 5) m >>= a & 31; else if (i < a >> 5) m = 0; if (i == b >> 5) m &= 0xffffffffUL << (~b & 31); else if (i > b >> 5) m = 0; *p = v | m & ~(v | v >> 1 | prev << 31 | v << 1 | next >> 31); prev = v; }
}
/* how a plane changes: by bits 7 to 4 of its minterm. low 2 bits: 0 or, 1 clear, 2 invert, 3 replace; 4 the letters inverted, 8 without the letters, 16 nothing to do */
static const UBYTE hows[16] = { 3 + 8, 16, 1, 3 + 4, 16, 2 + 8 + 4, 2, 16, 1 + 4, 2 + 4, 16, 0 + 4, 3, 16, 0, 3 + 8 + 4 };
/* w pixels from bit sx of s to bit dx of d; sx and dx have the same place in a word */
void t_plane(const UBYTE *s, LONG smod, LONG sx, UBYTE *d, LONG dmod, LONG dx, LONG w, LONG h, UBYTE how)
{
    LONG e = dx + w - 1; WORD n = (e >> 4) - (dx >> 4) + 1; ULONG a = 0xffffUL >> (dx & 15), z = 0xffffUL << (~e & 15) & 0xffff;
    s += (sx >> 4) * 2; d += (dx >> 4) * 2;
    if (n == 1) { t_edgew(s, d, smod, dmod, a & z, h, how); return; }
    if (n == 2) { t_edge(s, d, smod, dmod, a << 16 | z, h, how); return; }
    if ((ULONG)d & 2) { t_edgew(s, d, smod, dmod, a, h, how); s += 2; d += 2; n--; a = 0xffff; }
    if (n > 5) { WORD c; if (a != 0xffff) { t_edge(s, d, smod, dmod, a << 16 | 0xffff, h, how); s += 4; d += 4; n -= 2; a = 0xffff; } c = n - (z != 0xffff) >> 1; t_block(s, d, smod - c * 4, dmod - c * 4, c, h, how); s += c * 4; d += c * 4; n -= c * 2; }
    while (n > 1) { ULONG m = a << 16 | (n == 2 ? z : 0xffff); t_edge(s, d, smod, dmod, m, h, how); s += 4; d += 4; n -= 2; a = 0xffff; }
    if (n) t_edgew(s, d, smod, dmod, z, h, how);
}
/* pixels in a row */
static LONG wide(const struct BitMap *b) { return (b->pad == 0x805c && b->Depth ? b->BytesPerRow / b->Depth : b->BytesPerRow) * 8; }
/* a colour font: d strips, one after the other, become what the planes get; the letter's colour ctf_FgColor becomes the pen. Behind them: where that is, and where there is any colour */
static void colours(struct Strip *t, const struct RastPort *rp, LONG d, BOOL line, LONG x, LONG z)
{
    const struct ColorTextFont *f = (const struct ColorTextFont *)rp->Font; LONG n = (t->row >> 2) * t->h, i; ULONG *p = t->buf, k; LONG np = planes(rp->BitMap), see; UBYTE g = f->ctf_FgColor, pen = rp->FgPen; BOOL map, not = rp->DrawMode & INVERSVID;
    map = f->ctf_Flags & CTF_MAPCOLOR && g >= f->ctf_Low && g <= f->ctf_High && !((g & (1 << np) - 1) >> d);
    see = map && d > np ? d : np;                   /* the planes that decide whether a pixel has colour 0 */
    if (line) {                                     /* below the letters of all colours, in the pen's */
        ULONG *all = p + (d + 1) * n, *q = p; for (k = 0; k < n; k++) all[k] = 0; for (i = 0; i < d && i < see; i++) for (k = 0; k < n; k++) all[k] |= *q++;
        t->buf = all; underline(t, x, z); t->buf = p;
    }
    for (k = n; k--; p++) {
        ULONG m = map ? ~0UL : 0, any = 0, *q = p + (d + 1) * n, u = 0; if (line) { u = *q; for (i = 0, q = p; i < d && i < see; i++, q += n) u &= ~*q; } for (i = 0, q = p; i < d; i++, q += n) m &= g >> i & 1 ? *q : ~*q;
        m |= u;
        for (i = 0, q = p; i < d; i++, q += n) { *q &= ~m; if (pen >> i & 1) *q |= m; if (i < see) any |= not ? ~*q : *q; }
        q[0] = m; if (see > d) { ULONG v = (pen & (1 << see) - 1) >> d; if (!not) { if (v) any |= m; } else any |= v == (1 << see - d) - 1 ? ~m : ~0UL; }
        if (!not && !g && !(pen & (1 << np) - 1)) any &= ~(m & ~u);          /* nothing mapped to nothing that can be seen */
        if (not && d > np && g == (1 << np) - 1) any |= m & ~u;              /* the same for inverse text */
        q[n] = any;
    }
}
/* the everyday case by a short way: letters of 8 pixels without styles, as many as fit into the strip */
static BOOL quick(struct GfxBase *GfxBase, struct RastPort *rp, const UBYTE *str, WORD n)
{
    const Font *f = rp->Font; struct Layer *l = rp->Layer; WORD h = f->tf_YSize, len = n * 8, cx = rp->cp_x, ph, row; struct Walk w; struct Part p; ULONG room[ROOM]; WORD i, top;
    if (n > ROOM / 2 || l && l->SuperBitMap) return FALSE;
    row = (len + 15 + 31 >> 5) * 4; if (MUL(row, h) > ROOM * 4 - 4) return FALSE;
    ph = cx; if (l) ph += l->bounds.MinX - l->Scroll_X; ph &= 15;
    t_clear(room, MUL(row >> 2, h)); if (!t_run(str, (UBYTE *)room + (ph >> 3), f->tf_CharData, f->tf_CharLoc, n, f->tf_LoChar, f->tf_HiChar - f->tf_LoChar, f->tf_Modulo, row, h)) return FALSE;
    top = rp->cp_y - f->tf_Baseline; rp->cp_x = cx + len;
    if (ph & 7) t_slide(room, MUL(row >> 2, h), row >> 2, ph & 7);
    w.all.MinX = cx; w.all.MaxX = cx + len - 1; w.all.MinY = top; w.all.MaxY = top + h - 1;
    begin(&w, rp); if (!l) { LONG W = wide(rp->BitMap) - 1; if (cx < 0) w.all.MinX = 0; if (w.all.MaxX > W) w.all.MaxX = W; }
    if (w.all.MinX <= w.all.MaxX) {
        OwnBlitter(); WaitBlit();
        while (part(&w, rp, &p)) {
            WORD dx = p.r.MinX + p.x, sx = p.r.MinX - cx + ph, high = p.r.MaxY - p.r.MinY + 1, pix = p.r.MaxX - p.r.MinX + 1; LONG dy = ROW(p.r.MinY + p.y, p.bm->BytesPerRow); const UBYTE *s = (UBYTE *)room + MUL(p.r.MinY - top, row); UBYTE mask = rp->Mask, **to = p.bm->Planes; const UBYTE *t = rp->minterms;
            for (i = planes(p.bm); i--; mask >>= 1, to++, t++) if (mask & 1) { UBYTE how = hows[*t >> 4]; if (!(how & 16)) t_plane(s, row, sx, *to + dy, p.bm->BytesPerRow, dx, pix, high, how); }
        }
        DisownBlitter();
    }
    end(&w); return TRUE;
}
/* room in chip memory for g_Text() in blitfast.S: the blitter brings the letters to their place, faster than the processor (a 68030 too). nreserved: nobody else's; the first long says that it is ours */
static void __attribute__((noinline)) chip(struct GfxBase *GfxBase)
{
    ULONG *m = AllocMem(4 + 82 * 12, MEMF_CHIP); if (!m) return;
    *m = 0x4f4b7478; Forbid(); if (!GfxBase->nreserved[3]) { GfxBase->nreserved[3] = (ULONG)m; m = NULL; } Permit(); if (m) FreeMem(m, 4 + 82 * 12);
}
/* the strip to a bitmap that somebody else has made, through his BltTemplate(). d planes for the letters of a colour font, then the one for the other planes, then all together */
static void __attribute__((noinline)) distant(struct GfxBase *GfxBase, struct RastPort *rp, const UBYTE *s, LONG row, LONG sx, const struct Rectangle *q, LONG d, LONG size)
{
    WORD x = q->MinX, y = q->MinY, w = q->MaxX - x + 1, h = q->MaxY - y + 1, i; struct RastPort r; s += (sx >> 4) * 2; sx &= 15; if (!d) { BltTemplate((PLANEPTR)s, sx, row, rp, x, y, w, h); return; } r = *rp;
    if (!(rp->DrawMode & (JAM2 | COMPLEMENT))) { SetABPenDrMd(&r, 0, 0, JAM1); BltTemplate((PLANEPTR)s + (d + 1) * size, sx, row, &r, x, y, w, h); }
    for (i = 0; i < 8; i++) if (rp->Mask >> i & 1) { SetABPenDrMd(&r, i < d || (UBYTE)rp->FgPen >> i & 1 ? 0xff : 0, 0, rp->DrawMode); r.Mask = 1 << i; BltTemplate((PLANEPTR)s + (i < d ? i : d) * size, sx, row, &r, x, y, w, h); }
}
LONG g_TextAny(register struct RastPort *x0 R(a1), register const UBYTE *x1 R(a0), register ULONG x2 R(d0), register struct GfxBase *x3 R(a6))
{
    struct GfxBase *GfxBase = x3; struct RastPort *rp = x0; const UBYTE *str = x1, *data; LONG n = (WORD)x2, lo, hi, x, z, y, cx, top; const Font *f = rp->Font; struct Reach e; struct Walk w; struct Part p; struct Strip t; UBYTE i; LONG a, b, d = 0; BOOL line; ULONG room[ROOM]; BOOL away = PATCHED(0x24) && FAR(rp->BitMap), once;
    if (n <= 0) return 0; if (!GfxBase->nreserved[3]) chip(GfxBase);
    if (!away && f->tf_XSize == 8 && !rp->TxSpacing && !f->tf_CharSpace && !f->tf_CharKern && !(rp->AlgoStyle & 7) && !(f->tf_Style & FSF_COLORFONT) && quick(GfxBase, rp, str, n)) return 0;
    reach(&e, rp, str, n); cx = rp->cp_x; top = rp->cp_y - f->tf_Baseline; rp->cp_x = cx + e.w; data = f->tf_CharData; if (f->tf_Style & FSF_COLORFONT) { d = ((const struct ColorTextFont *)f)->ctf_Depth; if (d > 8) d = 8; } t.buf = room; lo = e.x0; hi = e.x1; y = 0; b = f->tf_YSize - 1; begin(&w, rp);
    if (w.l) { struct Layer *l = w.l; LONG X0, Y0, X1, Y1; if (l->SuperBitMap) { X0 = Y0 = 0; X1 = wide(l->SuperBitMap) - 1; Y1 = l->SuperBitMap->Rows - 1; }
        else { X0 = l->Scroll_X; Y0 = l->Scroll_Y; X1 = X0 + l->bounds.MaxX - l->bounds.MinX; Y1 = Y0 + l->bounds.MaxY - l->bounds.MinY; }
        if (lo + cx < X0) lo = X0 - cx; if (hi + cx > X1) hi = X1 - cx; if (y + top < Y0) y = Y0 - top; if (b + top > Y1) b = Y1 - top; }
    else { LONG W = wide(rp->BitMap); if (lo + cx < 0) lo = -cx; if (hi + cx > W - 1) hi = W - 1 - cx; }                                    /* not by Rows: programs' own bitmaps may have none */
    if (lo > hi || y > b) { end(&w); return 0; }
    if (!away) { OwnBlitter(); WaitBlit(); }
    for (x = lo; x <= hi; x = z + 1) {               /* one round, unless the text is very wide */
        LONG v, R = 0, L = 0; LONG most = d ? 500 : 6000; z = hi - x >= most ? x + most - 1 : hi;
        for (v = y; v <= b; v += t.h) {
            LONG C = x, Z = z, ph = -1; UWORD under = f->tf_Baseline + 1; line = FALSE;
            if (rp->AlgoStyle & FSF_UNDERLINED && under < f->tf_YSize && v <= under) line = TRUE;
            if (line) { if (C > e.x0) C--; if (Z < e.x1) Z++; }
            if (rp->AlgoStyle & FSF_BOLD) R = f->tf_BoldSmear; if (rp->AlgoStyle & FSF_ITALIC) { R += f->tf_Baseline >> 1; L = f->tf_YSize - f->tf_Baseline + 1 >> 1; }          /* how far the styles move pixels */
            t.row = (Z - C + R + L + 31 >> 5) + 1 << 2; t.y = v; t.h = over(d ? over(ROOM * 4, d + 2) : ROOM * 4, t.row); if (t.h > b - v + 1) t.h = b - v + 1; if (line && t.h > under - v + 1) t.h = under - v + 1; if (line && under >= v + t.h) line = FALSE;
            w.all.MinX = x + cx; w.all.MaxX = z + cx; w.all.MinY = v + top; w.all.MaxY = v + t.h - 1 + top; w.super = w.once = 0; if (w.l) w.c = w.l->ClipRect;
            once = away; if (away) { p.r = w.all; p.bm = rp->BitMap; p.x = p.y = 0; }
            while (away ? once : part(&w, rp, &p)) {
                LONG dx = p.r.MinX + p.x, sx, h = p.r.MaxY - p.r.MinY + 1, dy = ROW(p.r.MinY + p.y, p.bm->BytesPerRow); UBYTE *s;
                a = cx + p.x & 15; if (a != ph) {
                    LONG from = C - R, k; ph = a; t.x = bytes(f, f->tf_XSize + rp->TxSpacing) ? from & ~7 : from - (from + a & 15); k = t.x + a & 15; if (k > 7) { k -= 8; t.x -= 8; } i = 0;
                    do { letters(&t, rp, d ? ((const struct ColorTextFont *)f)->ctf_CharData[i] : data, str, n, from, Z + L); shape(&t, rp, k); if (line && !d) { t.x -= k; underline(&t, e.x0 > C ? e.x0 : C, Z); t.x += k; } if (d) t.buf += MUL(t.row >> 2, t.h); } while (++i < d);
                    t.buf = room; t.x -= k; if (d) colours(&t, rp, d, line, e.x0 > C ? e.x0 : C, Z);
                }
                sx = p.r.MinX - cx - t.x; s = (UBYTE *)t.buf + MUL(p.r.MinY - top - v, t.row);
                if (away) { distant(GfxBase, rp, s, t.row, sx, &p.r, d, MUL(t.row, t.h)); once = FALSE; continue; }
                if (d) {
                    LONG size = MUL(t.row, t.h), W = p.r.MaxX - p.r.MinX + 1; UBYTE m = rp->DrawMode & 7, how = (m & COMPLEMENT ? 2 : 3) + (m & INVERSVID ? 4 : 0);
                    for (i = 0; i < planes(p.bm); i++) if (rp->Mask >> i & 1) {
                        UBYTE *to = p.bm->Planes[i] + dy, h2 = how; const UBYTE *from = s + (i < d ? i : d) * size; if ((m & JAM2 && m & COMPLEMENT)) h2 = 2 + 4 + 8; else if (i >= d && !((UBYTE)rp->FgPen >> i & 1)) h2 += 8;
                        if (!(m & (JAM2 | COMPLEMENT))) { t_plane(s + (d + 1) * size, t.row, sx, to, p.bm->BytesPerRow, dx, W, h, 1); if ((h2 & 12) == 8) continue; h2 &= 12; }
                        t_plane(from, t.row, sx, to, p.bm->BytesPerRow, dx, W, h, h2);
                    }
                    continue;
                }
                for (i = 0; i < planes(p.bm); i++) if (rp->Mask >> i & 1) { UBYTE how = hows[rp->minterms[i] >> 4]; if (!(how & 16)) t_plane(s, t.row, sx, p.bm->Planes[i] + dy, p.bm->BytesPerRow, dx, p.r.MaxX - p.r.MinX + 1, h, how); }
            }
        }
    }
    if (!away) DisownBlitter(); end(&w); return 0;
}
/* from the position to the right edge; all of the RastPort below y */
static LONG right(const struct RastPort *rp) { const struct Layer *l = rp->Layer; if (l) return l->SuperBitMap ? wide(l->SuperBitMap) - 1 : l->bounds.MaxX - l->bounds.MinX + l->Scroll_X; return wide(rp->BitMap) - 1; }
static LONG bottom(const struct RastPort *rp) { const struct Layer *l = rp->Layer; if (l) return l->SuperBitMap ? l->SuperBitMap->Rows - 1 : l->bounds.MaxY - l->bounds.MinY + l->Scroll_Y; return rp->BitMap->Rows - 1; }
static void wipe(struct GfxBase *GfxBase, struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1)
{
    struct RastPort r = *rp; if (x0 > x1 || y0 > y1) return;
    SetAPen(&r, rp->DrawMode & JAM2 ? rp->BgPen : 0); r.AreaPtrn = NULL; r.Flags &= ~AREAOUTLINE; RectFill(&r, x0, y0, x1, y1);
}
void g_ClearEOL(register struct RastPort *rp R(a1), register struct GfxBase *x0 R(a6)) { LONG y = rp->cp_y - rp->TxBaseline; wipe(x0, rp, rp->cp_x, y, right(rp), y + rp->TxHeight - 1); }
void g_ClearScreen(register struct RastPort *x1 R(a1), register struct GfxBase *x0 R(a6)) { struct RastPort *rp = x1; LONG y; g_ClearEOL(rp, x0); y = rp->cp_y - rp->TxBaseline + rp->TxHeight; wipe(x0, rp, 0, y, right(rp), bottom(rp)); }

/* ---- fonts ---- */
ULONG g_ExtendFont(register Font *x0 R(a0), register const struct TagItem *x1 R(a1), register struct GfxBase *x2 R(a6))
{
    Font *f = x0; const struct TagItem *t = x1, *q; Ext *x; LONG n, k, nt = 0; UWORD *s, *loc; BOOL space, kern, wide = FALSE;
    if (!f) return FALSE; if (extended(f)) return TRUE;
    n = f->tf_HiChar - f->tf_LoChar + 2; loc = f->tf_CharLoc; space = f->tf_CharSpace != 0; kern = f->tf_CharKern != 0;
    if (!space && !kern) for (k = 0; k < n; k++) if (loc[2 * k + 1] > f->tf_XSize) wide = TRUE;
    if (t) for (q = t; q->ti_Tag; q++) nt++;
    if (!(x = AllocMem(sizeof(Ext), MEMF_PUBLIC | MEMF_CLEAR))) return FALSE;
    if (nt) { if (!(x->tfe_Tags = AllocVec((nt + 1) * sizeof(*t), MEMF_PUBLIC))) goto no; CopyMem((APTR)t, x->tfe_Tags, (nt + 1) * sizeof(*t)); }
    if (!space && (kern || wide)) { if (!(s = AllocVec(n * 2, MEMF_PUBLIC))) goto no; for (k = 0; k < n; k++) s[k] = f->tf_XSize; x->tfe_OFontPatchS = s; }
    if (!kern && (space || wide)) { if (!(s = AllocVec(n * 2, MEMF_PUBLIC | MEMF_CLEAR))) goto no; x->tfe_OFontPatchK = s; }
    x->tfe_MatchWord = MATCH; x->tfe_BackPtr = f; x->tfe_OrigReplyPort = f->tf_Extension; if (!space && !kern && !wide) x->tfe_Flags0 = SIMPLE;
    if (x->tfe_OFontPatchS) f->tf_CharSpace = x->tfe_OFontPatchS; if (x->tfe_OFontPatchK) f->tf_CharKern = x->tfe_OFontPatchK; f->tf_Extension = (APTR)x; return TRUE;
no: FreeVec(x->tfe_Tags); FreeVec(x->tfe_OFontPatchS); FreeMem(x, sizeof(Ext)); return FALSE;
}
void g_StripFont(register Font *x0 R(a0))
{
    Font *f = x0; Ext *x;
    if (!f || !extended(f)) return;
    x = EXT(f); f->tf_Extension = x->tfe_OrigReplyPort; if (x->tfe_OFontPatchS) f->tf_CharSpace = NULL; if (x->tfe_OFontPatchK) f->tf_CharKern = NULL;
    x->tfe_MatchWord = 0; x->tfe_BackPtr = NULL; FreeVec(x->tfe_Tags); FreeVec(x->tfe_OFontPatchS); FreeVec(x->tfe_OFontPatchK); FreeMem(x, sizeof(Ext));
}
LONG g_SetFont(register struct RastPort *x0 R(a1), register Font *x1 R(a0), register struct GfxBase *x2 R(a6))
{
    struct GfxBase *GfxBase = x2; struct RastPort *rp = x0; Font *f = x1;
    if (!f) return 0; if (!extended(f)) ExtendFont(f, NULL);
    rp->Font = f; rp->AlgoStyle = 0; rp->TxHeight = f->tf_YSize; rp->TxWidth = f->tf_XSize; rp->TxBaseline = f->tf_Baseline; return 0;
}
void g_AskFont(register struct RastPort *rp R(a1), register struct TextAttr *t R(a0)) { const Font *f = rp->Font; t->ta_Name = f->tf_Message.mn_Node.ln_Name; t->ta_YSize = f->tf_YSize; t->ta_Style = f->tf_Style; t->ta_Flags = f->tf_Flags; }
ULONG g_AskSoftStyle(register struct RastPort *rp R(a1)) { return ~(ULONG)rp->Font->tf_Style; }
ULONG g_SetSoftStyle(register struct RastPort *rp R(a1), register ULONG style R(d0), register ULONG enable R(d1))
{
    UBYTE own = rp->Font->tf_Style, e = enable & ~own; rp->AlgoStyle = rp->AlgoStyle & ~e | style & e; return (UBYTE)(rp->AlgoStyle | own);
}
/* fonts are in GfxBase->TextFonts, the ones of the ROM never go */
void g_AddFont(register Font *x0 R(a1), register struct GfxBase *GfxBase R(a6))
{
    Font *f = x0; f->tf_Accessors = 0; f->tf_Flags &= ~FPF_REMOVED; f->tf_Message.mn_Node.ln_Type = NT_FONT;
    Forbid(); Enqueue(&GfxBase->TextFonts, &f->tf_Message.mn_Node); Permit();
}
static void unused(Font *f) { g_StripFont(f); ReplyMsg(&f->tf_Message); }
void g_CloseFont(register Font *x0 R(a1)) { Font *f = x0; if (!f) return; Forbid(); if (!--f->tf_Accessors && f->tf_Flags & FPF_REMOVED) unused(f); Permit(); }
void g_RemFont(register Font *x0 R(a1))
{
    Font *f = x0; if (!f) return;
    Forbid(); if (!(f->tf_Flags & FPF_REMOVED) && !(extended(f) && EXT(f)->tfe_Flags0 & TE0F_NOREMFONT)) { Remove(&f->tf_Message.mn_Node); f->tf_Flags |= FPF_REMOVED; f->tf_Message.mn_Node.ln_Type = NT_MESSAGE; if (!f->tf_Accessors) unused(f); } Permit();
}
static ULONG dpi(const struct TagItem *t) { for (; t && t->ti_Tag; t++) { if (t->ti_Tag == TAG_MORE) { t = (struct TagItem *)t->ti_Data - 1; continue; } if (t->ti_Tag == TAG_SKIP) t += t->ti_Data; else if (t->ti_Tag == TA_DeviceDPI) return t->ti_Data; } return 0; }
/* 32767: just that one; 0: not at all */
/* the names are not looked at: diskfont.library asks for sizes without one (tests/weighname.c) */
LONG g_WeighTAMatch(register const struct TTextAttr *want R(a0), register const struct TextAttr *there R(a1), register const struct TagItem *tags R(a2))
{
    LONG w = MAXFONTMATCHWEIGHT, d = there->ta_YSize - want->tta_YSize; UBYTE s = want->tta_Style, t = there->ta_Style, f = want->tta_Flags, g = there->ta_Flags; ULONG p, q;
    if ((f ^ g) & FPF_REVPATH || f & ~g & FPF_DESIGNED) return 0;
    w -= d > 0 ? d * 128 : d * -32;
    if (t & ~s & FSF_UNDERLINED) w -= 2048; if (t & ~s & FSF_BOLD) w -= 512; if (t & ~s & FSF_ITALIC) w -= 1024; w -= (s & ~t & 7) << 2;
    if (s & FSF_TAGGED && (p = dpi(want->tta_Tags)) && (q = dpi(tags))) { ULONG m = (p >> 16) * (q & 0xffff), n = (q >> 16) * (p & 0xffff), v; if (m > n) v = m, m = n, n = v; if (m) { while (n >> 26) n >>= 1, m >>= 1; w -= 32 - m * 32 / n; } }
    return w > 0 ? w : 0;
}
Font *g_OpenFont(register const struct TextAttr *x0 R(a0), register struct GfxBase *x1 R(a6))
{
    struct GfxBase *GfxBase = x1; const struct TextAttr *t = x0; struct Node *n; Font *best = NULL; LONG w = 0; if (!t || !t->ta_Name) return NULL;
    Forbid();
    for (n = GfxBase->TextFonts.lh_Head; n->ln_Succ; n = n->ln_Succ) {
        Font *f = (Font *)n; struct TextAttr a; LONG v; const char *p, *q; a.ta_Name = n->ln_Name; a.ta_YSize = f->tf_YSize; a.ta_Style = f->tf_Style; a.ta_Flags = f->tf_Flags; if (!a.ta_Name) continue;
        for (p = t->ta_Name, q = a.ta_Name; *p == *q && *p; p++, q++) ; if (*p != *q) continue;
        v = g_WeighTAMatch((const struct TTextAttr *)t, &a, NULL); if (v > w) w = v, best = f;
    }
    if (best) best->tf_Accessors++;
    Permit(); return best;
}
