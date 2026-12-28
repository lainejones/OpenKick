/* SPDX-License-Identifier: MPL-2.0 */
/* big64 DEVICE UNIT: reads blocks all over a large disk with TD64, NSD and a SCSI READ(10), which must agree, and compares them with the block that a driver with 32 bit offsets would read. Writes nothing */
#include <exec/exec.h>
#include <devices/trackdisk.h>
#include <devices/scsidisk.h>
#include <devices/newstyle.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct IOExtTD *io; static UBYTE *b;
static int get(int how, ULONG block, UBYTE *to)
{
    struct IOStdReq *q = &io->iotd_Req; static struct SCSICmd s; static UBYTE cmd[10], sense[32]; memset(to, 0x5a, 512);
    q->io_Flags = 0; q->io_Data = to; q->io_Length = 512; q->io_Offset = block << 9; q->io_Actual = how == 3 ? 0 : block >> 23; q->io_Command = how == 0 ? 24 : how == 1 ? NSCMD_TD_READ64 : how == 2 ? HD_SCSICMD : CMD_READ;
    if (how == 2) { memset(&s, 0, sizeof(s)); memset(cmd, 0, 10); cmd[0] = 0x28; cmd[2] = block >> 24; cmd[3] = block >> 16; cmd[4] = block >> 8; cmd[5] = block; cmd[8] = 1; s.scsi_Data = (UWORD *)to; s.scsi_Length = 512; s.scsi_Command = cmd; s.scsi_CmdLength = 10; s.scsi_Flags = SCSIF_READ | SCSIF_AUTOSENSE; s.scsi_SenseData = sense; s.scsi_SenseLength = 32; q->io_Data = &s; q->io_Length = sizeof(s); }
    return DoIO((struct IORequest *)io);
}
int main(int c, char **v)
{
    struct MsgPort *p = CreateMsgPort(); struct DriveGeometry g; ULONG n, i, bad = 0, empty = 0, differs = 0, x = 12345; int e[4], k; if (c < 3 || !(io = (APTR)CreateIORequest(p, sizeof(*io))) || !(b = AllocMem(2048, MEMF_PUBLIC))) return 20;
    if (OpenDevice(v[1], atoi(v[2]), (APTR)io, 0)) { printf("no %s %s\n", v[1], v[2]); return 20; }
    printf("%s", (char *)io->iotd_Req.io_Device->dd_Library.lib_IdString); io->iotd_Req.io_Command = TD_GETGEOMETRY; io->iotd_Req.io_Data = &g; io->iotd_Req.io_Length = sizeof(g); if (DoIO((APTR)io)) return 20; n = g.dg_TotalSectors; printf("%lu blocks of %lu, %lu MB\n", n, g.dg_SectorSize, n >> 11);
    for (i = 0; i < 2000; i++) {
        ULONG blk = i == 0 ? n - 1 : i == 1 ? 0x800000 : i == 2 ? 0x7fffff : i == 3 ? 0x1000000 : 0; if (i > 3) { x = x * 1103515245 + 12345; blk = (x >> 4) % (n - 0x800000) + 0x800000; } if (blk >= n) continue;
        for (k = 0; k < 4; k++) e[k] = get(k, k == 3 ? blk & 0x7fffff : blk, b + k * 512);
        if (i < 4) printf("block %lu: errors %d %d %d %d\n", blk, e[0], e[1], e[2], e[3]);
        if (e[0] || e[1] || e[2] || memcmp(b, b + 512, 512) || memcmp(b, b + 1024, 512)) { if (bad++ < 5) printf("WRONG at %lu: errors %d %d %d\n", blk, e[0], e[1], e[2]); }
        else { for (k = 1; k < 512 && b[k] == b[0]; k++) ; if (k == 512) empty++; else if (memcmp(b, b + 1536, 512)) differs++; }
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) break;
    }
    printf("%lu blocks beyond 4 GB: %lu wrong, %lu with data that is not at the same place 4 GB lower, %lu empty\n", i, bad, differs, empty); CloseDevice((APTR)io); return bad ? 10 : 0;
}
