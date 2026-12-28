/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: the little things the other files need from the machine, see dos.h. No data of its own: this lives in the ROM */
#include "dos.h"
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (*(struct ExecBase **)4)

UBYTE up(UBYTE c) { return c < 'a' ? c : c <= 'z' ? c - 32 : c >= 0xe0 && c <= 0xfe && c != 0xf7 ? c - 32 : c; }
APTR getmem(ULONG size) { return AllocVec(size, MEMF_ANY); }
void freemem(APTR p) { FreeVec(p); }
void seterr(LONG code) { struct Process *me = (struct Process *)FindTask(0); if (me->pr_Task.tc_Node.ln_Type == NT_PROCESS) me->pr_Result2 = code; }
LONG inget(struct DosLibrary *DOSBase) { return FGetC(Input()); }
void inunget(struct DosLibrary *DOSBase) { UnGetC(Input(), -1); }
void prompt(struct DosLibrary *DOSBase, STRPTR text) { BPTR o = Output(); FPuts(o, text); FPuts(o, ": "); Flush(o); }
void o_now(struct DateStamp *d, struct DosLibrary *DOSBase) { DateStamp(d); }

/* o_GetText(), or what locale.library has put in its place */
const char *systext(LONG code, struct DosLibrary *dos)
{
    register LONG d1 __asm("d1") = code; register struct DosLibrary *a6 __asm("a6") = dos; register const char *d0 __asm("d0");
    __asm volatile("jsr a6@(-978:W)" : "=r"(d0), "+r"(d1) : "r"(a6) : "a0", "a1", "cc", "memory");
    return d0 && *d0 ? d0 : 0;
}

BOOL starflag(struct DosLibrary *DOSBase) { return (DOSBase->dl_Root->rn_Flags & RNF_WILDSTAR) != 0; }

/* leaves 300 bytes for interrupts. On a stack that the task structure does not know, a shell's of 1.3 for example: 3000 bytes from here */
UBYTE *stacklow(void)
{
    struct Task *me = FindTask(0); UBYTE *sp, *low = me->tc_SPLower;
    __asm("move.l sp,%0" : "=g"(sp));
    return sp > low && sp <= (UBYTE *)me->tc_SPUpper ? low + 300 : sp - 3000;
}
