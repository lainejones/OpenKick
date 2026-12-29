/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: what happens with the frames: waiting for them, showing another view or another bitmap */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include "graphics.h"
#include "view.h"
#define hw ((volatile struct Custom *)0xdff000)
/* who waits stands in TOF_WaitQ with the task as the name of its node and the number of the signal as its priority, as in 3.1: Picasso96 brings a frame interrupt of its own, which wakes them too. The interrupt only signals; who waited takes itself out (tests/tofwait.c) */

/* the vertical blank: counts, wakes who waits for it, sends the messages of ChangeVPBitMap */
void g_frame(struct GfxBase *GfxBase)
{
    struct Node *w; Later *d, **p; GfxBase->VBCounter++;
    /* CIA B counts the lines, for QBSBlit() */
    { volatile UBYTE *c = (volatile UBYTE *)0xbfd000; c[0xa00] = 0; c[0x900] = 0; c[0x800] = 0; }
    /* which list the copper goes to when its first one is through, on line 12 */
    hw->cop2lc = (ULONG)(GfxBase->Modes & LACE && !(hw->vposr & 0x8000) ? GfxBase->SHFlist : GfxBase->LOFlist);
    for (w = GfxBase->TOF_WaitQ.lh_Head; w->ln_Succ; w = w->ln_Succ) Signal((struct Task *)w->ln_Name, 1UL << w->ln_Pri);
    for (p = (Later **)&GfxBase->DBList; (d = *p); ) if (!--d->count) { *p = d->next; ReplyMsg(&d->m); } else p = &d->next;
}
void g_WaitTOF(register struct GfxBase *x0 R(a6))
{
    struct GfxBase *GfxBase = x0; struct Node w; ULONG n; w.ln_Name = (char *)FindTask(NULL); w.ln_Pri = SIGB_SINGLE; w.ln_Type = 0; SetSignal(0, SIGF_SINGLE); Disable(); n = GfxBase->VBCounter; AddTail(&GfxBase->TOF_WaitQ, &w); Enable();
    /* the counter says that a frame is over: a signal alone can be from somebody else. None may be left behind either */
    do Wait(SIGF_SINGLE); while (*(volatile ULONG *)&GfxBase->VBCounter == n); Disable(); Remove(&w); SetSignal(0, SIGF_SINGLE); Enable();
}
/* until the beam is below the viewport; a frame that ends meanwhile will do as well */
void g_WaitBOVP(register struct ViewPort *x0 R(a0), register struct GfxBase *x1 R(a6))
{
    struct ViewPort *vp = x0; struct GfxBase *GfxBase = x1; struct View *v = GfxBase->ActiView; Geometry g; ULONG n = GfxBase->VBCounter; if (!v || g_geometry(GfxBase, v, vp, &g)) return;
    while (g_VBeamPos() < (LONG)g.bottom && GfxBase->VBCounter - n < 2) ;
}
/* LoadView() and MrgCop() are only the way to the monitor's own functions: Picasso96 puts its screens there. What follows is what every monitor has at first (g_newmonitor), called through own.S.
   As 3.1 has it: the view on the stack, GfxBase in a6, nothing locked. KillView gets the monitor that is left, in a0, under the semaphore; with no view at all it is asked before the old one is forgotten */
void g_LoadView(register struct View *x0 R(a1), register struct GfxBase *x1 R(a6))
{
    struct View *v = x0; struct GfxBase *GfxBase = x1; if (v) { g_hook(GfxBase, (void *)g_monitor(GfxBase, v)->ms_LoadView, v); return; } g_loadview(NULL, GfxBase);
}
static void leave(struct GfxBase *GfxBase, struct MonitorSpec *m) { if (m && m->ms_KillView) g_hook(GfxBase, (void *)m->ms_KillView, m); }
void g_loadview(register struct View *x0 R(a1), register struct GfxBase *x1 R(a6))
{
    struct View *v = x0; struct GfxBase *GfxBase = x1; struct MonitorSpec *m = (struct MonitorSpec *)g_monitor(GfxBase, x0), *was; ObtainSemaphore(GfxBase->ActiViewCprSemaphore); was = GfxBase->current_monitor; if (!v) { GfxBase->ActiView = NULL; leave(GfxBase, was); was = NULL; } Disable();
    if (v && v->LOFCprList) {
        GfxBase->LOFlist = v->LOFCprList->start; if (v->Modes & LACE && v->SHFCprList) { GfxBase->SHFlist = v->SHFCprList->start; GfxBase->Modes = v->Modes | LACE; } else GfxBase->Modes = v->Modes & ~LACE;
        GfxBase->current_monitor = m; GfxBase->MonitorFlags = m->ms_Flags; GfxBase->current_tot_rows = m->total_rows; GfxBase->current_tot_cclks = m->total_colorclocks; GfxBase->MaxDisplayRow = m->total_rows - 1; GfxBase->MaxDisplayColumn = m->DeniseMaxDisplayColumn; GfxBase->MinDisplayColumn = m->DeniseMinDisplayColumn;
    } else { v = NULL; GfxBase->LOFlist = GfxBase->copinit->wait_forever; GfxBase->Modes = 0; GfxBase->current_monitor = NULL; GfxBase->MonitorFlags = 0; m = GfxBase->default_monitor; }
    GfxBase->ActiView = x0; GfxBase->SpecialCounter++; g_above(GfxBase); Enable(); g_beam(GfxBase, m); if (was != m) leave(GfxBase, was); ReleaseSemaphore(GfxBase->ActiViewCprSemaphore);
}
static void later(struct GfxBase *GfxBase, APTR *half, ULONG frames) { Later *l = (Later *)half; l->count = frames; l->next = GfxBase->DBList; GfxBase->DBList = l; }
void g_notlater(struct GfxBase *GfxBase, struct DBufInfo *d) { Later *l, **p = (Later **)&GfxBase->DBList; Disable(); while ((l = *p)) if (l == (Later *)&d->dbi_Link1 || l == (Later *)&d->dbi_Link2) *p = l->next; else p = &l->next; Enable(); }
void g_ChangeVPBitMap(register struct ViewPort *x0 R(a0), register struct BitMap *x1 R(a1), register struct DBufInfo *x2 R(a2), register struct GfxBase *x3 R(a6))
{
    struct ViewPort *vp = x0; struct DBufInfo *d = x2; struct GfxBase *GfxBase = x3; Geometry g; LONG l; UWORD wait = 1; vp->RasInfo->BitMap = x1;
    if (g_rescroll(GfxBase, vp, &g)) { l = g_VBeamPos(); if (l < (LONG)g.top - (LONG)g_CalcIVG(GfxBase->ActiView, vp, GfxBase) - 1) wait = 0; } else g.bottom = 0;
    /* the old one is no longer needed if its picture has not begun yet, or is over; the new one was seen once when the frame that shows all of it ends */
    if (!d || !d->dbi_SafeMessage.mn_ReplyPort && !d->dbi_DispMessage.mn_ReplyPort) return; Disable(); g_notlater(GfxBase, d); if (d->dbi_SafeMessage.mn_ReplyPort) { if (wait && g_VBeamPos() < (LONG)g.bottom) later(GfxBase, &d->dbi_Link1, 1); else ReplyMsg(&d->dbi_SafeMessage); }
    if (d->dbi_DispMessage.mn_ReplyPort) later(GfxBase, &d->dbi_Link2, wait + 1); Enable();
}
