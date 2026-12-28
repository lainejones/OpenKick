/* SPDX-License-Identifier: MPL-2.0 */
/* flushvol - ACTION_FLUSH to every volume, one after the other, as SoftKick does before it restarts. Says which one does not answer. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <stdio.h>
int main(void)
{
    struct DosList *d; struct MsgPort *port[32]; char name[32][32]; int n = 0, i; LONG r;
    d = LockDosList(LDF_VOLUMES | LDF_READ);
    while ((d = NextDosEntry(d, LDF_VOLUMES | LDF_READ)) && n < 32) if (d->dol_Task) { sprintf(name[n], "%.30s", (char *)BADDR(d->dol_Name) + 1); port[n++] = d->dol_Task; }
    UnLockDosList(LDF_VOLUMES | LDF_READ);
    for (i = 0; i < n; i++) {
        printf("%s: ", name[i]); fflush(stdout);
        r = DoPkt(port[i], ACTION_FLUSH, 0, 0, 0, 0, 0);
        printf("%d %d\n", (int)r, (int)IoErr()); fflush(stdout);
    }
    return 0;
}
