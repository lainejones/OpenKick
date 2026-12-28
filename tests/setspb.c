/* SPDX-License-Identifier: MPL-2.0 */
/* setspb NAME SECTORS - a mounted drive whose handler has not started yet gets blocks of several sectors: 3.1's Mount has no word for that. Test program (tests/fsvol.py). */
#include <proto/dos.h>
#include <dos/filehandler.h>
#include <stdlib.h>
int main(int c, char **v)
{
    struct DosList *l; struct DeviceNode *d; struct FileSysStartupMsg *m; if (c < 3) return 20;
    l = LockDosList(LDF_DEVICES | LDF_WRITE); d = (struct DeviceNode *)FindDosEntry(l, (STRPTR)v[1], LDF_DEVICES);
    if (d && !d->dn_Task && (m = BADDR(d->dn_Startup))) ((struct DosEnvec *)BADDR(m->fssm_Environ))->de_SectorPerBlock = atoi(v[2]); else d = 0;
    UnLockDosList(LDF_DEVICES | LDF_WRITE); return d ? 0 : 20;
}
