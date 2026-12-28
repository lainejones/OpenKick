/* SPDX-License-Identifier: MPL-2.0 */
/* iderd DUMP n | iderd COUNT - reads of scsi.device unit 0 checked against each other; writes nothing.
 * DUMP: the first long words of the first n blocks. COUNT: single blocks, short and long runs, all over the first 4 GB; each is read once
 * more in single blocks and must be the same. Every error and difference is counted, the first ones shown. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/io.h>
#include <exec/memory.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>
#include <proto/dos.h>

#define MAX 64
static struct IOStdReq *io;
static ULONG a[MAX * 128], b[MAX * 128];

static int rd(ULONG block, ULONG n, void *to)
{
    io->io_Command = CMD_READ; io->io_Offset = block << 9; io->io_Length = n << 9; io->io_Data = to; io->io_Actual = 0;
    DoIO((struct IORequest *)io);
    return io->io_Error;
}

int main(int c, char **v)
{
    static const UBYTE runs[8] = { 1, 1, 1, 2, 3, 8, 16, 64 };
    struct MsgPort *p = CreateMsgPort();
    ULONG i, k, n, err = 0, diff = 0, blk, seed = 12345, count = c > 1 ? atoi(v[c - 1]) : 1000, last = 0x7F0000;
    struct DateStamp t0, t1;
    if (!(io = (struct IOStdReq *)CreateIORequest(p, sizeof *io)) || OpenDevice("scsi.device", 0, (struct IORequest *)io, 0)) { printf("no scsi.device unit 0\n"); return 20; }
    printf("%s", (char *)io->io_Device->dd_Library.lib_IdString);
    if (c > 2) {
        for (i = 0; i < count; i++) { k = rd(i, 1, a); printf("%3lu: %ld %08lx %08lx %08lx %08lx %08lx\n", i, (LONG)(BYTE)k, a[0], a[1], a[2], a[3], a[4]); }
    } else {
        DateStamp(&t0);
        for (i = 0; i < count && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C); i++) {
            seed = seed * 1103515245 + 12345;
            blk = (seed >> 4) % last; n = runs[(seed >> 28) & 7];
            memset(a, 0x55, n << 9); memset(b, 0xAA, n << 9);
            if (rd(blk, n, a)) { if (err++ < 5) printf("error %d at %lu, %lu blocks\n", io->io_Error, blk, n); continue; }
            for (k = 0; k < n; k++) if (rd(blk + k, 1, b + k * 128)) { if (err++ < 5) printf("error %d at %lu\n", io->io_Error, blk + k); }
            if (memcmp(a, b, n << 9)) { if (diff++ < 5) printf("DIFFERENT at %lu, %lu blocks: %08lx %08lx\n", blk, n, a[0], b[0]); }
        }
        DateStamp(&t1);
        printf("%lu places, %lu errors, %lu different, %ld ticks\n", i, err, diff, (t1.ds_Minute - t0.ds_Minute) * 3000 + t1.ds_Tick - t0.ds_Tick);
    }
    io->io_Command = 0x7FF0; io->io_Data = a; io->io_Length = 17 * 4; io->io_Actual = 0;   /* our driver: IS_STATS */
    if (!DoIO((struct IORequest *)io) && io->io_Actual == 68) printf("driver: %lu time-outs, DRQ later than BSY %lu times\n", a[14], a[16]);
    CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); DeleteMsgPort(p);
    return err || diff ? 10 : 0;
}
