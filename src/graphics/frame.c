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
    struct Node *w; struct DBufInfo *d, **p; GfxBase->VBCounter++;
    /* CIA B counts the lines, for QBSBlit() */
    { volatile UBYTE *c = (volatile UBYTE *)0xbfd000; c[0xa00] = 0; c[0x900] = 0; c[0x800] = 0; }
    /* which list the copper goes to when its first one is through, on line 12 */
    hw->cop2lc = (ULONG)(GfxBase->Modes & LACE && !(hw->vposr & 0x8000) ? GfxBase->SHFlist : GfxBase->LOFlist);
    for (w = GfxBase->TOF_WaitQ.lh_Head; w->ln_Succ; w = w->ln_Succ) Signal((struct Task *)w->ln_Name, 1UL << w->ln_Pri);
    for (p = (struct DBufInfo **)&GfxBase->DBList; (d = *p); ) { if (d->dbi_Count1 && !--d->dbi_Count1) ReplyMsg(&d->dbi_SafeMessage); if (!--d->dbi_Count2) { *p = d->dbi_Link1; if (d->dbi_DispMessage.mn_ReplyPort) ReplyMsg(&d->dbi_DispMessage); } else p = (struct DBufInfo **)&d->dbi_Link1; }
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
void g_LoadView(register struct View *x0 R(a1), register struct GfxBase *x1 R(a6))
{
    struct View *v = x0; struct GfxBase *GfxBase = x1; struct MonitorSpec *m = (struct MonitorSpec *)g_monitor(GfxBase, x0); ObtainSemaphore(GfxBase->ActiViewCprSemaphore); Disable();
    if (v && v->LOFCprList) {
        GfxBase->LOFlist = v->LOFCprList->start; if (v->Modes & LACE && v->SHFCprList) { GfxBase->SHFlist = v->SHFCprList->start; GfxBase->Modes = v->Modes | LACE; } else GfxBase->Modes = v->Modes & ~LACE;
        GfxBase->current_monitor = m; GfxBase->MonitorFlags = m->ms_Flags; GfxBase->current_tot_rows = m->total_rows; GfxBase->current_tot_cclks = m->total_colorclocks; GfxBase->MaxDisplayRow = m->total_rows - 1; GfxBase->MaxDisplayColumn = m->DeniseMaxDisplayColumn; GfxBase->MinDisplayColumn = m->DeniseMinDisplayColumn;
    } else { v = NULL; GfxBase->LOFlist = GfxBase->copinit->wait_forever; GfxBase->Modes = 0; GfxBase->current_monitor = NULL; GfxBase->MonitorFlags = 0; m = GfxBase->default_monitor; }
    GfxBase->ActiView = x0; GfxBase->SpecialCounter++; g_above(GfxBase); g_beam(GfxBase, m); Enable(); ReleaseSemaphore(GfxBase->ActiViewCprSemaphore);
}
void g_ChangeVPBitMap(register struct ViewPort *x0 R(a0), register struct BitMap *x1 R(a1), register struct DBufInfo *x2 R(a2), register struct GfxBase *x3 R(a6))
{
    struct ViewPort *vp = x0; struct DBufInfo *d = x2; struct GfxBase *GfxBase = x3; Geometry g; LONG l; UWORD wait = 1; vp->RasInfo->BitMap = x1;
    if (g_rescroll(GfxBase, vp, &g)) { l = g_VBeamPos(); if (l < (LONG)g.top - (LONG)g_CalcIVG(GfxBase->ActiView, vp, GfxBase) - 1) wait = 0; } else g.bottom = 0;
    /* the old one is no longer needed if its picture has not begun yet, or is over; the new one was seen once when the frame that shows all of it ends */
    if (!d || !d->dbi_SafeMessage.mn_ReplyPort && !d->dbi_DispMessage.mn_ReplyPort) return; Disable(); d->dbi_Count2 = wait + 1; d->dbi_Count1 = 0; if (wait && g_VBeamPos() < (LONG)g.bottom) d->dbi_Count1 = d->dbi_SafeMessage.mn_ReplyPort ? 1 : 0; else if (d->dbi_SafeMessage.mn_ReplyPort) ReplyMsg(&d->dbi_SafeMessage);
    { struct DBufInfo *o; for (o = GfxBase->DBList; o && o != d; o = o->dbi_Link1) ; if (!o) { d->dbi_Link1 = GfxBase->DBList; GfxBase->DBList = d; } } Enable();
}
