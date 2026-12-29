/* SPDX-License-Identifier: MPL-2.0 */
/* reqstack: how much stack a program needs until a requester stands: for a variable, a file and a drawer on a volume that is not there, and for EasyRequest() itself. Answers every requester with its right gadget */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <dos/dostags.h>
#include <dos/var.h>
#include <intuition/intuitionbase.h>
#include <stdio.h>
#define SIZE 24000
#define MARK 0x5a5aa5a5
static volatile WORD kind, ready; static ULONG *low, *from; static struct Task *kid;
static void body(void)
{
    char b[40]; struct Process *me = (struct Process *)FindTask(0); ULONG *p; BPTR l; low = me->pr_Task.tc_SPLower; from = (ULONG *)((ULONG)b & ~3) - 40; for (p = low; p < from; p++) *p = MARK;
    me->pr_WindowPtr = 0; ready = 1;
    if (kind == 0) GetVar((STRPTR)"NoSuch", b, 40, GVF_GLOBAL_ONLY); else if (kind == 1) { if ((l = Open((STRPTR)"NOVOL:x", MODE_OLDFILE))) Close(l); } else if (kind == 2) { if ((l = Lock((STRPTR)"NOVOL:x", ACCESS_READ))) UnLock(l); }
    else { static struct EasyStruct e = { sizeof(e), 0, "A title", "One line\nand another", "Yes|No" }; EasyRequestArgs(0, &e, 0, 0); }
    Forbid(); ready = 2;
}
static void entry(void) { body(); }
int main(void)
{
    static const char *n[] = { "GetVar, no ENV:", "Open", "Lock", "EasyRequest" }; struct Process *p; ULONG *q; int i;
    for (kind = 0; kind < 4; kind++) {
        ready = 0; if (!(p = CreateNewProcTags(NP_Entry, (ULONG)entry, NP_StackSize, SIZE, NP_Name, (ULONG)"reqkid", TAG_END))) return 20; kid = (struct Task *)p;
        for (i = 0; i < 100 && !ready; i++) Delay(2);
        Delay(60); Forbid(); for (q = low; *q == MARK; q++) ; Permit(); printf("%s: %ld bytes\n", n[kind], (ULONG)from - (ULONG)q); fflush(stdout);
        for (i = 0; i < 20 && ready != 2; i++) {        /* a click on the right gadget by hand: the message goes to the window's port */
            struct Window *w; struct Gadget *g; ULONG k = LockIBase(0); w = IntuitionBase->ActiveWindow; for (g = w ? w->FirstGadget : 0; g; g = g->NextGadget) if (!(g->GadgetType & GTYP_SYSGADGET) && g->GadgetID == 0) break; UnlockIBase(k);
            if (w && g && w->UserPort && w->UserPort->mp_SigTask == kid) { static struct IntuiMessage m[4]; m[kind].ExecMessage.mn_Length = sizeof(*m); m[kind].Class = IDCMP_GADGETUP; m[kind].IAddress = g; m[kind].IDCMPWindow = w; PutMsg(w->UserPort, &m[kind].ExecMessage); Delay(50); break; } Delay(5);
        }
        if (ready != 2) { printf("still there\n"); break; }
    }
    printf("ended\n"); fflush(stdout); return 0;
}
