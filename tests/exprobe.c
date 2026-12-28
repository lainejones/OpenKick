/* SPDX-License-Identifier: MPL-2.0 */
/* exprobe - from outside: how does exec run a task exception? Is Exception() (-66) called through its vector, on which stack? */
#include <stdio.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <dos/dostags.h>
static struct Task *me;
ULONG n, regs[16], ret[8], usp, codeSP, codeRet;
extern void hook(), code(); APTR old;
__asm(".text\n_hook: addq.l #1,_n\n movem.l d0-d7/a0-a7,_regs\n movem.l d0-d7,-(sp)\n movem.l 32(sp),d0-d7\n movem.l d0-d7,_ret\n movem.l (sp)+,d0-d7\n"
      " move.l _old,-(sp)\n rts\n"
      "_code: move.l sp,_codeSP\n move.l (sp),_codeRet\n rts\n");
static void sig(void) { Forbid(); Signal(me, 1UL << 20); Signal(me, SIGBREAKF_CTRL_E); }
int main(void)
{
    int k; APTR oe;
    me = FindTask(0); oe = me->tc_ExceptCode;
    me->tc_ExceptCode = (APTR)code;
    AllocSignal(20); SetExcept(1UL << 20, 1UL << 20);
    Forbid(); old = SetFunction((struct Library *)SysBase, -66, (APTR)hook); CacheClearU(); Permit();
    CreateNewProcTags(NP_Entry, (ULONG)sig, NP_Name, (ULONG)"x", NP_Priority, 1, TAG_END);
    Wait(SIGBREAKF_CTRL_E);
    printf("another task signals: Exception() called %ld times\n", n);
    Signal(me, 1UL << 20);
    printf("we signal ourselves: %ld times\n", n);
    Forbid(); SetFunction((struct Library *)SysBase, -66, old); CacheClearU(); Permit();
    SetExcept(0, 1UL << 20); me->tc_ExceptCode = oe;
    printf("task stack %08lx-%08lx, supervisor stack %08lx-%08lx, task %08lx, SPReg %08lx\nregs", (ULONG)me->tc_SPLower, (ULONG)me->tc_SPUpper, (ULONG)SysBase->SysStkLower, (ULONG)SysBase->SysStkUpper, (ULONG)me, (ULONG)me->tc_SPReg);
    for (k = 0; k < 16; k++) printf(" %08lx", regs[k]);
    printf("\nstack"); for (k = 0; k < 8; k++) printf(" %08lx", ret[k]);
    printf("\nexception code: sp %08lx, returns to %08lx\n", codeSP, codeRet);
    return 0;
}
