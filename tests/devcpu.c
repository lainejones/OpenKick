/* SPDX-License-Identifier: MPL-2.0 */
/* devcpu DEVICE UNIT [BLOCK] - how much of the processor a disk driver leaves to a normal program while it reads. Reads only.
 * A task at priority 0 counts; the reader runs at 5 and sleeps in WaitIO. Also the longest time the counting task stood still. */
#include <devices/timer.h>
#include <devices/trackdisk.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdio.h>
#define LU (unsigned long)
#include <stdlib.h>
struct Device *TimerBase; static volatile ULONG count, gap, last; static volatile int stop, gone; static struct Task *me;
static void counter(void)
{
    struct EClockVal b; ULONG d; ReadEClock(&b); last = b.ev_lo;
    while (!stop) { ReadEClock(&b); d = b.ev_lo - last; if (d > gap && !(d >> 31)) gap = d; last = b.ev_lo; count++; }
    Forbid(); gone = 1; Signal(me, SIGBREAKF_CTRL_F);
}
int main(int argc, char **argv)
{
    static const ULONG size[] = { 0, 4096, 65536, 262144, 0 }; static struct timerequest tr; struct MsgPort *mp = CreateMsgPort(); struct IOStdReq *io = (struct IOStdReq *)CreateIORequest(mp, sizeof(*io)); struct EClockVal a, b;
    ULONG f, t, c, g, base = 0, bms = 1, blk = argc > 3 ? strtoul(argv[3], 0, 0) : 0, off, n, total, err; int i; UBYTE *buf = AllocMem(262144, MEMF_FAST); struct Task *ct = AllocMem(sizeof(*ct) + 4096, MEMF_PUBLIC | MEMF_CLEAR);
    if (argc < 3) { printf("devcpu DEVICE UNIT [BLOCK]\n"); return 10; }
    if (!buf || !ct || OpenDevice(TIMERNAME, UNIT_MICROHZ, (struct IORequest *)&tr, 0) || OpenDevice(argv[1], atoi(argv[2]), (struct IORequest *)io, 0)) { printf("cannot open\n"); return 10; }
    TimerBase = tr.tr_node.io_Device; me = FindTask(0); printf("%s", (char *)io->io_Device->dd_Library.lib_IdString); if (((char *)io->io_Device->dd_Library.lib_IdString)[0]) printf("\n");
    ct->tc_Node.ln_Type = NT_TASK; ct->tc_Node.ln_Pri = 0; ct->tc_Node.ln_Name = "devcpu counter"; ct->tc_SPLower = ct + 1; ct->tc_SPUpper = ct->tc_SPReg = (UBYTE *)(ct + 1) + 4096;
    SetTaskPri(me, 5); AddTask(ct, counter, 0);
    for (i = 0; i < 5; i++) {
        n = size[i]; total = n == 4096 ? 2097152 : 8388608; err = 0; Disable(); count = 0; gap = 0; f = ReadEClock(&a); last = a.ev_lo; Enable();
        if (!n) Delay(100);
        else for (off = 0; off < total; off += n) { io->io_Command = CMD_READ; io->io_Data = buf; io->io_Length = n; io->io_Offset = blk * 512 + off; SendIO((struct IORequest *)io); if (WaitIO((struct IORequest *)io) || io->io_Actual != n) err++; }
        ReadEClock(&b); c = count; g = b.ev_lo - last; if (g >> 31) g = 0; if (g > b.ev_lo - a.ev_lo) g = b.ev_lo - a.ev_lo; if (gap > g) g = gap; t = (b.ev_lo - a.ev_lo) / (f / 1000); if (!t) t = 1;
        if (!n && !base) { base = c; bms = t; }
        printf("%-7s %6lu ms %6lu KB/s  processor left %3lu %%  longest pause %4lu.%lu ms  errors %lu\n", n == 4096 ? "4 KB" : n == 65536 ? "64 KB" : n ? "256 KB" : "nothing", LU t, LU (n ? total / 1024 * 1000 / t : 0), LU ((c * 20 / t * 50 + base * 5 / bms) / (base * 10 / bms)), LU (g / (f / 1000)), LU (g % (f / 1000) * 10 / (f / 1000)), LU err);
    }
    stop = 1; while (!gone) Wait(SIGBREAKF_CTRL_F); FreeMem(ct, sizeof(*ct) + 4096);
    CloseDevice((struct IORequest *)io); DeleteIORequest((struct IORequest *)io); DeleteMsgPort(mp); FreeMem(buf, 262144); CloseDevice((struct IORequest *)&tr); return 0;
}
