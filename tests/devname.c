/* SPDX-License-Identifier: MPL-2.0 */
/* devname - does the file system know trackdisk.device whatever length stands in front of its name? DF0: is mounted again with 22 blocks a track instead of 11 and the lengths 17 (as
 * MakeDosNode() makes it), 16, 9 and 20; a file system that knows the drive puts the 11 there and finds the disk.
 * devname N [DRIVE...]: only gives the name in the drives' own values (DF0:) the length N, for the tools that come after it. tests/devname.py runs it */
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <exec/memory.h>
#include <libraries/expansion.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct ExpansionBase *ExpansionBase;
int main(int argc, char **argv)
{
    static const UBYTE len[] = { 17, 16, 9, 20 }; struct Process *me = (struct Process *)FindTask(0); struct DosList *l; struct DeviceNode *df, *n; int i;
    if (!(ExpansionBase = (struct ExpansionBase *)OpenLibrary("expansion.library", 0))) return 20;
    l = LockDosList(LDF_DEVICES | LDF_READ); df = (struct DeviceNode *)FindDosEntry(l, "DF0", LDF_DEVICES); UnLockDosList(LDF_DEVICES | LDF_READ); if (!df) return 20;
    if (argc > 1) {
        for (i = 2; i < (argc > 2 ? argc : 3); i++) {
            l = LockDosList(LDF_DEVICES | LDF_READ); n = (struct DeviceNode *)FindDosEntry(l, argc > 2 ? argv[i] : "DF0", LDF_DEVICES); UnLockDosList(LDF_DEVICES | LDF_READ); if (!n) return 20;
            *(UBYTE *)BADDR(((struct FileSysStartupMsg *)BADDR(n->dn_Startup))->fssm_Device) = atoi(argv[1]);
        }
        return 0;
    }
    me->pr_WindowPtr = (APTR)-1;
    for (i = 0; i < 4; i++) {
        ULONG p[4 + 20]; char name[4] = "XA", path[8]; struct FileSysStartupMsg *f = BADDR(df->dn_Startup); struct DosEnvec *e = BADDR(f->fssm_Environ); UBYTE *b; BPTR k; struct InfoData *d = AllocVec(sizeof(*d), MEMF_CLEAR);
        name[1] += i; memset(p, 0, sizeof(p)); p[0] = (ULONG)name; p[1] = (ULONG)"trackdisk.device"; memcpy(p + 4, e, (e->de_TableSize + 1) * 4);
        if (!(n = (struct DeviceNode *)MakeDosNode(p))) return 20;
        f = BADDR(n->dn_Startup); b = BADDR(f->fssm_Device); if (!i) printf("MakeDosNode: length %d\n", b[0]); b[0] = len[i]; e = BADDR(f->fssm_Environ); e->de_BlocksPerTrack = 22;
        n->dn_StackSize = df->dn_StackSize; n->dn_Priority = df->dn_Priority; n->dn_SegList = df->dn_SegList; n->dn_GlobalVec = df->dn_GlobalVec;
        if (!AddDosNode(-128, 0, n)) return 20;
        sprintf(path, "%s:", name); if ((k = Lock(path, ACCESS_READ))) { Info(k, d); UnLock(k); }
        printf("length %2d: blocks a track %ld, last cylinder %ld, disk %s, %ld blocks\n", len[i], (long)e->de_BlocksPerTrack, (long)e->de_HighCyl, k ? "read" : "not read", (long)d->id_NumBlocks);
    }
    printf("ended\n"); return 0;
}
