/* SPDX-License-Identifier: MPL-2.0 */
/* vbchain: who is in the chain of the vertical blank, and whether graphics.library's own part still runs (a graphics card's driver may have changed something) */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
int main(void)
{
    struct List *l = (struct List *)SysBase->IntVects[5].iv_Data; struct Interrupt *i; ULONG a = GfxBase->VBCounter, b = SysBase->VBlankFrequency; WORD k; for (i = (struct Interrupt *)l->lh_Head; i->is_Node.ln_Succ; i = (struct Interrupt *)i->is_Node.ln_Succ) printf("%4d %-28s code %08lx data %08lx%s\n", i->is_Node.ln_Pri, i->is_Node.ln_Name ? i->is_Node.ln_Name : "-", (ULONG)i->is_Code, (ULONG)i->is_Data, i == &GfxBase->vbsrv ? " <- vbsrv" : "");
    Delay(50); printf("50 ticks: counter %ld, frequency %ld, DBList %08lx\n", GfxBase->VBCounter - a, b, (ULONG)GfxBase->DBList); a = GfxBase->VBCounter; for (k = 0; k < 10; k++) WaitTOF(); printf("10 WaitTOF: counter %ld\n", GfxBase->VBCounter - a); return 0;
}
