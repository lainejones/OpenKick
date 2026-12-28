/* SPDX-License-Identifier: MPL-2.0 */
/* partio DRIVE: READ|WRITE|PATCH FILE [FROM block] [COUNT blocks] - a partition, or a part of it, to a file and back, without its file system (PATCH: the file is a row of block numbers, each with its 512 bytes): for judging on the PC what a tool has done on a real drive (tests/toolreal.py) */
#define PART
#include "../src/diskrepair/diskrepair.c"
unsigned char *buf;
int main(void)
{
    LONG a[7] = { 0 }; struct RDArgs *r = ReadArgs("DRIVE/A,READ/S,WRITE/S,FILE/A,FROM/K/N,COUNT/K/N,PATCH/S", a, 0); ULONG k, end, n; BPTR f = 0; int rc = 20;
    if (!r || !!a[1] + !!a[2] + !!a[6] != 1) { printf("DRIVE/A,READ/S,WRITE/S,FILE/A,FROM/K/N,COUNT/K/N\n"); return 20; }
    if (!(buf = AllocMem(65536, MEMF_PUBLIC))) goto out;
    if (!opendrive((char *)a[0])) goto out;
    if (!(f = Open((char *)a[3], a[1] ? MODE_NEWFILE : MODE_OLDFILE))) { printf("%s: error %ld\n", (char *)a[3], (long)IoErr()); goto out; }
    k = a[4] ? *(ULONG *)a[4] : 0; end = total; { LONG *c = ((LONG **)a)[5]; if (c && k + *c < end) end = k + *c; }
    if (a[6]) { ULONG h; for (rc = 0, k = 0; !rc && Read(f, &h, 4) == 4; k++) if (Read(f, buf, 512) != 512 || h >= total || !raw(TRUE, h, 1, buf)) rc = 10; printf("%lu blocks changed\n", k); goto out; }
    for (rc = 0; k < end && !rc; k += n) {
        n = end - k < 128 ? end - k : 128;
        if (a[1]) { if (!raw(FALSE, k, n, buf)) { printf("block %lu cannot be read\n", k); rc = 10; } else if (Write(f, buf, n * 512) != n * 512) { printf("write error %ld\n", (long)IoErr()); rc = 10; } }
        else { LONG g = Read(f, buf, n * 512); if (g != n * 512) { printf("the file is too short\n"); rc = 10; } else if (!raw(TRUE, k, n, buf)) { printf("block %lu cannot be written\n", k); rc = 10; } }
    }
    printf("%s %lu blocks, %s\n", (char *)a[0], total, rc ? "failed" : "ok");
out:
    if (f) Close(f); if (io) { io->io_Command = CMD_UPDATE; DoIO((struct IORequest *)io); CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); } if (port) DeleteMsgPort(port); letgo(); if (buf) FreeMem(buf, 65536); FreeArgs(r); return rc;
}
