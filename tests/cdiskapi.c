/* SPDX-License-Identifier: MPL-2.0 */
/* cdiskapi [w] - asks carddisk.device everything and prints the answers without addresses (tests/cdiskcmp.py). w: then waits for the card to come and go */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <devices/trackdisk.h>
#include <devices/newstyle.h>
#include <resources/card.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CARD ((UBYTE *)0x600000)
static struct MsgPort *port; static struct IOExtTD *io; static UBYTE *buf, *b2; static int unit;
static const char *names[] = { "INVALID", "RESET", "READ", "WRITE", "UPDATE", "CLEAR", "STOP", "START", "FLUSH", "MOTOR", "SEEK", "FORMAT", "REMOVE", "CHANGENUM", "CHANGESTATE", "PROTSTATUS", "RAWREAD", "RAWWRITE", "GETDRIVETYPE", "GETNUMTRACKS", "ADDCHANGEINT", "REMCHANGEINT", "GETGEOMETRY", "EJECT" };
static struct IOExtTD *req(void) { return (APTR)CreateIORequest(port, sizeof(struct IOExtTD)); }
static int opened(struct IOExtTD *i, int u, ULONG fl) { return OpenDevice("carddisk.device", u, (APTR)i, fl); }
static ULONG sum(const UBYTE *p, ULONG n) { ULONG s = 0; while (n--) s = s * 31 + *p++; return s; }
static void begin(struct IOExtTD *i) { register APTR a1 __asm("a1") = i; register APTR a6 __asm("a6") = i->iotd_Req.io_Device; __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory"); }
static LONG stopio(struct IOExtTD *i) { register LONG d0 __asm("d0"); register APTR a1 __asm("a1") = i; register APTR a6 __asm("a6") = i->iotd_Req.io_Device; __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0; }
static int wait(struct IOExtTD *i, int t) { while (t-- > 0) { if (CheckIO((APTR)i)) { WaitIO((APTR)i); return 1; } Delay(1); } return 0; }
static const char *name(UWORD c) { static char b[30]; sprintf(b, "%s%s%.0d", c & 0x8000 ? "ETD_" : "", (c & 0x7fff) < 24 ? names[c & 0x7fff] : "", (c & 0x7fff) < 24 ? 0 : c & 0x7fff); return b; }
static int run(UWORD c, APTR d, ULONG len, ULONG off, UBYTE fl)
{
	struct IOStdReq *r = &io->iotd_Req; r->io_Command = c; r->io_Data = d; r->io_Length = len; r->io_Offset = off; r->io_Actual = 0xDEADBEE0; r->io_Error = 99; r->io_Flags = fl; io->iotd_Count = 1000; io->iotd_SecLabel = 0; begin(io);
	printf("%-12s len %ld off %ld flags %d:", name(c), (long)len, (long)off, fl);
	if ((r->io_Flags & IOF_QUICK) && fl & IOF_QUICK) printf(" at once"); else if (!wait(io, 150)) { printf(" NO ANSWER, abort %ld\n", stopio(io)); if (!wait(io, 50)) { io = req(); opened(io, unit, 0); } return 0; }
	printf(" error %d actual %s", r->io_Error, r->io_Actual == 0xDEADBEE0 ? "kept" : ""); if (r->io_Actual != 0xDEADBEE0) printf("%ld", (long)r->io_Actual); printf(" flags %x", r->io_Flags); return 1;
}
#define END puts("")
static void one(UWORD c, APTR d, ULONG len, ULONG off, UBYTE fl) { run(c, d, len, off, fl); END; }
static volatile LONG ints; static void isr(void) { ints++; }
static struct Interrupt ci = { { 0, 0, NT_INTERRUPT, 0, "cdiskapi" }, 0, (void (*)())isr };
static int raw;	/* the card is there and may be looked at */
static void regs(void) { printf("  [%02x %02x %02x %02x]", *(volatile UBYTE *)0xDA8000 & 0x7f, *(volatile UBYTE *)0xDA9000 & 0x7f, *(volatile UBYTE *)0xDAA000 & 0x7f, *(volatile UBYTE *)0xDAB000); }
static void crash(ULONG from, ULONG to) { if (raw) printf(" card %lx-%lx %08lx", from, to, sum(CARD + from, to - from)); }
static void geometry(void) { struct DriveGeometry *g = (APTR)buf; memset(buf, 0xEE, 64); run(TD_GETGEOMETRY, buf, sizeof *g, 0, 0); printf(" size %ld total %ld cyl %ld cylsec %ld heads %ld track %ld mem %lx type %x flags %x res %x\n", g->dg_SectorSize, g->dg_TotalSectors, g->dg_Cylinders, g->dg_CylSectors, g->dg_Heads, g->dg_TrackSectors, g->dg_BufMemType, g->dg_DeviceType, g->dg_Flags, g->dg_Reserved); }
static void read(ULONG len, ULONG off, UBYTE fl) { memset(buf, 0xEE, 8192); run(CMD_READ, buf, len, off, fl); printf(" data %08lx %02x%02x%02x%02x\n", sum(buf, 8192), buf[0], buf[1], buf[2], buf[3]); }
static void write(UWORD c, ULONG len, ULONG off, int seed) { ULONG i; for (i = 0; i < 8192; i++) buf[i] = (i * 7 + seed) ^ (i >> 8); buf[3] = buf[515] = buf[2050] = seed * 11; run(c, buf, len, off, 0); crash(0, 0x200); crash(0x200, 0x8000); crash(0x8000, 0x10000); crash(0xF0000, 0x100000); END; }
static void waits(int secs)
{
	ULONG i, last = 99, st = 99; int k, n = 0; struct Task *t;
	for (i = 0; i < secs * 25; i++) {
		io->iotd_Req.io_Command = TD_CHANGESTATE; io->iotd_Req.io_Flags = 0; DoIO((APTR)io); k = io->iotd_Req.io_Actual; io->iotd_Req.io_Command = TD_CHANGENUM; DoIO((APTR)io);
		if (st != k || last != io->iotd_Req.io_Actual) { printf("change %d: state %d count %ld ints %ld\n", n++, k, (long)io->iotd_Req.io_Actual, (long)ints); st = k; last = io->iotd_Req.io_Actual; geometry(); one(TD_PROTSTATUS, 0, 0, 0, 0); read(512, 0, 0); }
		Delay(2);
	}
	(void)t;
}
int main(int argc, char **argv)
{
	struct Device *d; struct Library *L; int i, u; struct Node *n; struct IOExtTD *i2;
	setvbuf(stdout, 0, _IOLBF, 1024); port = CreateMsgPort(); io = req(); buf = AllocMem(8192 + 8, MEMF_PUBLIC); b2 = AllocMem(512, MEMF_CLEAR);
	L = OpenResource("card.resource"); printf("card.resource %d\n", !!L);
	d = (APTR)FindName(&SysBase->DeviceList, "carddisk.device"); if (!d) { puts("no carddisk.device"); return 0; }
	printf("device pri %d version %d.%d id %s flags %x neg %d pos %d open %d\n", d->dd_Library.lib_Node.ln_Pri, d->dd_Library.lib_Version, d->dd_Library.lib_Revision, (char *)d->dd_Library.lib_IdString, d->dd_Library.lib_Flags, d->dd_Library.lib_NegSize, d->dd_Library.lib_PosSize, d->dd_Library.lib_OpenCnt);
	for (u = -1; u < 3; u++) for (i = 0; i < 3; i++) { memset(&io->iotd_Req.io_Device, 0, sizeof(*io) - 20); io->iotd_Req.io_Message.mn_Length = i == 2 ? sizeof(struct IOStdReq) : sizeof *io; printf("open %d flags %d: %d", u, i == 1, opened(io, u, i == 1)); printf(" error %d device %d unit %d type %d count %ld\n", io->iotd_Req.io_Error, !!io->iotd_Req.io_Device, !!io->iotd_Req.io_Unit, io->iotd_Req.io_Message.mn_Node.ln_Type, (long)io->iotd_Count); if (!io->iotd_Req.io_Error && io->iotd_Req.io_Device) { CloseDevice((APTR)io); printf(" closed: device %ld unit %ld\n", (long)(io->iotd_Req.io_Device && (LONG)io->iotd_Req.io_Device != -1), (long)(io->iotd_Req.io_Unit && (LONG)io->iotd_Req.io_Unit != -1)); } }
	io = req(); if (opened(io, 0, 0)) { puts("not open"); if (argc < 2) { puts("done"); return 0; } for (i = 0; i < 600 && opened(io, 0, 0); i++) Delay(5); printf("open now: error %d\n", io->iotd_Req.io_Error); if (io->iotd_Req.io_Error) return 0; }
	raw = argc < 2 && CARD[0] == 0x13; regs(); END;
	n = &((struct Unit *)io->iotd_Req.io_Unit)->unit_MsgPort.mp_Node; (void)n;
	for (i = 0; i < 2; i++) { one(TD_CHANGENUM, 0, 0, 0, i); one(TD_CHANGESTATE, 0, 0, 0, i); one(TD_PROTSTATUS, 0, 0, 0, i); one(TD_GETDRIVETYPE, 0, 0, 0, i); one(TD_GETNUMTRACKS, 0, 0, 0, i); one(TD_MOTOR, 0, 1, 0, i); one(TD_MOTOR, 0, 0, 0, i); one(TD_SEEK, 0, 0, 5120, i); one(CMD_UPDATE, 0, 0, 0, i); one(CMD_CLEAR, 0, 0, 0, i); }
	geometry(); regs(); END;
	{ static const UWORD o[] = { 0, CMD_RESET, CMD_STOP, CMD_START, CMD_FLUSH, TD_REMOVE, TD_RAWREAD, TD_RAWWRITE, TD_EJECT, 24, 25, 100, NSCMD_DEVICEQUERY, ETD_MOTOR, ETD_SEEK, ETD_UPDATE, ETD_CLEAR }; for (i = 0; i < sizeof o / 2; i++) one(o[i], b2, 16, 0, 0); one(TD_REMOVE, 0, 0, 0, 0); }		/* b2 is no interrupt: not to be called when the card goes */
	read(512, 0, 0); read(512, 0, 1); read(1024, 512, 0); read(256, 0, 0); read(512, 256, 0); read(512, 100, 0); read(0, 0, 0); read(700, 0, 0); read(8192, 0, 0); read(512, 0x7FFFFE00, 0); read(512, -512, 0); read(512, 1048064, 0); read(512, 1047552, 0); read(1024, 1047040, 0); read(512, 1047040, 0);
	if (argc < 2) {
		crash(0, 0x200); crash(0x200, 0x8000); END; write(CMD_WRITE, 512, 0, 1); read(512, 0, 0); write(CMD_WRITE, 2048, 1024, 2); read(2048, 1024, 0); write(CMD_WRITE, 512, 100, 3); write(CMD_WRITE, 100, 512, 4); write(TD_FORMAT, 5632, 0, 5); read(5632, 0, 0); write(TD_FORMAT, 512, 11776, 6); write(CMD_WRITE, 512, 1047040, 7); write(CMD_WRITE, 512, 1047552, 8); write(CMD_WRITE, 1024, 1047040, 8); write(ETD_WRITE, 512, 512, 9); write(ETD_FORMAT, 512, 512, 10); { io->iotd_Count = 0; read(512, 512, 0); }
		for (i = 0; i < 2; i++) { ULONG k; for (k = 0; k < 8192; k++) buf[k + 1] = k * 3; run(CMD_WRITE, buf + 1, 1024, 4096, 0); crash(0x1000, 0x2000); END; memset(buf, 0xEE, 8193); run(CMD_READ, buf + 1, 1024, 4096, 0); printf(" data %08lx\n", sum(buf, 8193)); }
		if (raw) { Forbid(); CARD[0x200 + 10] ^= 0x55; Permit(); read(512, 0, 0); read(1024, 0, 0); read(512, 512, 0); CARD[0x200 + 10] ^= 0x55; read(512, 0, 0); }
		run(ETD_READ, buf, 512, 0, 0); END; { struct IOStdReq *r = &io->iotd_Req; r->io_Command = ETD_READ; r->io_Data = buf; r->io_Length = 512; r->io_Offset = 0; r->io_Flags = 0; io->iotd_Count = 0; r->io_Actual = 77; r->io_Error = 99; DoIO((APTR)io); printf("ETD_READ with count 0: error %d actual %ld\n", r->io_Error, (long)r->io_Actual); }
	}
	i2 = req(); printf("second open %d", opened(i2, 0, 0)); printf(" same unit %d opens %d\n", i2->iotd_Req.io_Unit == io->iotd_Req.io_Unit, d->dd_Library.lib_OpenCnt);
	if (argc > 2) goto noint;
	i2->iotd_Req.io_Command = TD_ADDCHANGEINT; i2->iotd_Req.io_Data = &ci; i2->iotd_Req.io_Length = sizeof ci; i2->iotd_Req.io_Flags = 0; begin(i2); Delay(10); printf("ADDCHANGEINT: back %d error %d ints %ld\n", !!CheckIO((APTR)i2), i2->iotd_Req.io_Error, (long)ints);
noint:
	if (argc > 1) waits(atoi(argv[1]));
	else if (L) { extern int force(struct Library *); int s; printf("force\n"); raw = 0; force(L); for (s = 0; s < 6; s++) { Delay(15); run(TD_CHANGESTATE, 0, 0, 0, 0); printf(" ints %ld", (long)ints); run(TD_CHANGENUM, 0, 0, 0, 0); END; } read(512, 0, 0); geometry(); write(CMD_WRITE, 512, 0, 1); }
	if (argc < 3) { i2->iotd_Req.io_Command = TD_REMCHANGEINT; begin(i2); Delay(10); printf("REMCHANGEINT: back %d error %d\n", !!CheckIO((APTR)i2), i2->iotd_Req.io_Error); }
	CloseDevice((APTR)i2); CloseDevice((APTR)io); printf("closed: opens %d", d->dd_Library.lib_OpenCnt); regs(); END; puts("done"); return 0;
}
int force(struct Library *r) { register struct Library *a6 __asm("a6") = r; register LONG d0 __asm("d0"); __asm volatile("jsr a6@(-90:W)" : "=r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return d0; }
