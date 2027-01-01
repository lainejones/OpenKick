/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the copper list of one viewport. The rules were measured with tests/viewmap.c, docs/graphics.md has them */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/copper.h>
#include <graphics/view.h>
#include <graphics/gfxnodes.h>
#include <hardware/custom.h>
#include "graphics.h"
#include <inline/graphics.h>
#define AGA (GfxBase->ChipRevBits0 & GFXF_AA_LISA)
#define OLD (!(GfxBase->ChipRevBits0 & GFXF_HR_DENISE))      /* no DIWHIGH: the window is open for the whole height, and the planes are switched on and off */
#define MUL(a, b) ((LONG)(WORD)(a) * (WORD)(b))
#define COLUMN0 0x81            /* where the fetch rules have their zero, in columns of 140 ns */
#define WIDEST 332              /* no more columns than these from the view's beginning */
#include "view.h"

static struct CopIns *mv(struct CopIns *i, UWORD a, UWORD v) { i->OpCode = COPPER_MOVE; i->DESTADDR = a; i->DESTDATA = v; return i + 1; }
static struct CopIns *wt(struct CopIns *i, WORD v, WORD h) { i->OpCode = COPPER_WAIT; i->VWAITPOS = v; i->HWAITPOS = h; return i + 1; }
static WORD fdiv(WORD a, UWORD shift) { return a >> shift; }                 /* down, also below zero */
static WORD tdiv(WORD a, UWORD shift) { return a < 0 ? -(-a >> shift) : a >> shift; }

/* lines above the viewport that the copper needs for n instructions, in the viewport's own lines: one takes four colour clocks */
UWORD g_lines(struct GfxBase *GfxBase, const struct MonitorSpec *m, UWORD n, UWORD modes) { UWORD c = m->total_colorclocks, l; if (!c) c = 226; l = (UWORD)(n * 4 - 13 + c) / c; if (!l) l = 1; if (!AGA && l < 2) l = 2; if (modes & DOUBLESCAN) l = l + 1 >> 1; if (modes & LACE) l <<= 1; return l; }
ULONG g_CalcIVG(register struct View *v R(a0), register struct ViewPort *vp R(a1), register struct GfxBase *GfxBase R(a6)) { return v && vp && vp->DspIns ? g_lines(GfxBase, g_monitor(GfxBase, v), vp->DspIns->Count - (g_hardware(vp) & LACE && vp->RasInfo && vp->RasInfo->BitMap ? 2 * vp->RasInfo->BitMap->Depth << (vp->Modes & DUALPF ? 1 : 0) : 0), g_hardware(vp)) : 0; }

/* ECS: the 4 colours of a 35 ns display lie in 16 registers, for each pair of pixels one: two bits of each gun for the one and two for the other. The sprites' the same from register 16 */
static UWORD pair(UWORD a, UWORD b) { return (a & 0xccc) | (b & 0xccc) >> 2; }
typedef struct { WORD n, second; const UWORD *h, *l; BOOL sprites; } Colours;
static struct CopIns *bank(struct CopIns *i, const Colours *c, const UWORD *t, UWORD from)
{
    UWORD k, a = 0x180; for (k = 0; k < 32; k++, a += 2) if (from + k < c->n || k >= 8 && k < c->second || c->sprites && !from && k > 15) i = mv(i, a, t[(ULONG)(from + k)]); return i;
}
/* how many words (or longs, or quads) of a row can be left out on the left, if the display starts at column dx with pixel x */
static UWORD words(WORD dx, WORD x, UWORD unit, UWORD big)
{
    WORD n; if (big == 2) return x < 0 ? 0 : x >> unit + 2 << 2; if (big) dx = (dx - 1 & (1 << unit) - 1) + 1; else dx &= (1 << unit) - 1; n = fdiv(x - dx, unit); return n < 0 ? 0 : big ? n & ~1 : n;
}
/* what a viewport's window, its fetch and its pointers are. MVP_OK, MVP_NO_DISPLAY, or -1 if it lies below the screen */
LONG g_geometry(struct GfxBase *GfxBase, const struct View *view, const struct ViewPort *vp, Geometry *g)
{
    const struct MonitorSpec *mon = g_monitor(GfxBase, view); struct RasInfo *ri[2]; struct ColorMap *cm = vp->ColorMap; struct ViewPortExtra *ve = cm ? cm->cm_vpe : NULL; 
    UWORD modes = g_hardware(vp), res = modes & HIRES ? (modes & SUPERHIRES) == SUPERHIRES ? 2 : 1 : 0, lace = modes & LACE ? 1 : 0, planes, depth, dual = modes & DUALPF ? 1 : 0, n, k, fm, unit, clk, bytes, start, stop, con1, scan = modes & DOUBLESCAN ? 1 : 0, tall, big; WORD dx = vp->DxOffset, dy = vp->DyOffset, w = vp->DWidth, h = vp->DHeight, left, right, top, bottom, x[2], y[2], cut, p, d, units, last, at[2]; LONG skip[2];
    if (!(ri[0] = vp->RasInfo) || !ri[0]->BitMap) return MVP_NO_DISPLAY; ri[1] = dual ? ri[0]->Next : NULL; if (dual && (!ri[1] || !ri[1]->BitMap)) dual = 0;     /* the second half may come later: a screen is opened without it */
    depth = ri[0]->BitMap->Depth; planes = dual ? depth + ri[1]->BitMap->Depth : depth; if (planes > (AGA ? 8 : res == 2 ? 2 : res ? 4 : 6)) return MVP_NO_DISPLAY;
    /* what the program wants to see of it: the display clip cuts the viewport off, the picture stays where it is */
    if (lace) dy = dy + 1 >> 1, h >>= 1;                  /* from here on lines of one field */
    x[0] = ri[0]->RxOffset; y[0] = ri[0]->RyOffset; if (dual) x[1] = ri[1]->RxOffset, y[1] = ri[1]->RyOffset;
    if (ve) { const struct Rectangle *c = &ve->DisplayClip; if ((cut = c->MinX - dx) > 0) { dx += cut; w -= cut; x[0] += cut; x[1] += cut; } if (dx + w > c->MaxX + 1) w = c->MaxX + 1 - dx; if ((cut = (lace ? c->MinY + 1 >> 1 : c->MinY) - dy) > 0) { dy += cut; h = h > cut ? h - cut : 0; y[0] += cut << lace; y[1] += cut << lace; } }
    top = view->DyOffset + (dy << scan); bottom = top + (h << scan); tall = mon->total_rows + 1; if ((WORD)bottom > (WORD)tall) bottom = tall;
    if ((WORD)top >= (WORD)tall) return -1; if ((cut = mon->min_row - top) > 0) { top = mon->min_row; if (!ve) y[0] += cut << lace, y[1] += cut << lace; }
    /* columns in quarters: 35 ns */
    dx += view->DxOffset - COLUMN0 << res; left = COLUMN0 * 4 + (dx << 2 - res); right = left + (w << 2 - res); if (ve) { const Record *r = cm->NormalDisplayInfo; WORD most = (view->DxOffset << 2) + (r && r->scan.MaxX > 0 ? r->scan.MaxX + 1 << 2 - res : WIDEST * 4); if (right > most) right = most; } if (left < mon->DeniseMinDisplayColumn * 4) left = mon->DeniseMinDisplayColumn * 4; if (right > mon->DeniseMaxDisplayColumn * 4) right = 40 | right & 3;
    /* how much the chips fetch at a time: 16, 32 or 64 pixels, as far as the memory allows it and there is room on the left */
    fm = 0; if (AGA) { ULONG a = 0; for (k = 0; k <= dual; k++) { struct BitMap *b = ri[(ULONG)k]->BitMap; a |= b->BytesPerRow; for (n = 0; n < b->Depth; n++) a |= (ULONG)b->Planes[(ULONG)n]; } fm = a & 7 ? a & 3 ? 0 : 1 : 2; if (planes > (res ? 4 : 8) << fm) return MVP_NO_DISPLAY; }
    if (scan && !AGA) return MVP_NO_DISPLAY;
    last = mon->total_colorclocks - 9 & ~7;
    /* what lies left of the first column that can be shown does not count */
    cut = (WORD)(mon->DeniseMinDisplayColumn - COLUMN0) << res; if (cut < dx) cut = dx;
    for (;; fm--) { unit = 4 + fm; clk = 8 << fm >> res; if (!fm || res && fm == 1) break; for (p = 0x7fff, k = 0; k <= dual; k++) { d = cut - (cut - dx + x[(ULONG)k] & (1 << unit) - 1); if (fdiv(d, unit) < p) p = fdiv(d, unit); } if (0x38 + MUL(p, clk) >= 0x18) break; }
    if (AGA && planes > (res == 2 ? 2 : res ? 4 : 8) << fm) return MVP_NO_DISPLAY;
    if (res == 2 && fm == 1) {                                                          /* 35 ns with 32 bits: two longs every 8 clocks */
        for (p = 0x7fff, k = 0; k <= dual; k++) { WORD t = dx - (x[(ULONG)k] & 31); skip[(ULONG)k] = fdiv(x[(ULONG)k], 5) * 4L; at[(ULONG)k] = t + 32; if (fdiv(t + 32, 6) < p) p = fdiv(t + 32, 6); }
        for (con1 = k = 0; k <= dual; k++) { UWORD v = at[(ULONG)k] & 31; skip[(ULONG)k] -= fdiv(at[(ULONG)k] - MUL(p, 64), 5) * 4L; v = v >> 2 | v << 8 & 0x0300; con1 |= k ? v << 4 & 0x00f0 | (v & 0xff00) << 4 : dual ? v : v << 4 & 0x00f0 | (v & 0xff00) << 4 | v; }
        units = tdiv(w + 63, 6) + fdiv(dx + 32, 6) - p; bytes = 8; { WORD b = 0x38 + p * 8, e = b + units * 8; for (; b < 0x18; b += 8) skip[0] += 8, skip[1] += 8; if (e > last) e = last; start = b; stop = e; units = tdiv(e - b, 3) + 1; } goto fetched;
    }
    /* several words together: only from every eighth colour clock on */
    bytes = 2 << fm; con1 = 0; big = !fm ? res : 0;
    for (p = 0x7fff, k = 0; k <= dual; k++) { WORD back; UWORD v; n = words(dx, x[(ULONG)k], unit, big); back = dx - x[(ULONG)k] + (n << unit); skip[(ULONG)k] = n * (ULONG)bytes; at[(ULONG)k] = fdiv(back, unit); if (at[(ULONG)k] < p) p = at[(ULONG)k]; d = back & (1 << unit) - 1; if (AGA) { UWORD s = d << 2 - res; v = s >> 2 & 15 | s << 4 & 0x0c00 | s << 8 & 0x0300; } else v = d >> res; con1 |= k ? v << 4 & 0x00f0 | (v & 0xff00) << 4 : dual ? v : v << 4 & 0x00f0 | (v & 0xff00) << 4 | v; }
    skip[0] -= MUL(at[0] - p, bytes); if (dual) skip[1] -= MUL(at[1] - p, bytes); d = dx - x[0] & (1 << unit) - 1; units = tdiv(w + (1 << unit) - 1, unit) + fdiv(dx, unit) - p;
    if (big) { WORD s = (res == 1 ? 0x3c : 0x3e) + MUL(p, clk), a = s & ~7; for (; a < 0x20; a += 8) skip[0] += res == 1 ? 4 : 8, skip[1] += res == 1 ? 4 : 8; cut = tdiv(s - (s & ~7), res == 1 ? 2 : 1) * 2; skip[0] -= cut; skip[1] -= cut; start = a; stop = s - 8 + clk + MUL(units, clk); if (stop & 7) stop = stop + 7 & ~7; if ((WORD)stop > last) stop = last; units = ((WORD)(stop - start) >> 3) + 1 << res; }
    else { WORD s = 0x38 + MUL(p, clk), e = s + MUL(units, clk); for (; s < (fm || d ? 0x18 : 0x20); s += clk) skip[0] += bytes, skip[1] += bytes; if (e > (WORD)last) { e = s; if ((WORD)last > s) e += (last - s) & ~(clk - 1); } start = s; stop = e; units = tdiv(e - s, 3 + fm - res) + 1; }
fetched:
    g->res = res; g->lace = lace; g->dual = dual; g->scan = scan; g->planes = planes; g->fm = fm; g->left = left; g->right = right; g->top = top; g->bottom = bottom; g->start = start; g->stop = stop; g->con1 = con1;
    for (k = 0; k < 2; k++) { struct BitMap *b = ri[(ULONG)(k & dual)]->BitMap; WORD row = b->BytesPerRow, m = row - MUL(units, bytes); if (scan) { if (!k) m = -MUL(units, bytes); } else if (lace) m += row; g->mod[(ULONG)k] = m; g->row[(ULONG)k] = row; skip[(ULONG)(k & dual)] += k & dual || !k ? MUL(y[(ULONG)(k & dual)], row) : 0; }
    for (k = 0; k < planes; k++) { UWORD f = k & dual, no = dual ? k >> 1 : AGA && modes & HAM && planes == 8 ? k + 6 & 7 : k; g->at[(ULONG)k] = (ULONG)ri[(ULONG)f]->BitMap->Planes[(ULONG)no] + skip[(ULONG)f]; }
    return MVP_OK;
}
/* the instructions that scrolling changes, from ddfstrt to the last pointer */
struct CopIns *g_fetch(const Geometry *g, struct CopIns *i)
{
    UWORD k; i = mv(i, 0x092, g->start); i = mv(i, 0x094, g->stop); i = mv(i, 0x102, g->con1); i = mv(i, 0x108, g->mod[0]); i = mv(i, 0x10a, g->mod[1]);
    for (k = 0; k < g->planes; k++) { ULONG a = g->at[(ULONG)k]; UWORD r = 0xe0 + 4 * k; i = mv(i, r, a >> 16); if (g->lace) i[-1].OpCode |= CPR_NT_LOF; i = mv(i, r + 2, a); if (g->lace) { i[-1].OpCode |= CPR_NT_LOF; a += g->row[(ULONG)(k & g->dual)]; i = mv(i, r, a >> 16); i[-1].OpCode |= CPR_NT_SHT; i = mv(i, r + 2, a); i[-1].OpCode |= CPR_NT_SHT; } }
    return i;
}
/* the list of a driver: its first and its last function always, those between them until one has an error */
static LONG build(struct GfxBase *GfxBase, struct View *view, struct ViewPort *vp, APTR *f)
{
    LONG err = 0, e; UWORD k; for (k = 0; f[(ULONG)k]; k++) if (!k || !err || !f[(ULONG)k + 1]) { e = g_build(f[(ULONG)k], view, vp, vp->ColorMap->cm_vpe, g_carddata(vp), GfxBase); if (!err) err = e; } return err;
}
ULONG g_MakeVPort(register struct View *x0 R(a0), register struct ViewPort *x1 R(a1), register struct GfxBase *x2 R(a6))
{
    struct View *view = x0; struct ViewPort *vp = x1; struct GfxBase *GfxBase = x2; struct ColorMap *cm = vp->ColorMap; struct ViewPortExtra *ve = cm ? cm->cm_vpe : NULL; struct CopList *cl; struct CopIns *i; Colours col; Geometry g; static const UWORD none[33] = { [32] = 1 }; const struct MonitorSpec *mon = g_monitor(GfxBase, view); UWORD modes = g_hardware(vp), res, lace, planes, depth, dual, n, k, con0, con2 = 0, con3 = 0x0c00, con4 = 0x0011, ivg; UBYTE aux = cm && cm->Type >= COLORMAP_TYPE_V36 ? cm->AuxFlags : 0; WORD d, top; LONG err; APTR *card = g_card(vp); if (card) return build(GfxBase, view, vp, card[3]); err = g_geometry(GfxBase, view, vp, &g);
    if (err) { if (err > 0) return err; g_FreeCopList(vp->DspIns); vp->DspIns = NULL; return MVP_OK; } res = g.res; lace = g.lace; planes = g.planes; dual = g.dual;
    if (mon->BeamCon0 & 8) con3 |= 1;                   /* the display has its own blanking */
    if (cm && cm->Type >= COLORMAP_TYPE_V36) { UBYTE f = cm->Flags; if (f & 1) con2 |= 0x400; if (f & 2) con2 |= 0x800 | (cm->TransparencyPlane & 7) << 12; if (GfxBase->ChipRevBits0 & GFXF_HR_DENISE) { if (f & 4) con3 |= 0x20; if (f & 8) con3 |= 0x10; }
        if (AGA) { UBYTE b = cm->Bp_1_base - cm->Bp_0_base, c = 0; if (f & 0x40) con3 |= 2; if (cm->Type >= COLORMAP_TYPE_V39) { while (b >>= 1) c++; k = cm->SpriteResolution > 3 ? cm->SpriteResDefault : cm->SpriteResolution; con3 = con3 & ~0x1c00 | c << 10 | (k > 3 ? 0 : k << 6); con4 = cm->Bp_0_base << 8 | cm->SpriteBase_Even & 0xf0 | cm->SpriteBase_Odd >> 4 & 15; } } }
    /* the colours */
    depth = vp->RasInfo->BitMap->Depth; n = modes & HAM ? planes == 8 ? 64 : 16 : dual && !(aux & 8) ? 1 << depth : planes > 5 && (modes & EXTRA_HALFBRITE || !AGA) ? 32 : 1 << planes; col.sprites = (modes & SPRITES) != 0; col.h = cm ? cm->ColorTable : (void *)none; col.l = cm && cm->LowColorBits ? cm->LowColorBits : col.h; if (!cm) { col.sprites = FALSE; n = 32; } else if (n > cm->Count) n = cm->Count; if (cm && cm->Count < 32) col.sprites = FALSE; col.n = n; col.second = dual && !(aux & 8) ? 8 + (1 << vp->RasInfo->Next->BitMap->Depth) : 0;
    if (aux & 5) { n = aux & 4 ? 1 : AGA ? 256 : 32; if (cm->Count < n) n = cm->Count; col.n = n; col.second = 0; if (aux & 4) col.sprites = FALSE; } else if (dual && !(aux & 8)) for (n = k = 0; k < 32; k++) if ((WORD)k < col.n || k >= 8 && (WORD)k < col.second) n++;
    k = AGA ? 2 * ((n + 31 >> 5) + n + (col.sprites && n < 16 ? 16 : col.sprites && n < 32 ? 32 - n : 0)) + 17 : (OLD ? 16 : 15) + (res == 2 ? 32 : n + (col.sprites && n < 16 ? 16 : col.sprites && n < 32 ? 32 - n : 0)); k += planes * 2;
    /* laced: two sets of bitplane pointers */
    if (lace) k += planes * 2;
    if (!(cl = vp->DspIns) || cl->MaxCount < k) { if (cl) { g_FreeCopList(cl); vp->DspIns = NULL; } if (!(cl = AllocMem(COPLIST, MEMF_PUBLIC | MEMF_CLEAR))) return MVP_NO_MEM; if (!(cl->CopIns = AllocMem(INSTR(k), MEMF_PUBLIC))) { FreeMem(cl, COPLIST); return MVP_NO_MEM; } cl->MaxCount = k; cl->_ViewPort = vp; vp->DspIns = cl; }
    ivg = g_lines(GfxBase, mon, lace ? k - 2 * planes : k, modes); top = OLD ? lace ? 2 * (g.top - view->DyOffset) - vp->DyOffset : g.top - view->DyOffset - vp->DyOffset : 0; i = wt(cl->CopIns, top - ivg, 0);
    if (AGA) { UWORD b; for (b = 0; b < n; b += 32) { i = mv(i, 0x106, b << 8 | con3); i = bank(i, &col, col.h, b); i = mv(i, 0x106, b << 8 | con3 | 0x200); i = bank(i, &col, col.l, b); } i = mv(i, 0x10c, con4); }
    else if (res == 2) { UWORD s; for (s = 0; s < 32; s++) { const UWORD *t = s & 16 ? cm && cm->Count >= 20 ? col.h + 16 : none : col.h; i = mv(i, 0x180 + 2 * s, pair(t[(ULONG)(s & 3)], t[(ULONG)(s >> 2 & 3)])); } }
    else i = bank(i, &col, col.h, 0);
    con0 = (planes & 7) << 12 | (planes & 8) << 1 | 0x200 | modes & (aux & 8 ? HAM : HAM | DUALPF) | (con3 & 0x33 ? 1 : 0) | (res == 1 ? HIRES : res == 2 ? 0x40 : 0) | (lace || view->Modes & LACE ? 4 : 0);
    i = mv(i, 0x08e, ((OLD ? mon->min_row : g.top) & 255) << 8 | g.left >> 2 & 255); i = mv(i, 0x100, OLD ? con0 & ~0xf050 : con0); d = vp->SpritePriorities; if (!AGA && res == 2 && ve) d >>= 1; if (modes & PFBA) d |= 0x40; if (AGA && !(modes & EXTRA_HALFBRITE)) d |= 0x200; i = mv(i, 0x104, d | con2);
    if (OLD) {
        i = mv(i, 0x090, (mon->total_rows & 255) << 8 | g.right >> 2 & 255); i = g_fetch(&g, i); i = wt(i, top, 0); i = mv(i, 0x100, con0); i = wt(i, vp->DHeight, 0); i[-1].OpCode |= CPR_NT_SHT; i = wt(i, vp->DHeight & ~1, 0); i[-1].OpCode |= CPR_NT_LOF; i = mv(i, 0x100, con0 & ~0xf050);
        i = wt(i, 10000, 255); cl->Count = i - cl->CopIns; cl->CopPtr = i; GfxBase->SpecialCounter++; return MVP_OK;
    }
    i = mv(i, 0x106, con3);
    d = (g.bottom & 255) << 8 | g.right >> 2 & 255; i = mv(i, 0x090, d); i[-1].OpCode |= CPR_NT_SHT; i = mv(i, 0x090, d); i[-1].OpCode |= CPR_NT_LOF; i = g_fetch(&g, i);
    d = g.top >> 8 | g.bottom >> 8 << 8 | (g.left >> 10 & 1) << 5 | (g.right >> 10 & 1) << 13; if (AGA) d |= (g.left & 3) << 3 | (g.right & 3) << 11; i = mv(i, 0x1e4, d); i[-1].OpCode |= CPR_NT_LOF; i = mv(i, 0x1e4, d); i[-1].OpCode |= CPR_NT_SHT;
    if (AGA) i = mv(i, 0x1fc, (g.fm == 2 ? 3 : g.fm) | (g.scan ? 0x4000 : 0) | (mon->ms_Flags & DOUBLE_SPRITES ? 0x8000 : 0) | GfxBase->SpriteFMode); i = wt(i, 10000, 255); cl->Count = i - cl->CopIns; cl->CopPtr = i; GfxBase->SpecialCounter++; return MVP_OK;
}
void g_FreeVPortCopLists(register struct ViewPort *x0 R(a0))
{
    struct ViewPort *vp = x0; struct UCopList *u = vp->UCopIns; g_FreeCopList(vp->DspIns); g_FreeCopList(vp->SprIns); g_FreeCopList(vp->ClrIns); vp->DspIns = vp->SprIns = vp->ClrIns = NULL; if (u) { g_FreeCopList(u->FirstCopList); FreeMem(u, sizeof(*u)); vp->UCopIns = NULL; }
}

/* ---- changes in a list that is shown already ---- */
/* the instruction k of the viewport's list also in the lists of the hardware; those before `one` are in both */
void g_poke(struct CopList *cl, struct CopIns *i, UWORD l, UWORD s)
{
    UWORD *p; if (!(i->OpCode & CPR_NT_SHT) && (p = cl->CopLStart)) { while (*p & 1) p += 2; p += 2 * (ULONG)l; if (*p == (i->DESTADDR & 0xfff)) p[1] = i->DESTDATA; } if (!(i->OpCode & CPR_NT_LOF) && (p = cl->CopSStart)) { while (*p & 1) p += 2; p += 2 * (ULONG)s; if (*p == (i->DESTADDR & 0xfff)) p[1] = i->DESTDATA; }
}
/* a viewport that is hidden or was taken out of the view still knows where its instructions stood; others are there now, and it may not write over them */
void g_mine(struct GfxBase *GfxBase, struct ViewPort *vp)
{
    struct CopList *cl = vp->DspIns; struct View *v = GfxBase->ActiView; struct ViewPort *p; UWORD k; if (!cl) return;
    if (!(vp->Modes & VP_HIDE)) { if (!v) return; for (p = v->ViewPort; p; p = p->Next) if (p == vp) return;
        for (k = 0; k < 2; k++) { struct cprlist *c = k ? v->SHFCprList : v->LOFCprList; if (c && (cl->CopLStart >= c->start && cl->CopLStart < c->start + 2 * (ULONG)(UWORD)c->MaxCount || cl->CopSStart >= c->start && cl->CopSStart < c->start + 2 * (ULONG)(UWORD)c->MaxCount)) break; } if (k == 2) return; }
    cl->CopLStart = cl->CopSStart = NULL;
}
BOOL g_rescroll(struct GfxBase *GfxBase, struct ViewPort *vp, Geometry *g)
{
    struct CopList *cl; BOOL done = FALSE; struct CopIns new[5 + 32], *i, *n = new, *e; struct View *view; UWORD l, s;
    ObtainSemaphore(GfxBase->ActiViewCprSemaphore); view = GfxBase->ActiView; g_mine(GfxBase, vp);
    if (view && (cl = vp->DspIns) && !g_geometry(GfxBase, view, vp, g)) { e = g_fetch(g, new); i = cl->CopIns + cl->Count - (OLD ? 6 : AGA ? 4 : 3) - (e - new);
        /* one of the two diwstop is not in the hardware's list */
        if (i > cl->CopIns && (i->OpCode & 3) == COPPER_MOVE && (i->DESTADDR & 0xfff) == 0x092) for (done = TRUE, l = s = i - cl->CopIns - (OLD ? 1 : 2); n < e; n++, i++) { if (n->DESTDATA != i->DESTDATA) { i->DESTDATA = n->DESTDATA; g_poke(cl, i, l, s); } if (!(i->OpCode & CPR_NT_SHT)) l++; if (!(i->OpCode & CPR_NT_LOF)) s++; } }
    ReleaseSemaphore(GfxBase->ActiViewCprSemaphore); return done;
}
void g_ScrollVPort(register struct ViewPort *vp R(a0), register struct GfxBase *GfxBase R(a6)) { Geometry g; APTR *card = g_card(vp); if (card) g_ask(card[2], vp, NULL, 0, 0, GfxBase); else g_rescroll(GfxBase, vp, &g); }
/* the lines above the picture have colour 0 of the topmost viewport: it stands in the list the copper starts with */
void g_above(struct GfxBase *GfxBase)
{
    struct ViewPort *p, *t = NULL; UWORD *w = (UWORD *)GfxBase->copinit; if (!GfxBase->ActiView) { w[15] &= 0x7fff; return; } for (p = GfxBase->ActiView->ViewPort; p; p = p->Next) if (!(p->Modes & VP_HIDE) && p->ColorMap && (!t || p->DyOffset < t->DyOffset)) t = p;
    if (t) { struct ColorMap *cm = t->ColorMap; UWORD h = ((UWORD *)cm->ColorTable)[0]; w[7] = h; w[11] = AGA && cm->LowColorBits ? ((UWORD *)cm->LowColorBits)[0] : h; }
    { const struct MonitorSpec *m = g_monitor(GfxBase, GfxBase->ActiView); UWORD con3 = m->BeamCon0 & 8 ? 0x0c01 : 0x0c00, k; if (AGA && t && t->ColorMap->Type >= COLORMAP_TYPE_V39) { const struct ColorMap *cm = t->ColorMap; k = cm->SpriteResolution > 3 ? cm->SpriteResDefault : cm->SpriteResolution; if (k <= 3) con3 |= k << 6; } w[5] = con3; for (k = 8; k < 14; k += 2) w[(ULONG)k] = AGA ? k == 10 ? 0x180 : 0x106 : 0x1fe; w[9] = con3 | 0x200; w[13] = con3;
        if (t && GfxBase->ActiView->LOFCprList) { k = g_hardware(t); w[3] = 0x200 | (k & HIRES ? (k & SUPERHIRES) == SUPERHIRES ? 0x40 : HIRES : 0) | (GfxBase->ActiView->Modes & LACE ? 4 : 0) | (GfxBase->ChipRevBits0 & GFXF_HR_DENISE ? 1 : 0); } if (AGA) w[15] = w[15] & 0x7fff | (m->ms_Flags & DOUBLE_SPRITES ? 0x8000 : 0); }
}
/* colours from..to of the colour map into the lists. A bank of 32 takes 66 instructions, only the last one can be shorter */
static void colours(struct GfxBase *GfxBase, struct ViewPort *vp, UWORD from, UWORD to)
{
    struct ColorMap *cm = vp->ColorMap; struct CopList *cl; UWORD b; APTR *card = g_card(vp); if (card) { g_ask(card[4], vp, NULL, 0, 0, GfxBase); return; } ObtainSemaphore(GfxBase->ActiViewCprSemaphore); g_mine(GfxBase, vp);
    if ((cl = vp->DspIns) && cl->Count > 2) { const UWORD *h = cm->ColorTable, *l = cm->LowColorBits ? cm->LowColorBits : cm->ColorTable;
        if (!AGA && (g_hardware(vp) & SUPERHIRES) == SUPERHIRES) { struct CopIns *i = cl->CopIns + 1, *e = cl->CopIns + cl->Count; UWORD n = 0; for (; i < e && !(i->OpCode & 3); i++, n++) { UWORD a = i->DESTADDR & 0xfff, c = a - 0x180 >> 1, v; const UWORD *t = c & 16 ? h + 16 : h; if (a < 0x180 || a >= 0x1c0 || c & 16 && cm->Count < 20) break; v = pair(t[(ULONG)(c & 3)], t[(ULONG)(c >> 2 & 3)]); if ((UWORD)i->DESTDATA != v) { i->DESTDATA = v; g_poke(cl, i, n, n); } } }
        else for (b = from & ~31; b <= to; b += 32) { UWORD n = 1 + (AGA ? (b >> 5) * 66 : 0), lo = 0x180, hi = 0x1be, k; struct CopIns *i = cl->CopIns + n, *e = cl->CopIns + cl->Count; const UBYTE *t = (const UBYTE *)(h + b) - 0x180;
            if (from > b) lo += (from - b) * 2; if (to - b < 31) hi = 0x180 + (to - b) * 2;
            /* twice where there are lower halves: the bank's number, then its colours in order */
            for (k = 0; k < 2 && i < e; k++) { if (AGA) { if ((i->OpCode & 3) || (i->DESTADDR & 0xfff) != 0x106 || (i->DESTDATA >> 8 & 0xe0) != b) break; if (i->DESTDATA & 0x200) t = (const UBYTE *)(l + b) - 0x180; i++; n++; } else if (k) break;
                for (; i < e && !(i->OpCode & 3); i++, n++) { UWORD a = i->DESTADDR & 0xfff, v; if (a < lo) { if (a < 0x180) break; continue; } if (a > hi) { if (a >= 0x1c0) break; continue; } v = *(const UWORD *)(t + (ULONG)a); if ((UWORD)i->DESTDATA != v) { i->DESTDATA = v; g_poke(cl, i, n - 1, n - 1); } } } } }
    if (!from) g_above(GfxBase); ReleaseSemaphore(GfxBase->ActiViewCprSemaphore);
}
void g_SetRGB32(register struct ViewPort *x0 R(a0), register ULONG x1 R(d0), register ULONG x2 R(d1), register ULONG x3 R(d2), register ULONG x4 R(d3), register struct GfxBase *x5 R(a6)) { struct ViewPort *vp = x0; ULONG n = x1; struct GfxBase *GfxBase = x5; if (!vp->ColorMap || n >= vp->ColorMap->Count) return; g_SetRGB32CM(vp->ColorMap, n, x2, x3, x4); colours(GfxBase, vp, n, n); }
/* 0..15; what is above 15 changes the upper half as in 3.1 */
#define TWICE(c) ((ULONG)(UBYTE)((c) << 4 | (c)) << 24)
void g_SetRGB4(register struct ViewPort *x0 R(a0), register WORD x1 R(d0), register UBYTE x2 R(d1), register UBYTE x3 R(d2), register UBYTE x4 R(d3), register struct GfxBase *x5 R(a6)) { struct ViewPort *vp = x0; WORD n = x1; struct GfxBase *GfxBase = x5; if (!vp->ColorMap || n < 0 || n >= (WORD)vp->ColorMap->Count) return; g_SetRGB32CM(vp->ColorMap, n, TWICE(x2), TWICE(x3), TWICE(x4)); colours(GfxBase, vp, n, n); }
void g_LoadRGB4(register struct ViewPort *x0 R(a0), register const UWORD *x1 R(a1), register WORD x2 R(d0), register struct GfxBase *x3 R(a6))
{
    struct ViewPort *vp = x0; const UWORD *t = x1; WORD n = x2, k; struct GfxBase *GfxBase = x3; if (!vp->ColorMap) return; if (n > (WORD)vp->ColorMap->Count) n = vp->ColorMap->Count; if (n <= 0) return;
    { UWORD *h = vp->ColorMap->ColorTable, *l = vp->ColorMap->LowColorBits; for (k = n; k; k--, h++) { UWORD c = *t++ & 0xfff; *h = *h & 0x8000 | c; if (l) *l++ = c; } } colours(GfxBase, vp, 0, n - 1);
}
/* how many and which one first, the colours, again, 0 */
void g_LoadRGB32(register struct ViewPort *x0 R(a0), register const ULONG *x1 R(a1), register struct GfxBase *x2 R(a6))
{
    struct ViewPort *vp = x0; const ULONG *t = x1; struct GfxBase *GfxBase = x2; struct ColorMap *cm = vp->ColorMap; UWORD n, c, from = 0xffff, to = 0; UWORD *hi, *lo; if (!cm) return; hi = cm->ColorTable; lo = cm->LowColorBits ? cm->LowColorBits : hi;
    while ((n = ((const UWORD *)t)[0])) { c = ((const UWORD *)t)[1]; t++; if (c < from) from = c; if (c >= cm->Count) { t += 3 * (ULONG)n; continue; }
        { const UBYTE *q = (const UBYTE *)t; UWORD k = cm->Count - c < n ? cm->Count - c : n; UWORD *h = hi + c, *l = lo + c; t += 3 * (ULONG)n; c += k - 1; if (c > to) to = c; for (; k; k--, q += 12) { UWORD r = q[0], g = q[4], b = q[8]; *l++ = (r & 15) << 8 | (g & 15) << 4 | b & 15; *h = *h & 0x8000 | (r & 0xf0) << 4 | g & 0xf0 | b >> 4; h++; } } }
    if (from <= to) colours(GfxBase, vp, from, to);
}
