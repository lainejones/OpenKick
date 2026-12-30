/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: one copper list for each frame out of the lists of all viewports, and which view is shown */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include "graphics.h"
#include "view.h"
#define NOWHERE 0x7fff
/* one list on its way: where it is, and the line and column its next instructions wait for */
typedef struct { struct CopList *list; struct CopIns *i; WORD left, line, base, dy, lead, column, clip; UBYTE lace, scan, user, begun; } Source;

void g_FreeCprList(register struct cprlist *x0 R(a0)) { struct cprlist *c = x0, *n; for (; c; c = n) { n = c->Next; if (c->start) FreeMem(c->start, CPR(c->MaxCount)); FreeMem(c, sizeof(*c)); } }

/* the next instruction for this frame, NULL at the end. What fills a block goes on in the next one */
static struct CopIns *next(Source *s, UWORD not)
{
    struct CopIns *i; while (s->list) { if (s->left <= 0) { s->list = NULL; break; } i = s->i++; s->left--; if ((i->OpCode & 3) == CPRNXTBUF) { if ((s->list = i->NXTLIST)) s->i = s->list->CopIns, s->left = s->list->Count; continue; } if (i->OpCode & not) continue; return i; } return NULL;
}
/* line and column of a wait; the end is one for line 10000 */
static void where(Source *s, const struct CopIns *i)
{
    WORD v = i->VWAITPOS; if (v >= 10000) { s->list = NULL; return; } if (s->lace) v = v + s->dy + 1 >> 1; else if (s->scan && s->lead) v = (s->dy << 1) - s->lead; else v = v + s->dy << s->scan; s->line = s->base + v; s->column = i->HWAITPOS; if (i->VWAITPOS >= s->clip) s->left = 0;
}
static UWORD *merge(Source *s, Source *end, UWORD not, UWORD *to, WORD rows, UWORD clocks)
{
    WORD line = -0x7fff, column = 0; BOOL below = FALSE; Source *q, *m; struct CopIns *i;
    for (q = s; q < end; q++) if ((i = next(q, not))) { if ((i->OpCode & 3) == COPPER_WAIT) where(q, i); else q->i--, q->left++, q->line = -0x7fff, q->column = 0; }
    for (;;) {
        for (m = NULL, q = s; q < end; q++) if (q->list && (!m || q->line < m->line || q->line == m->line && q->column < m->column)) m = q; if (!m) return to;
        /* where this list begins, its wait included */
        if (!m->begun) { m->begun = TRUE; if (not == CPR_NT_SHT) m->list->CopLStart = to; else m->list->CopSStart = to; }
        if (m->line != line || m->column != column) { WORD v = m->line; UBYTE h = m->column; line = v; column = m->column; if (v < (m->user ? 0 : 5)) v = m->user ? 0 : 5; if (v >= rows) v = rows - 1; if (v > 255 && !below) { *to++ = 0xff00 | clocks - 3 | 1; *to++ = 0xfffe; below = TRUE; } if (h > clocks) h = clocks; *to++ = v << 8 | h | 1; *to++ = 0xfffe; }
        for (;;) { WORD n = m->left; if (m->list && n > 0) { UWORD stop = not | 3; i = m->i; while (!(i->OpCode & stop)) { *(ULONG *)to = *(ULONG *)&i->DESTADDR & 0x0fffffff; to += 2; i++; if (!--n) break; } m->i = i; m->left = n; }     /* moves in a row, nearly everything */
            if (!(i = next(m, not))) break; if ((i->OpCode & 3) == COPPER_WAIT) { where(m, i); break; } *to++ = i->DESTADDR & 0x0fff; *to++ = i->DESTDATA; }
    }
}
/* a list with room for n instructions: the one that is there if it is large enough */
static struct cprlist *room(struct GfxBase *GfxBase, struct cprlist *c, WORD n)
{
    UWORD *p, *was; if (c && c->MaxCount >= n) return c; if (!(p = AllocMem(CPR(n), MEMF_CHIP | MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    if (!c) { if (!(c = AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR))) { FreeMem(p, CPR(n)); return NULL; } } else { was = c->start; *(ULONG *)p = 0xfffffffe; if (GfxBase->LOFlist == was) GfxBase->LOFlist = p; if (GfxBase->SHFlist == was) GfxBase->SHFlist = p; if (was) FreeMem(was, CPR(c->MaxCount)); } c->start = p; c->MaxCount = n; return c;
}
/* The old Denise: the window is open to the end of the frame and the copper switches the planes off (vport.c). With 4 planes in hires a line leaves it hardly a cycle, and if it misses the end
   of line 255, what lies behind the bitmap is shown below the screen. So the last window ends where the lowest viewport does. Only below line 255: diwstop has bit 8 = not bit 7 there */
static void bottom(struct GfxBase *GfxBase, struct View *view, UWORD *p, const UWORD *end)
{
    struct ViewPort *vp; Geometry g; UWORD low = 0, *stop = NULL; for (vp = view->ViewPort; vp; vp = vp->Next) if (!(vp->Modes & VP_HIDE) && !g_geometry(GfxBase, view, vp, &g) && (UWORD)g.bottom > low) low = g.bottom;
    for (; p < end; p += 2) if (*p == 0x090) stop = p + 1; if (stop && low > 255) *stop = low << 8 | *stop & 255;
}
/* the monitor's own function does it, see g_LoadView */
ULONG g_MrgCop(register struct View *x0 R(a1), register struct GfxBase *x1 R(a6))
{
    struct View *v = x0; struct GfxBase *GfxBase = x1; ULONG err = g_hook(GfxBase, (void *)g_monitor(GfxBase, v)->ms_MrgCop, v); if (!err) GfxBase->SpecialCounter++; return err;
}
ULONG g_mrgcop(register struct View *x0 R(a1), register struct GfxBase *x1 R(a6))
{
    struct View *view = x0; struct GfxBase *GfxBase = x1; struct ViewPort *vp; struct CopList *l; WORD n = 10, k = 0; Source *s, *q; struct cprlist *a, *b = NULL; ULONG err = MCOP_NO_MEM; BOOL lace = view->Modes & LACE; UWORD *p; const struct MonitorSpec *mon = g_monitor(GfxBase, view); WORD rows = mon->total_rows; UWORD clocks = mon->total_colorclocks, m;
    ObtainSemaphore(GfxBase->ActiViewCprSemaphore);
    for (vp = view->ViewPort; vp; vp = vp->Next) if (!(vp->Modes & VP_HIDE)) { UWORD j; for (j = 0; j < 4; j++) { if (!(l = j == 0 ? vp->DspIns : j == 1 ? vp->SprIns : j == 2 ? vp->ClrIns : vp->UCopIns ? vp->UCopIns->FirstCopList : NULL)) { if (!j) break; continue; } for (k++; l; l = l->Next) n += l->Count; } }
    if (!k) err = MCOP_NOP;
    else if ((s = AllocVec(k * (ULONG)sizeof(Source), MEMF_PUBLIC))) {
        if ((a = room(GfxBase, view->LOFCprList, n))) { view->LOFCprList = a; if (!lace || (b = room(GfxBase, view->SHFCprList, n))) { UWORD t; if (!lace) { g_FreeCprList(view->SHFCprList); } view->SHFCprList = b;
            for (t = 0; t <= (lace ? 1 : 0); t++) {
                for (q = s, vp = view->ViewPort; vp; vp = vp->Next) if (!(vp->Modes & VP_HIDE)) { UWORD j; m = g_hardware(vp); for (j = 0; j < 4; j++) { if (!(l = j == 0 ? vp->DspIns : j == 1 ? vp->SprIns : j == 2 ? vp->ClrIns : vp->UCopIns ? vp->UCopIns->FirstCopList : NULL)) { if (!j) break; continue; }
                    q->begun = FALSE; if (!t) l->CopLStart = l->CopSStart = NULL; q->list = l; q->i = l->CopIns; q->left = l->Count; q->user = j; q->lace = m & LACE ? 1 : 0; q->scan = m & DOUBLESCAN ? 1 : 0; q->clip = j == 3 && vp->ColorMap && vp->ColorMap->Flags & 0x20 ? vp->DHeight : 0x7fff; q->base = view->DyOffset; q->dy = vp->DyOffset; q->lead = j ? 0 : g_lines(GfxBase, mon, l->Count, 0); q++; } }
                p = merge(s, q, t ? CPR_NT_LOF : CPR_NT_SHT, t ? b->start : a->start, rows, clocks);
                if (!(GfxBase->ChipRevBits0 & GFXF_HR_DENISE)) bottom(GfxBase, view, t ? b->start : a->start, p);
                /* the other frame comes next, also if the interrupt is late */
                if (lace) { ULONG o = (ULONG)(t ? a : b)->start; *p++ = 0x084; *p++ = o >> 16; *p++ = 0x086; *p++ = o; } *p++ = 0xffff; *p = 0xfffe;
            } err = MCOP_OK; } }
        FreeVec(s); }
    if (!err) CacheClearU(); ReleaseSemaphore(GfxBase->ActiViewCprSemaphore); return err;
}
