/* SPDX-License-Identifier: MPL-2.0 */
/* bigcount UNIT... - what tests/bigdrive.c has counted for that unit */
#include <exec/io.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v)
{
    int i;
    for (i = 1; i < c; i++) {
        ULONG n[8]; struct MsgPort *p = CreateMsgPort(); struct IOStdReq *io = (APTR)CreateIORequest(p, sizeof(*io));
        if (OpenDevice("bigdrive.device", atol(v[i]), (struct IORequest *)io, 0)) { printf("bigdrive.device %s does not open\n", v[i]); return 20; }
        io->io_Command = 0x7001; io->io_Data = n; DoIO((struct IORequest *)io); CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); DeleteMsgPort(p);
        printf("unit %s: query %lu probe %lu nsd %lu td64 %lu past %lu writes %lu from %lu to %lu\n", v[i], n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7]);
    }
    return 0;
}
