/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: RastPorts, pens, drawing modes, attributes */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/rpattr.h>
#include <graphics/text.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <utility/tagitem.h>
#include "graphics.h"
#include <inline/graphics.h>

/* What the blitter has to do in the eight planes: A is the pattern's edge, B the pattern or the letters, C the picture. By mode & 7: with the plane's bit 0 in both pens, then what a 1 in
   pen A changes, then what a 1 in pen B changes. Four planes at a time */
static const ULONG terms[8][3] = {
#define T(a, b, c) { a * 0x01010101UL, b * 0x01010101UL, c * 0x01010101UL }
    T(0x2a, 0xc0, 0), T(0x0a, 0xc0, 0x30), T(0x6a, 0, 0), T(0x5a, 0, 0), T(0x8a, 0x30, 0), T(0x0a, 0x30, 0xc0), T(0x9a, 0, 0), T(0x5a, 0, 0) };
static const ULONG spread[16] = { 0, 0xff000000, 0xff0000, 0xffff0000, 0xff00, 0xff00ff00, 0xffff00, 0xffffff00, 0xff, 0xff0000ff, 0xff00ff, 0xffff00ff, 0xffff, 0xff00ffff, 0xffffff, 0xffffffff };

static void pens(struct RastPort *rp)
{
    const ULONG *t = terms[rp->DrawMode & 7]; ULONG *m = (ULONG *)rp->minterms, n = t[0], a = t[1], b = t[2]; UWORD f = (UBYTE)rp->FgPen, g = (UBYTE)rp->BgPen;
    m[0] = n ^ spread[f & 15] & a ^ spread[g & 15] & b; m[1] = n ^ spread[f >> 4] & a ^ spread[g >> 4] & b;
    rp->linpatcnt = 15; rp->Flags |= FRST_DOT;
}
void g_SetAPen(register struct RastPort *rp R(a1), register ULONG pen R(d0)) { rp->FgPen = pen; pens(rp); }
void g_SetBPen(register struct RastPort *rp R(a1), register ULONG pen R(d0)) { rp->BgPen = pen; pens(rp); }
void g_SetDrMd(register struct RastPort *rp R(a1), register ULONG mode R(d0)) { rp->DrawMode = mode; pens(rp); }
void g_SetABPenDrMd(register struct RastPort *rp R(a1), register ULONG a R(d0), register ULONG b R(d1), register ULONG mode R(d2)) { rp->FgPen = a; rp->BgPen = b; rp->DrawMode = mode; pens(rp); }
ULONG g_GetAPen(register struct RastPort *rp R(a0)) { return (UBYTE)rp->FgPen; }
ULONG g_GetBPen(register struct RastPort *rp R(a0)) { return (UBYTE)rp->BgPen; }
ULONG g_GetDrMd(register struct RastPort *rp R(a0)) { return (UBYTE)rp->DrawMode; }
ULONG g_GetOutlinePen(register struct RastPort *rp R(a0)) { return (UBYTE)rp->AOlPen; }
ULONG g_SetOutlinePen(register struct RastPort *rp R(a0), register ULONG pen R(d0)) { ULONG old = (UBYTE)rp->AOlPen; rp->AOlPen = pen; rp->Flags |= AREAOUTLINE; return old; }
LONG g_SetWriteMask(register struct RastPort *rp R(a0), register ULONG mask R(d0)) { rp->Mask = mask; return -1; }
/* only the planes that a pen up to this one needs */
void g_SetMaxPen(register struct RastPort *rp R(a0), register ULONG max R(d0))
{
    UBYTE n = max; ULONG m = 1;
    if (!n) m = 255; else while (m < n) m += m + 1;
    rp->Mask = m;
}
void g_Move(register struct RastPort *rp R(a1), register LONG x R(d0), register LONG y R(d1)) { rp->cp_x = x; rp->cp_y = y; rp->linpatcnt = 15; rp->Flags |= FRST_DOT; }

void g_InitRastPort(register struct RastPort *rp R(a1), register struct GfxBase *x0 R(a6))
{
    struct GfxBase *GfxBase = x0; UBYTE *p = (UBYTE *)rp; WORD i;
    for (i = 78; i; i--) *p++ = 0;             /* not the reserved part behind: programs for 1.2 have none */
    rp->Mask = rp->FgPen = rp->AOlPen = -1; rp->LinePtrn = -1; rp->DrawMode = JAM2; rp->PenWidth = rp->PenHeight = 0;
    pens(rp); rp->linpatcnt = 0; rp->Flags = 0; SetFont(rp, GfxBase->DefaultFont);
}
void g_InitArea(register struct AreaInfo *a R(a0), register UBYTE *buffer R(a1), register LONG max R(d0))
{
    a->VctrTbl = a->VctrPtr = (WORD *)buffer; a->FlagTbl = a->FlagPtr = (BYTE *)buffer + 4 * (WORD)max; a->Count = 0; a->MaxCount = max;
}
struct TmpRas *g_InitTmpRas(register struct TmpRas *t R(a0), register APTR buffer R(a1), register LONG size R(d0)) { t->RasPtr = buffer; t->Size = size; return t; }

/* the next tag that is one */
struct TagItem *g_nexttag(struct TagItem **t)
{
    struct TagItem *i;
    while ((i = *t)) switch (i->ti_Tag) {
        case TAG_DONE: return *t = NULL;
        case TAG_MORE: *t = (struct TagItem *)i->ti_Data; break;
        case TAG_IGNORE: *t = i + 1; break;
        case TAG_SKIP: *t = i + 1 + i->ti_Data; break;
        default: *t = i + 1; return i;
    }
    return NULL;
}
void g_SetRPAttrsA(register struct RastPort *x1 R(a0), register struct TagItem *x2 R(a1), register struct GfxBase *x0 R(a6))
{
    struct GfxBase *GfxBase = x0; struct RastPort *rp = x1; struct TagItem *t = x2, *i; ULONG d;
    while ((i = g_nexttag(&t))) {
        d = i->ti_Data;
        switch (i->ti_Tag) {
            case RPTAG_Font: SetFont(rp, (struct TextFont *)d); break;
            case RPTAG_APen: SetAPen(rp, d); break;
            case RPTAG_BPen: SetBPen(rp, d); break;
            case RPTAG_DrMd: SetDrMd(rp, d); break;
            case RPTAG_OutLinePen: SetOutlinePen(rp, d); break;
            case RPTAG_WriteMask: SetWriteMask(rp, d); break;
            case RPTAG_MaxPen: SetMaxPen(rp, d); break;
        }
    }
}
/* the part of the RastPort where drawing does something */
static void drawbounds(struct GfxBase *GfxBase, struct RastPort *rp, struct Rectangle *b)
{
    struct Layer *l = rp->Layer; struct ClipRect *c; struct Rectangle r; BOOL any = FALSE;
    r.MinX = r.MinY = 0;
    if (!l) { r.MaxX = GetBitMapAttr(rp->BitMap, BMA_WIDTH) - 1; r.MaxY = GetBitMapAttr(rp->BitMap, BMA_HEIGHT) - 1; *b = r; return; }
    ObtainSemaphore(&l->Lock);
    if (l->SuperBitMap) { r.MaxX = GetBitMapAttr(l->SuperBitMap, BMA_WIDTH) - 1; r.MaxY = GetBitMapAttr(l->SuperBitMap, BMA_HEIGHT) - 1; }
    else {
        r.MinX = r.MinY = 32767; r.MaxX = r.MaxY = -32767;
        for (c = l->ClipRect; c; c = c->Next) if (!c->obscured || c->BitMap) {
            any = TRUE; if (c->bounds.MinX < r.MinX) r.MinX = c->bounds.MinX; if (c->bounds.MinY < r.MinY) r.MinY = c->bounds.MinY;
            if (c->bounds.MaxX > r.MaxX) r.MaxX = c->bounds.MaxX; if (c->bounds.MaxY > r.MaxY) r.MaxY = c->bounds.MaxY;
        }
        if (any) { WORD x = l->Scroll_X - l->bounds.MinX, y = l->Scroll_Y - l->bounds.MinY; r.MinX += x; r.MaxX += x; r.MinY += y; r.MaxY += y; }
    }
    ReleaseSemaphore(&l->Lock); *b = r;
}
void g_GetRPAttrsA(register struct RastPort *x1 R(a0), register struct TagItem *x2 R(a1), register struct GfxBase *x0 R(a6))
{
    struct RastPort *rp = x1; struct TagItem *t = x2, *i; ULONG d, *to;
    while ((i = g_nexttag(&t))) {
        to = (ULONG *)i->ti_Data;
        switch (i->ti_Tag) {
            case RPTAG_Font: d = (ULONG)rp->Font; break;
            case RPTAG_APen: d = (UBYTE)rp->FgPen; break;
            case RPTAG_BPen: d = (UBYTE)rp->BgPen; break;
            case RPTAG_DrMd: d = (UBYTE)rp->DrawMode; break;
            case RPTAG_OutLinePen: d = (UBYTE)rp->AOlPen; break;
            case RPTAG_WriteMask: d = rp->Mask; break;
            case RPTAG_MaxPen: d = 256; { UBYTE m = rp->Mask; if (m) while (!(m & 128)) { d >>= 1; m += m; } } break;
            case RPTAG_DrawBounds: drawbounds(x0, rp, (struct Rectangle *)to);
            default: continue;
        }
        *to = d;
    }
}
