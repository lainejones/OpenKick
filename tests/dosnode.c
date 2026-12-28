/* SPDX-License-Identifier: MPL-2.0 */
/* dosnode - the public fields of every handler's DeviceNode and process */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <stdio.h>
int main(void)
{
    struct DosList *l = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_READ);
    while ((l = NextDosEntry(l, LDF_DEVICES | LDF_VOLUMES))) {
        struct DeviceNode *d = (struct DeviceNode *)l; UBYTE *n = BADDR(d->dn_Name);
        printf("%-10.*s type %ld task %08lx handler %08lx stack %ld pri %ld startup %08lx seg %08lx gv %08lx\n", n[0], n + 1, (long)d->dn_Type, (ULONG)d->dn_Task,
            (ULONG)d->dn_Handler, d->dn_StackSize, d->dn_Priority, (ULONG)d->dn_Startup, (ULONG)d->dn_SegList, (ULONG)d->dn_GlobalVec);
        if (d->dn_Type == DLT_DEVICE && d->dn_SegList) { ULONG *s = BADDR(d->dn_SegList); printf("      seg at %08lx: size %08lx next %08lx code %08lx %08lx\n", (ULONG)s, s[-1], s[0], s[1], s[2]); }
        if (d->dn_Type == DLT_DEVICE && d->dn_Task) { struct Process *p = d->dn_Task->mp_SigTask; printf("      process %s pri %d stack %ld\n", p->pr_Task.tc_Node.ln_Name, p->pr_Task.tc_Node.ln_Pri, p->pr_StackSize); }
    }
    UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_READ);
    return 0;
}
