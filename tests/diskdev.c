/* SPDX-License-Identifier: MPL-2.0 */
/* diskdev - which driver and unit each partition is on (startup message of its DosList entry), and every device driver in the system with its version */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>

int main(void)
{
    struct DosList *d = LockDosList(LDF_DEVICES | LDF_READ); struct Node *n;
    while ((d = NextDosEntry(d, LDF_DEVICES | LDF_READ))) {
        struct FileSysStartupMsg *f = BADDR(d->dol_misc.dol_handler.dol_Startup); struct DosEnvec *e;
        if ((ULONG)f < 0x400 || !TypeOfMem(f) || !(e = BADDR(f->fssm_Environ)) || !TypeOfMem(e) || e->de_TableSize < 11 || e->de_TableSize > 64) continue;
        Printf("%-8b %b unit %ld, cylinders %ld to %ld, type %08lx\n", (LONG)d->dol_Name, (LONG)f->fssm_Device, f->fssm_Unit, e->de_LowCyl, e->de_HighCyl,
               e->de_TableSize >= DE_DOSTYPE ? e->de_DosType : 0);
    }
    UnLockDosList(LDF_DEVICES | LDF_READ);
    Forbid();
    for (n = SysBase->DeviceList.lh_Head; n->ln_Succ; n = n->ln_Succ) Printf("%s %ld.%ld at %08lx\n", (LONG)n->ln_Name, ((struct Library *)n)->lib_Version, ((struct Library *)n)->lib_Revision, (LONG)n);
    Permit();
    return 0;
}
