/* SPDX-License-Identifier: MPL-2.0 */
/* wbwin: what other programs see of Workbench's windows */
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <stdio.h>
int main(void)
{
    struct Screen *s = LockPubScreen("Workbench"); struct Window *w; ULONG l; if (!s) { printf("no screen\n"); return 5; }
    printf("screen title '%s' default '%s' flags %x font %s %d\n", s->Title ? s->Title : (UBYTE *)"-", s->DefaultTitle ? s->DefaultTitle : (UBYTE *)"-", s->Flags, s->Font ? s->Font->ta_Name : (STRPTR)"-", s->Font ? s->Font->ta_YSize : 0);
    { struct TextFont *f = GfxBase->DefaultFont; printf("default font %s %d\n", f->tf_Message.mn_Node.ln_Name, f->tf_YSize); }
    l = LockIBase(0);
    for (w = s->FirstWindow; w; w = w->NextWindow) {
        struct MsgPort *p = w->UserPort, *q = w->WindowPort; struct Task *t = p ? p->mp_SigTask : 0; struct Menu *m = w->MenuStrip;
        printf("window '%s' screentitle '%s' %d,%d %dx%d min %d %d max %d %d\n flags %lx idcmp %lx more %lx borders %d %d %d %d reqs %d gadget %d checkmark %d ptr %d detail %d block %d\n", w->Title ? w->Title : (UBYTE *)"(none)", w->ScreenTitle ? w->ScreenTitle : (UBYTE *)"(none)", w->LeftEdge, w->TopEdge, w->Width, w->Height, w->MinWidth, w->MinHeight, w->MaxWidth, w->MaxHeight, w->Flags, w->IDCMPFlags, w->MoreFlags, w->BorderLeft, w->BorderTop, w->BorderRight, w->BorderBottom, w->ReqCount, w->FirstGadget != 0, w->CheckMark != 0, w->Pointer != 0, w->DetailPen, w->BlockPen);
        printf(" port %d name '%s' flags %d task '%s' type %d pri %d; windowport %d; userdata %d ext %d ifont %s parent %d rport %s %d\n", p != 0, p && p->mp_Node.ln_Name ? p->mp_Node.ln_Name : "(none)", p ? p->mp_Flags : 0, t && t->tc_Node.ln_Name ? t->tc_Node.ln_Name : "(none)", t ? t->tc_Node.ln_Type : 0, t ? t->tc_Node.ln_Pri : 0, q != 0, w->UserData != 0, w->ExtData != 0, w->IFont ? w->IFont->tf_Message.mn_Node.ln_Name : "-", w->Parent != 0, w->RPort->Font->tf_Message.mn_Node.ln_Name, w->RPort->Font->tf_YSize);
        for (; m; m = m->NextMenu) printf(" menu '%s' %d,%d %dx%d flags %x\n", m->MenuName, m->LeftEdge, m->TopEdge, m->Width, m->Height, m->Flags);
    }
    UnlockIBase(l); UnlockPubScreen(0, s);
    { struct Task *t; Forbid(); t = FindTask("Workbench"); printf("task Workbench %d type %d pri %d; port WORKBENCH %d Workbench %d\n", t != 0, t ? t->tc_Node.ln_Type : 0, t ? t->tc_Node.ln_Pri : 0, FindPort("WORKBENCH") != 0, FindPort("Workbench") != 0); Permit(); }
    return 0;
}
