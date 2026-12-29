/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: views and what goes with them: beginnings, user copper lists, super bitmaps */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <graphics/copper.h>
#include <graphics/view.h>
#include <hardware/custom.h>
#include "graphics.h"
#include "view.h"
#include <inline/graphics.h>
#define hw ((volatile struct Custom *)0xdff000)
static void clear(void *m, WORD words) { UWORD *p = m; while (words-- > 0) *p++ = 0; }

void g_InitView(register struct View *v R(a1)) { clear(v, sizeof(*v) / 2); v->DyOffset = 0x2c; v->DxOffset = 0x81; }
void g_InitVPort(register struct ViewPort *v R(a0)) { clear(v, sizeof(*v) / 2); v->SpritePriorities = 0x24; }
/* the line can change between the two halves */
LONG g_VBeamPos(void) { UWORD a, b; do { a = hw->vposr & 7; b = hw->vhposr >> 8; } while (a != (hw->vposr & 7)); return a << 8 | b; }
struct DBufInfo *g_AllocDBufInfo(register struct ViewPort *vp R(a0)) { return AllocMem(sizeof(struct DBufInfo), MEMF_PUBLIC | MEMF_CLEAR); }
/* it may still wait for its frame */
void g_FreeDBufInfo(register struct DBufInfo *x0 R(a1), register struct GfxBase *x1 R(a6)) { struct DBufInfo *d = x0; if (d) { g_notlater(x1, d); FreeMem(d, sizeof(*d)); } }

/* ---- user copper lists ---- */
static struct CopList *block(WORD n)
{
    struct CopList *c = AllocMem(COPLIST, MEMF_PUBLIC | MEMF_CLEAR); if (!c) return NULL; if (!(c->CopIns = c->CopPtr = AllocMem(INSTR(n), MEMF_PUBLIC | MEMF_CLEAR))) { FreeMem(c, COPLIST); return NULL; } c->MaxCount = n; return c;
}
void g_FreeCopList(register struct CopList *x0 R(a0)) { struct CopList *c = x0, *n; for (; c; c = n) { n = c->Next; if (c->CopIns) FreeMem(c->CopIns, INSTR(c->MaxCount)); FreeMem(c, COPLIST); } }
struct CopList *g_UCopperListInit(register struct UCopList *x0 R(a0), register LONG x1 R(d0))
{
    struct UCopList *u = x0; WORD n = x1; struct CopList *c; struct CopIns *i; if (!u || n <= 0) return NULL;
    if (!(c = u->FirstCopList)) { if (!(c = block(n))) return NULL; u->FirstCopList = c; }
    else { if (n > c->MaxCount) { if (!(i = AllocMem(INSTR(n), MEMF_PUBLIC | MEMF_CLEAR))) return NULL; if (c->CopIns) FreeMem(c->CopIns, INSTR(c->MaxCount)); c->CopIns = i; c->MaxCount = n; } c->CopPtr = c->CopIns; c->Count = 0; }
    return u->CopList = c;
}
/* a full block: the last instruction moves to the next one, the way there takes its place. Following blocks stay when a list is begun anew */
#define ROOM(c) ((c) && (c)->Count < (c)->MaxCount)
LONG g_CMove(register struct UCopList *u R(a1), register LONG a R(d0), register LONG v R(d1)) { struct CopList *c = u->CopList; struct CopIns *i; if (!ROOM(c)) return FALSE; i = c->CopPtr; i->OpCode = COPPER_MOVE; i->DESTADDR = a; i->DESTDATA = v; return TRUE; }
LONG g_CWait(register struct UCopList *u R(a1), register LONG v R(d0), register LONG h R(d1)) { struct CopList *c = u->CopList; struct CopIns *i; if (!ROOM(c)) return FALSE; i = c->CopPtr; i->OpCode = COPPER_WAIT; i->VWAITPOS = v; i->HWAITPOS = h; return TRUE; }
void g_CBump(register struct UCopList *x0 R(a1))
{
    struct UCopList *u = x0; struct CopList *c = u->CopList, *n; if (!ROOM(c)) return; c->CopPtr++; c->Count++;
    if (c->Count < c->MaxCount) return; if (!(n = c->Next)) { if (!(n = block(16))) return; c->Next = n; }
    n->CopIns[0] = *--c->CopPtr; c->CopPtr->OpCode = CPRNXTBUF; c->CopPtr->NXTLIST = n; n->CopPtr = n->CopIns + 1; n->Count = 1; u->CopList = n;
}

/* ---- super bitmaps: the layer's contents there and back, also what is kept of its hidden parts ---- */
static void sync(struct GfxBase *GfxBase, struct Layer *l, BOOL back)
{
    struct ClipRect *c; struct BitMap *s = l->SuperBitMap, *b = l->rp->BitMap; if (!s) return;
    for (c = l->ClipRect; c; c = c->Next) { WORD x = c->bounds.MinX, y = c->bounds.MinY, w = c->bounds.MaxX - x + 1, h = c->bounds.MaxY - y + 1, X = x - l->bounds.MinX + l->Scroll_X, Y = y - l->bounds.MinY + l->Scroll_Y; struct BitMap *m = b;
        if (c->obscured) { if (!(m = c->BitMap)) continue; x &= 15; y = 0; } if (back) BltBitMap(s, X, Y, m, x, y, w, h, 0xc0, 0xff, NULL); else BltBitMap(m, x, y, s, X, Y, w, h, 0xc0, 0xff, NULL); }
}
void g_SyncSBitMap(register struct Layer *l R(a0), register struct GfxBase *GfxBase R(a6)) { sync(GfxBase, l, FALSE); }
void g_CopySBitMap(register struct Layer *l R(a0), register struct GfxBase *GfxBase R(a6)) { sync(GfxBase, l, TRUE); }
