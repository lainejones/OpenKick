/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: bitmaps and their memory */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include "graphics.h"

#define INTERROWS 4093         /* no interleaved ones that are taller */
#define MAGIC 0x805c            /* BitMap.pad of an interleaved one from AllocBitMap. 3.1's own code looks at it */
static ULONG bytes(ULONG w, ULONG h) { return ((w + 15) >> 4) * 2 * h; }

PLANEPTR g_AllocRaster(register ULONG w R(d0), register ULONG h R(d1)) { return AllocMem(bytes((UWORD)w, (UWORD)h), MEMF_CHIP); }
void g_FreeRaster(register PLANEPTR p R(a0), register ULONG w R(d0), register ULONG h R(d1)) { FreeMem(p, bytes((UWORD)w, (UWORD)h)); }
void g_InitBitMap(register struct BitMap *b R(a0), register LONG depth R(d0), register LONG w R(d1), register LONG h R(d2))
{
    b->BytesPerRow = ((UWORD)w + 15 >> 4) * 2; b->Rows = h; b->Flags = 0; b->Depth = depth; b->pad = 0;
}
/* what the start of every row on the screen has to be a multiple of: the more the chips fetch at once, the more */
static UWORD unit(struct GfxBase *g) { UBYTE m = g->MemType & 3; return m == 3 ? 8 : m ? 4 : 2; }
static ULONG displayable(struct GfxBase *g, const struct BitMap *b)
{
    UWORD u = unit(g) - 1; WORD i, n = b->Depth > 8 ? 8 : b->Depth;
    if (b->BytesPerRow / (b->pad == MAGIC && b->Depth ? b->Depth : 1) & u) return 0;
    for (i = 0; i < n; i++) if ((ULONG)b->Planes[i] & u) return 0;
    return BMF_DISPLAYABLE;
}
ULONG g_GetBitMapAttr(register const struct BitMap *b R(a0), register ULONG what R(d1), register struct GfxBase *x0 R(a6))
{
    struct GfxBase *g = x0;
    switch (what) {
        case BMA_HEIGHT: return b->Rows;
        case BMA_DEPTH: return b->Depth;
        case BMA_WIDTH: return (b->pad == MAGIC && b->Depth ? b->BytesPerRow / b->Depth : b->BytesPerRow) * 8;
        case BMA_FLAGS: return BMF_STANDARD | displayable(g, b) | (b->pad == MAGIC ? BMF_INTERLEAVED : 0);
    }
    return 0;
}
void g_FreeBitMap(register struct BitMap *x0 R(a0))
{
    struct BitMap *b = x0; ULONG n; WORD i;
    if (!b) return;
    n = (ULONG)b->BytesPerRow * b->Rows;
    for (i = b->pad == MAGIC ? 1 : b->Depth; i--; ) if (b->Planes[i]) FreeMem(b->Planes[i], n);
    FreeVec(b);
}
struct BitMap *g_AllocBitMap(register ULONG w R(d0), register ULONG h R(d1), register ULONG depth R(d2), register ULONG flags R(d3), register const struct BitMap *friend R(a0), register struct GfxBase *x0 R(a6))
{
    ULONG u = unit(x0) * 8 - 1;
    struct BitMap *b; UWORD row; WORD i, n = depth; ULONG kind = flags & BMF_CLEAR ? MEMF_CHIP | MEMF_CLEAR : MEMF_CHIP;
    h = (UWORD)h; if (!w || !h || !depth || depth > 255 || w > 65520) return NULL;
    row = flags & BMF_DISPLAYABLE ? (w + u & ~u) >> 3 : (w + 15 >> 4) * 2;
    if (!(b = AllocVec(8 + 4 * (flags & BMF_MINPLANES || n > 8 ? n : 8), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    b->BytesPerRow = row; b->Rows = h; b->Depth = n;
    if (friend && friend->pad == MAGIC && friend->Depth == n) flags |= BMF_INTERLEAVED;
    if (flags & BMF_INTERLEAVED && n > 1 && row < 4094 && (ULONG)row * n < 65536 && h <= INTERROWS) {
        if (!(b->Planes[0] = AllocMem((ULONG)row * n * h, kind))) { FreeVec(b); return NULL; }
        for (i = 1; i < n; i++) b->Planes[i] = b->Planes[i - 1] + row;
        b->BytesPerRow = row * n; b->pad = MAGIC; return b;
    }
    for (i = 0; i < n; i++) if (!(b->Planes[i] = AllocMem((ULONG)row * h, kind))) { g_FreeBitMap(b); return NULL; }
    return b;
}
/* factor * numerator / denominator, rounded as BitMapScale counts its rows and columns */
ULONG g_ScalerDiv(register ULONG x0 R(d0), register ULONG x1 R(d1), register ULONG x2 R(d2))
{
    ULONG n = (UWORD)x1, d = (UWORD)x2, p = (UWORD)x0 * n;
    if (!d) return 0;
    if (p / d > 65535) return (UWORD)(p + 1);           /* what does not fit: what a 16 bit division leaves, as 3.1 */
    return (UWORD)((p + (n < d ? d - 1 - n / 2 : d / 2)) / d);
}
