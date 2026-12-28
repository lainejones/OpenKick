/* SPDX-License-Identifier: MPL-2.0 */
/* clicks: is an empty floppy drive quiet? For each drive the NOCLICK flag, the count of disk changes, whether a disk is in. "clicks on" / "clicks off" sets the flag */
#include <devices/trackdisk.h>
#include <exec/exec.h>
#include <proto/exec.h>
#include <stdio.h>
int main(int c, char **v)
{
    struct MsgPort *p = CreateMsgPort(); struct IOExtTD *io = (APTR)CreateIORequest(p, sizeof(*io)); int i;
    for (i = 0; io && i < 4; i++) {
        struct TDU_PublicUnit *u; ULONG n;
        if (OpenDevice("trackdisk.device", i, (APTR)io, TDF_ALLOW_NON_3_5)) { printf("DF%d: none\n", i); continue; }
        u = (APTR)io->iotd_Req.io_Unit;
        if (c > 1) { if (v[1][1] == 'n') u->tdu_PubFlags &= ~TDPF_NOCLICK; else u->tdu_PubFlags |= TDPF_NOCLICK; }
        io->iotd_Req.io_Command = TD_CHANGENUM; DoIO((APTR)io); n = io->iotd_Req.io_Actual; io->iotd_Req.io_Command = TD_CHANGESTATE; DoIO((APTR)io);
        printf("DF%d: %s, %s, changes %lu\n", i, u->tdu_PubFlags & TDPF_NOCLICK ? "quiet" : "clicks", io->iotd_Req.io_Actual ? "empty" : "disk in it", n); CloseDevice((APTR)io);
    }
    DeleteIORequest((APTR)io); DeleteMsgPort(p); return 0;
}
