/* SPDX-License-Identifier: MPL-2.0 */
/* fsreal - help for tests/fsreal.py, on a real machine:
 *   INHIBIT name 0|1   the drive's file system keeps its hands off the drive, or goes on
 *   READ unit file     a whole floppy through trackdisk.device into a file; only reads
 *   STAMP text         the time in ticks of 1/50 s, for measuring
 *   SPY file [device]  every request that a device (trackdisk.device; unit 0) gets, until Ctrl-C: time in ms, command, first block, blocks */
#include <exec/exec.h>
#include <devices/trackdisk.h>
#include <devices/timer.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Device *TimerBase; static ULONG perms;
static ULONG now(void) { struct EClockVal e; ReadEClock(&e); return e.ev_lo; }
static struct { ULONG t, off, len; struct IOExtTD *io; UWORD cmd; } lg[20000]; static volatile LONG nlg; APTR oldbegin;
void spied(void) __asm("_spied");
__asm("_spied: movem.l d0-d1/a0-a1/a6,-(sp)\n move.l a1,-(sp)\n jsr _note\n addq.l #4,sp\n movem.l (sp)+,d0-d1/a0-a1/a6\n move.l _oldbegin,-(sp)\n rts\n");
void note(struct IOExtTD *i) { LONG k; Disable(); k = nlg++; Enable(); if (k < 20000) { lg[k].t = now(); lg[k].cmd = i->iotd_Req.io_Command; lg[k].off = i->iotd_Req.io_Offset; lg[k].len = i->iotd_Req.io_Length; } }

int main(int c, char **v)
{
    if ((c == 3 || c == 4) && !strcmp(v[1], "SPY")) {
        struct MsgPort *p = CreateMsgPort(); struct IOExtTD *io = (APTR)CreateIORequest(p, sizeof(*io)); static struct timerequest tr; FILE *f; LONG k; struct EClockVal e; struct Library *d;
        if (OpenDevice(c == 4 ? v[3] : "trackdisk.device", 0, (APTR)io, 0) || OpenDevice("timer.device", UNIT_ECLOCK, (APTR)&tr, 0)) return 20;
        TimerBase = tr.tr_node.io_Device; perms = ReadEClock(&e) / 1000; d = (struct Library *)io->iotd_Req.io_Device;
        Forbid(); oldbegin = SetFunction(d, -30, (APTR)spied); Permit();
        Wait(SIGBREAKF_CTRL_C);
        Forbid(); SetFunction(d, -30, oldbegin); Permit(); Delay(10);
        if (!(f = fopen(v[2], "w"))) return 20;
        for (k = 0; k < nlg && k < 20000; k++) fprintf(f, "%lu %d %lu %lu\n", (lg[k].t - lg[0].t) / perms, lg[k].cmd, lg[k].off >> 9, lg[k].len >> 9);
        fclose(f); CloseDevice((APTR)&tr); CloseDevice((APTR)io);
        return 0;
    }
    if (c == 4 && !strcmp(v[1], "INHIBIT")) {
        LONG r = Inhibit(v[2], atoi(v[3]) ? DOSTRUE : DOSFALSE);
        printf("inhibit %s %s: %ld err %ld\n", v[2], v[3], r, r ? 0 : IoErr());
        return r ? 0 : 10;
    }
    if (c == 4 && !strcmp(v[1], "READ")) {
        struct MsgPort *p = CreateMsgPort(); struct IOExtTD *io = (APTR)CreateIORequest(p, sizeof(*io)); UBYTE *b = AllocMem(11264, MEMF_CHIP); BPTR f; int t, bad = 0; struct DriveGeometry g; ULONG n;
        if (!io || !b || OpenDevice("trackdisk.device", atoi(v[2]), (APTR)io, 0)) { printf("no drive\n"); return 20; }
        io->iotd_Req.io_Command = TD_GETGEOMETRY; io->iotd_Req.io_Data = &g; io->iotd_Req.io_Length = sizeof(g);
        if (DoIO((APTR)io) || !(f = Open(v[3], MODE_NEWFILE))) { printf("no disk or no file\n"); return 20; }
        n = g.dg_TrackSectors * g.dg_SectorSize;
        for (t = 0; t < g.dg_Cylinders * g.dg_Heads; t++) {
            io->iotd_Req.io_Command = CMD_READ; io->iotd_Req.io_Flags = 0; io->iotd_Req.io_Data = b; io->iotd_Req.io_Length = n; io->iotd_Req.io_Offset = t * n;
            if (DoIO((APTR)io)) { printf("track %d: error %d\n", t, io->iotd_Req.io_Error); bad++; memset(b, 0, n); }
            if (Write(f, b, n) != n) { printf("file: error %ld\n", IoErr()); return 20; }
        }
        Close(f); io->iotd_Req.io_Command = TD_MOTOR; io->iotd_Req.io_Length = 0; DoIO((APTR)io);
        printf("read %d tracks of %ld bytes, %d bad\n", t, n, bad);
        CloseDevice((APTR)io); FreeMem(b, 11264);
        return bad ? 10 : 0;
    }
    if (c == 3 && !strcmp(v[1], "STAMP")) {
        struct DateStamp d; DateStamp(&d);
        printf("@%s %ld\n", v[2], d.ds_Minute * 3000 + d.ds_Tick);
        return 0;
    }
    printf("INHIBIT name 0|1, READ unit file, STAMP text\n");
    return 20;
}
