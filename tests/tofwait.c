/* SPDX-License-Identifier: MPL-2.0 */
/* tofwait: what stands in TOF_WaitQ while a program is in WaitTOF(), looked at by an interrupt server ahead of graphics.library's own; and whose the frame interrupt is. "tofwait who": only that */
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <hardware/intbits.h>
#include <stdio.h>
#include <string.h>
struct GfxBase *GfxBase;
static struct { ULONG n, at, sig, wait; ULONG w[12]; } seen; static UBYTE idle[544], during[544], past[544]; static struct Task *me; static UWORD count;
static ULONG look(void)
{
    ULONG *p = (ULONG *)GfxBase->TOF_WaitQ.lh_Head; WORD i; count = 0; { struct Node *n; for (n = GfxBase->TOF_WaitQ.lh_Head; n->ln_Succ && count < 9; n = n->ln_Succ) count++; }
    if (count && !seen.n && me->tc_State == TS_WAIT) { seen.at = (ULONG)p; seen.sig = me->tc_SigAlloc; seen.wait = me->tc_SigWait; for (i = 0; i < 12; i++) seen.w[i] = p[i]; seen.n = count; CopyMem(GfxBase, during, 544); } return 0;
}
static WORD left = -1; static ULONG got, state, after[5];
static ULONG later(void) { struct Node *n; WORD i; if (seen.n && left < 0) { left = 0; CopyMem(GfxBase, past, 544); for (n = GfxBase->TOF_WaitQ.lh_Head; n->ln_Succ && left < 9; n = n->ln_Succ) left++; got = me->tc_SigRecvd; state = me->tc_State; for (i = 0; i < 5; i++) after[i] = ((ULONG *)seen.at)[i]; } return 0; }
int main(int argc, char **argv)
{
    struct Interrupt s, t; int i; GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 0); me = FindTask(NULL);
    printf("%-14s frame interrupt at %08lx%s\n", argc > 1 ? argv[1] : "", (ULONG)GfxBase->vbsrv.is_Code, (ULONG)GfxBase->vbsrv.is_Code >= 0xf80000 ? " (ROM)" : "");
    if (argc < 2) {
        memset(&s, 0, sizeof(s)); s.is_Node.ln_Type = NT_INTERRUPT; s.is_Node.ln_Pri = 50; s.is_Node.ln_Name = "tofwait"; s.is_Code = (void (*)())look; AddIntServer(INTB_VERTB, &s); t = s; t.is_Node.ln_Pri = 5; t.is_Code = (void (*)())later; AddIntServer(INTB_VERTB, &t); WaitTOF(); seen.n = 0; left = -1; Disable(); CopyMem(GfxBase, idle, 544); Enable(); for (i = 0; i < 3; i++) WaitTOF(); RemIntServer(INTB_VERTB, &s); RemIntServer(INTB_VERTB, &t);
        printf("task %08lx stack %08lx..%08lx, waits for %08lx, allocated %08lx, %ld in the queue, first at %08lx:\n", (ULONG)me, (ULONG)me->tc_SPLower, (ULONG)me->tc_SPUpper, seen.wait, seen.sig, seen.n, seen.at); for (i = 0; i < 12; i++) printf(" %08lx", seen.w[i]); printf("\nafter graphics' server: %d in the queue, signals %08lx, state %ld:", left, got, state); for (i = 0; i < 5; i++) printf(" %08lx", after[i]); printf("\nGfxBase, offset: idle, waiting, after the interrupt:"); for (i = 0; i < 544; i++) if (idle[i] != during[i] || during[i] != past[i]) printf(" %d: %02x %02x %02x;", i, idle[i], during[i], past[i]); printf("\n");
    }
    CloseLibrary((struct Library *)GfxBase); return 0;
}
