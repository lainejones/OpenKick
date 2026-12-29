/* SPDX-License-Identifier: MPL-2.0 */
/* devclose: closes each ROM device with the unit in the request changed (as it was, -1, 0, the request itself) and shows what that does: WHDLoad closes keyboard.device with unit -1.
 * Only in an emulator: a device that trusts the unit writes to address 3. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <exec/io.h>
#include <devices/keyboard.h>
#include <stdio.h>
#include <string.h>
ULONG none();
__asm("	.text\n	.even\n_none: moveq #0,%d0\n	rts\n");
static const char *what(APTR a, APTR dev, APTR io, APTR was) { return a == (APTR)-1 ? "-1" : !a ? "0" : a == dev ? "device" : a == io ? "request" : a == was ? "as opened" : "other"; }
int main(void)
{
    static const struct { const char *name; ULONG unit; } d[] = { { "keyboard.device", 0 }, { "input.device", 0 }, { "timer.device", 0 }, { "timer.device", 1 }, { "console.device", -1 }, { "trackdisk.device", 0 }, { "ramdrive.device", 0 }, { "carddisk.device", 0 } };
    struct MsgPort *port = CreateMsgPort(); struct IOStdReq *io = (APTR)CreateIORequest(port, 256); UWORD i, k; struct ExecBase *sys = SysBase; ULONG low[8], m0, m1; UBYTE keys[16];
    if (!io) return 20;
    for (i = 0; i < sizeof(d) / sizeof(d[0]); i++) for (k = 0; k < 4; k++) {
        struct Device *dev; APTR unit; LONG e, n0, n1, e2;
        if (k && i) continue;		/* with 3.1 only the keyboard survives a wrong unit */
        for (m1 = 0; m1 < 2; m1++) { io->io_Device = 0; io->io_Unit = 0; if (!OpenDevice((STRPTR)d[i].name, d[i].unit, (APTR)io, 0)) CloseDevice((APTR)io); }        /* first use */
        CopyMem((APTR)0, low, 32); m0 = AvailMem(0); e = OpenDevice((STRPTR)d[i].name, d[i].unit, (APTR)io, 0);
        if (e) { printf("%-18s %2ld: error %ld, unit %s, device %s\n", d[i].name, d[i].unit, e, what(io->io_Unit, 0, io, 0), what(io->io_Device, 0, io, 0)); break; }
        dev = io->io_Device; unit = io->io_Unit; n0 = dev->dd_Library.lib_OpenCnt; if (k) io->io_Unit = k == 1 ? (APTR)-1 : k == 2 ? 0 : (APTR)io;
        printf("%-18s %2ld: opened unit %s, closed with %s:", d[i].name, d[i].unit, what(unit, dev, io, 0), k ? what(io->io_Unit, dev, io, 0) : "it"); fflush(stdout);
        CloseDevice((APTR)io); n1 = dev->dd_Library.lib_OpenCnt; m1 = AvailMem(0);
        printf(" count %+ld, unit %s, device %s, memory %+ld, low memory %s, SysBase %s", n1 - n0, what(io->io_Unit, dev, io, unit), what(io->io_Device, dev, io, 0), (LONG)(m1 - m0), memcmp((APTR)0, low, 32) ? "CHANGED" : "same", *(struct ExecBase **)4 == sys ? "right" : "WRONG");
        CopyMem(low, (APTR)0, 32);
        /* still usable? */
        e2 = OpenDevice((STRPTR)d[i].name, d[i].unit, (APTR)io, 0); if (!e2 && !i) { io->io_Command = KBD_READMATRIX; io->io_Data = keys; io->io_Length = 13; e2 = DoIO((APTR)io); } printf(", again %ld\n", e2); if (io->io_Device && io->io_Device != (APTR)-1) CloseDevice((APTR)io);
    }
    /* exec's own part: a device whose Close leaves the request alone */
    if (!OpenDevice("input.device", 0, (APTR)io, 0)) {
        struct Device *dev = io->io_Device; APTR unit = io->io_Unit, old = SetFunction((APTR)dev, -12, (APTR)none);
        CloseDevice((APTR)io); printf("Close that does nothing: unit %s, device %s\n", what(io->io_Unit, dev, io, unit), what(io->io_Device, dev, io, 0));
        SetFunction((APTR)dev, -12, old); io->io_Device = dev; io->io_Unit = unit; CloseDevice((APTR)io);
        io->io_Device = 0; CloseDevice((APTR)io); io->io_Device = (APTR)-1; CloseDevice((APTR)io); printf("closed with device 0 and -1\n");
    }
    printf("end\n"); return 0;
}
