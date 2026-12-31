/* SPDX-License-Identifier: MPL-2.0
 * nodrive - an Amiga without a floppy drive: what do disk.resource, trackdisk.device and the file system say about DF0:? Changes nothing */
#include <devices/trackdisk.h>
#include <resources/disk.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/disk.h>
#include <stdio.h>
struct DiskResource *DiskBase;     /* the header calls it so */
int main(void)
{
    struct MsgPort *p = CreateMsgPort(); struct IOExtTD *io = (void *)CreateIORequest(p, sizeof(*io)); static UBYTE __attribute__((aligned(4))) b[512]; struct InfoData *d = AllocVec(sizeof(*d), MEMF_CLEAR); struct MsgPort *h; int i; struct DosList *l;
    static const struct { const char *n; UWORD c; ULONG len; } q[] = { { "drive type", TD_GETDRIVETYPE, 0 }, { "tracks", TD_GETNUMTRACKS, 0 }, { "change state", TD_CHANGESTATE, 0 }, { "change count", TD_CHANGENUM, 0 }, { "protected", TD_PROTSTATUS, 0 }, { "read", CMD_READ, 512 } };
    if ((DiskBase = (APTR)OpenResource(DISKNAME))) printf("unit 0: %08lx, 1: %08lx\n", (long)GetUnitID(0), (long)GetUnitID(1));
    i = OpenDevice("trackdisk.device", 0, (APTR)io, 0); printf("open %d\n", i);
    if (!i) { for (i = 0; i < 6; i++) { io->iotd_Req.io_Command = q[i].c; io->iotd_Req.io_Data = b; io->iotd_Req.io_Length = q[i].len; io->iotd_Req.io_Offset = 0; io->iotd_Req.io_Flags = 0; io->iotd_Req.io_Actual = 0; DoIO((APTR)io); printf("%s: error %d, %ld\n", q[i].n, io->iotd_Req.io_Error, (long)io->iotd_Req.io_Actual); } CloseDevice((APTR)io); }
    l = LockDosList(LDF_DEVICES | LDF_READ); l = FindDosEntry(l, "DF0", LDF_DEVICES); UnLockDosList(LDF_DEVICES | LDF_READ); printf("DF0: %s\n", l ? "is on the list" : "is not there");
    if (l && (h = DeviceProc("DF0:"))) { i = DoPkt(h, ACTION_DISK_INFO, MKBADDR(d), 0, 0, 0, 0); printf("DiskInfo %d, type %08lx\n", i, (long)d->id_DiskType); }
    return 0;
}
