/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: colour maps and shared pens. Written from the autodocs, graphics/view.h and what 3.1's calls answer (docs/graphics.md) */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/view.h>
#include <utility/tagitem.h>
#include "graphics.h"
#include <inline/graphics.h>
typedef struct ColorMap Map; typedef struct PaletteExtra Pal;
#define AGA (GfxBase->ChipRevBits0 & GFXF_AA_LISA)
/* pe_RefCnt has words; pe_AllocList: for each pen the next one in the list of free or shared pens, 0xff at the end. The numbers of pens in the lists count, not the end mark */
#define REFS(p) ((UWORD *)(p)->pe_RefCnt)

/* the colours a new map has: 32 given ones, then all mixtures of 7 shades in four strengths of red and green and two of blue */
static void first(UWORD *h, UWORD *l, UWORD n)
{
    static const UWORD c[32] = { 0x000, 0xf00, 0x0f0, 0xff0, 0x00f, 0xf0f, 0x0ff, 0xfff, 0x620, 0xe50, 0x9f1, 0xeb0, 0x55f, 0x92f, 0x0f8, 0xccc, 0x000, 0x111, 0x222, 0x333, 0x444, 0x555, 0x666, 0x777, 0x888, 0x999, 0xaaa, 0xbbb, 0xccc, 0xddd, 0xeee, 0xfff };
    static const UBYTE level[4][7] = { { 15, 8, 15, 12, 4, 15, 15 }, { 8, 4, 12, 6, 2, 10, 14 }, { 12, 6, 15, 9, 3, 15, 15 }, { 4, 2, 6, 3, 1, 5, 7 } }; const UWORD *q = c; const UBYTE *r, *g, *b; UWORD i, k;
    for (i = 0; i < 32; i++) { if (!n--) return; *h++ = *l++ = *q++; }
    for (i = 0; i < 32; i++) { r = level[(ULONG)(i & 3)]; g = level[(ULONG)(i >> 2 & 3)]; b = level[(ULONG)(i >> 4)]; for (k = 0; k < 7; k++) { if (!n--) return; *h++ = *l++ = *r++ << 8 | *g++ << 4 | *b++; } }
}
void g_FreeColorMap(register Map *x0 R(a0), register struct GfxBase *GfxBase R(a6))
{
    Map *c = x0; ULONG n; if (!c) return; n = c->Count * 2; if (c->cm_vpe && c->cm_vpe->Flags & VPXF_FREE_ME) GfxFree((struct ExtendedNode *)c->cm_vpe);
    FreeVec(c->PalExtra); if (c->ColorTable) FreeMem(c->ColorTable, n); if (c->LowColorBits) FreeMem(c->LowColorBits, n); FreeMem(c, sizeof(Map));
}
Map *g_GetColorMap(register LONG x0 R(d0), register struct GfxBase *GfxBase R(a6))
{
    LONG n = x0; Map *c; UWORD *h, *l; if (n <= 0 || n > 65535 || !(c = AllocMem(sizeof(Map), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    c->Type = COLORMAP_TYPE_V39; c->Count = n; c->SpriteResolution = SPRITERESN_DEFAULT; c->VPModeID = ~0; c->SpriteBase_Even = c->SpriteBase_Odd = 16; c->Bp_1_base = 8;
    c->ColorTable = h = AllocMem(n * 2, MEMF_PUBLIC | MEMF_CLEAR); c->LowColorBits = l = AllocMem(n * 2, MEMF_PUBLIC | MEMF_CLEAR); if (!h || !l) { g_FreeColorMap(c, GfxBase); return NULL; }
    first(h, l, n); return c;
}
ULONG g_GetRGB4(register Map *c R(a0), register LONG n R(d0)) { return (ULONG)n < c->Count ? ((UWORD *)c->ColorTable)[n] & 0xfff : (ULONG)-1; }
/* the top bit of an entry is not colour (genlock): it stays */
static inline void put(UWORD *p, UWORD v) { *p = *p & 0x8000 | v; }
void g_SetRGB4CM(register Map *c R(a0), register ULONG x0 R(d0), register UBYTE r R(d1), register UBYTE g R(d2), register UBYTE b R(d3))
{
    ULONG n = (UWORD)x0; UWORD v = r << 8 | g << 4 | b; if (n < c->Count) { put((UWORD *)c->ColorTable + n, v); if (c->LowColorBits) ((UWORD *)c->LowColorBits)[n] = v; }
}
void g_SetRGB32CM(register Map *c R(a0), register ULONG n R(d0), register ULONG r R(d1), register ULONG g R(d2), register ULONG b R(d3))
{
    if (n >= c->Count) return; put((UWORD *)c->ColorTable + n, r >> 20 & 0xf00 | g >> 24 & 0xf0 | b >> 28); if (c->LowColorBits) ((UWORD *)c->LowColorBits)[n] = r >> 16 & 0xf00 | g >> 20 & 0xf0 | b >> 24 & 15;
}
/* the four bits at s of the two halves together, for AGA; else the upper ones twice */
static UBYTE eight(UWORD h, UWORD l, WORD s) { h = h >> s & 15; return h << 4 | l >> s & 15; }
static ULONG wide(UBYTE v) { UWORD w = v << 8 | v; return (ULONG)w << 16 | w; }
void g_GetRGB32(register Map *c R(a0), register ULONG x0 R(d0), register ULONG x1 R(d1), register ULONG *t R(a1), register struct GfxBase *GfxBase R(a6))
{
    ULONG i = x0, n = x1; const UWORD *h, *l; if (i >= c->Count) return; if (n > c->Count - i) n = c->Count - i; h = (UWORD *)c->ColorTable + i; l = c->LowColorBits && AGA ? (UWORD *)c->LowColorBits + i : h;
    while (n--) { *t++ = wide(eight(*h, *l, 8)); *t++ = wide(eight(*h, *l, 4)); *t++ = wide(eight(*h++, *l++, 0)); }
}

/* how far two colours are apart: 4 times the largest difference, twice the middle one, the smallest one */
typedef struct { WORD r, g, b; UBYTE mask; } Want;
static UWORD far(const Map *c, UWORD i, const Want *w, UWORD min)
{
    UWORD h = ((UWORD *)c->ColorTable)[(ULONG)i], l = c->LowColorBits ? ((UWORD *)c->LowColorBits)[(ULONG)i] : h; UBYTE v; WORD x, y, z, t;
    v = (h >> 4 & 0xf0 | l >> 8 & 15) & w->mask; x = w->r - v; if (x < 0) x = -x; if (4 * x >= min) return min;
    v = (h & 0xf0 | l >> 4 & 15) & w->mask; y = w->g - v; if (y < 0) y = -y; if (4 * y >= min) return min;
    v = (h << 4 & 0xf0 | l & 15) & w->mask; z = w->b - v; if (z < 0) z = -z;
    if (x < y) { t = x; x = y; y = t; } if (y < z) { t = y; y = z; z = t; if (x < y) { t = x; x = y; y = t; } } t = 4 * x + 2 * y + z; return t < min ? t : min;
}
/* the same in sixteenths, the wanted colour with 12 of its 32 bits, and all of it divided by 4 with the rests lost. Of several equally near ones it is the last */
ULONG g_FindColor(register Map *x0 R(a3), register ULONG x1 R(d1), register ULONG x2 R(d2), register ULONG x3 R(d3), register LONG x4 R(d4))
{
    Map *c = x0; WORD r = x1 >> 20, g = x2 >> 20, b = x3 >> 20, x, y, z, t, d, min = 0x7fff; UWORD i, h, l; LONG last = x4, best = 0; const UWORD *p, *q; if (last < 0) last = c->PalExtra ? c->PalExtra->pe_SharableColors : 65535; if (last >= c->Count) last = c->Count - 1;
    p = (UWORD *)c->ColorTable + last + 1; q = (UWORD *)(c->LowColorBits ? c->LowColorBits : c->ColorTable) + last + 1;
    for (i = last + 1; i-- && min; ) { h = *--p; l = *--q; x = (h & 0xf00 | l >> 4 & 0xf0) - r; if (x < 0) x = -x; if (x >= min) continue; y = (h << 4 & 0xf00 | l & 0xf0) - g; if (y < 0) y = -y; if (y >= min) continue; z = (h << 8 & 0xf00 | l << 4 & 0xf0) - b; if (z < 0) z = -z;
        if (x < y) { t = x; x = y; y = t; } if (y < z) { t = y; y = z; z = t; if (x < y) { t = x; x = y; y = t; } } if ((d = x + (y >> 1) + (z >> 2)) < min) { min = d; best = i; } }
    return best;
}

LONG g_AttachPalExtra(register Map *x0 R(a0), register struct ViewPort *x1 R(a1))
{
    Map *c = x0; struct ViewPort *vp = x1; Pal *p; UWORD n = c->Count, s, i; WORD d; if (c->PalExtra) return 0;
    if (!(p = AllocVec(sizeof(Pal) + 2 + n * 2UL + n, MEMF_PUBLIC | MEMF_CLEAR))) return 1;
    d = vp->RasInfo && vp->RasInfo->BitMap ? vp->RasInfo->BitMap->Depth : 8; if (vp->Modes & HAM) d -= 2; else if (vp->Modes & EXTRA_HALFBRITE) d--; if (d < 0) d = 0; if (d > 8) d = 8; s = (1 << d) - 1; if (s >= n) s = n - 1;
    InitSemaphore(&p->pe_Semaphore); p->pe_RefCnt = (UBYTE *)p + sizeof(Pal) + 2; p->pe_AllocList = p->pe_RefCnt + n * 2UL; p->pe_ViewPort = vp; p->pe_SharableColors = p->pe_FirstFree = s; p->pe_NFree = s + 1; p->pe_FirstShared = 0xffff;
    for (i = 0; i <= s; i++) p->pe_AllocList[(ULONG)i] = i - 1; c->PalExtra = p; return 0;
}
/* takes pen n out of a list. FALSE: it is not in it */
static BOOL out(Pal *p, UWORD *head, UWORD *count, UBYTE n)
{
    UBYTE *a = p->pe_AllocList, at = *head, prev = 0; WORD i; for (i = 0; i < *count; prev = at, at = a[(ULONG)at], i++) if (at == n) { if (i) a[(ULONG)prev] = a[(ULONG)n]; else *head = a[(ULONG)n]; --*count; return TRUE; } return FALSE;
}
static void in(Pal *p, UWORD *head, UWORD *count, UBYTE n) { p->pe_AllocList[(ULONG)n] = *head; *head = n; ++*count; }
static LONG obtain(struct GfxBase *GfxBase, Map *c, LONG n, ULONG r, ULONG g, ULONG b, ULONG flags)
{
    Pal *p = c->PalExtra; if (n < 0) { if (!p->pe_NFree) return -1; n = (UBYTE)p->pe_FirstFree; } if (n > p->pe_SharableColors || !out(p, &p->pe_FirstFree, &p->pe_NFree, n)) return -1;
    REFS(p)[n] = 1; if (!(flags & PENF_EXCLUSIVE)) in(p, &p->pe_FirstShared, &p->pe_NShared, n);
    if (!(flags & PENF_NO_SETCOLOR)) { if (p->pe_ViewPort && p->pe_ViewPort->ColorMap == c) SetRGB32(p->pe_ViewPort, n, r, g, b); else SetRGB32CM(c, n, r, g, b); } return n;
}
LONG g_ObtainPen(register Map *x0 R(a0), register LONG x1 R(d0), register ULONG x2 R(d1), register ULONG x3 R(d2), register ULONG x4 R(d3), register ULONG x5 R(d4), register struct GfxBase *x6 R(a6))
{
    Map *c = x0; LONG n = x1; ULONG r = x2, g = x3, b = x4, f = x5; struct GfxBase *GfxBase = x6; if (!c || !c->PalExtra) return -1; ObtainSemaphore(&c->PalExtra->pe_Semaphore); n = obtain(GfxBase, c, n, r, g, b, f); ReleaseSemaphore(&c->PalExtra->pe_Semaphore); return n;
}
void g_ReleasePen(register Map *x0 R(a0), register ULONG x1 R(d0))
{
    Map *c = x0; ULONG n = x1; Pal *p; if (!c || !(p = c->PalExtra) || n > p->pe_SharableColors) return; ObtainSemaphore(&p->pe_Semaphore);
    if (REFS(p)[n] && !--REFS(p)[n]) { out(p, &p->pe_FirstShared, &p->pe_NShared, n); in(p, &p->pe_FirstFree, &p->pe_NFree, n); }
    ReleaseSemaphore(&p->pe_Semaphore);
}
/* a shared colour is near enough if its distance is not over (k / 2) * (k / 2), k = 8 * (colours + precision) / free pens. With the exact precision nothing else will do.
   If the program would rather have none than a bad one, up to 256 is good enough with precision 0, 1024 with 1, everything with more */
LONG g_ObtainBestPenA(register Map *x0 R(a0), register ULONG x1 R(d1), register ULONG x2 R(d2), register ULONG x3 R(d3), register struct TagItem *x4 R(a1), register struct GfxBase *x5 R(a6))
{
    Map *c = x0; ULONG r = x1, g = x2, b = x3, k; struct TagItem *t = x4; struct GfxBase *GfxBase = x5; LONG prec = PRECISION_IMAGE, best = -1; BOOL fail = FALSE; Pal *p; UWORD d, min = 0x7fff, i; UBYTE pen; Want w;
    if (!c || !(p = c->PalExtra)) return -1;
    while (t && t->ti_Tag != TAG_DONE) { if (t->ti_Tag == TAG_MORE) { t = (struct TagItem *)t->ti_Data; continue; } if (t->ti_Tag == TAG_SKIP) t += t->ti_Data; else if (t->ti_Tag == OBP_Precision) prec = t->ti_Data; else if (t->ti_Tag == OBP_FailIfBad) fail = t->ti_Data != 0; t++; }
    w.mask = 0xff; if (!AGA) { w.mask = 0xf0; r &= 0xf0000000; g &= 0xf0000000; b &= 0xf0000000; } w.r = r >> 24; w.g = g >> 24; w.b = b >> 24;
    ObtainSemaphore(&p->pe_Semaphore);
    for (i = p->pe_NShared, pen = p->pe_FirstShared; i; i--, pen = p->pe_AllocList[(ULONG)pen]) if ((d = far(c, pen, &w, min)) < min) { min = d; best = pen; }
    if (prec < 0) k = 0; else { if (prec > 7900) prec = 7900; k = 8 * (UWORD)(p->pe_SharableColors + prec); if (p->pe_NFree > 1) k = (UWORD)k / p->pe_NFree; if (k > 100) k = 100; __asm("mulu.w %0,%0" : "+d"(k) : : "cc"); k >>= 2; }
    if (best < 0 || min > k) { LONG n = obtain(GfxBase, c, -1, r, g, b, 0); if (n >= 0) { ReleaseSemaphore(&p->pe_Semaphore); return n; } }
    if (fail && min > (prec < 0 ? 0 : prec > 1 ? 0x7ffe : 256 << 2 * prec)) best = -1;
    if (best >= 0) REFS(p)[best]++; ReleaseSemaphore(&p->pe_Semaphore); return best;
}
