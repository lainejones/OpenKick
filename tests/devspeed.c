/* SPDX-License-Identifier: MPL-2.0 */
/* devspeed DH0 [ROUNDS] - how fast does the device under a DOS drive read? Reads only: 16 MB in pieces of 64 KB, 4 MB in pieces of 4 KB, 500 single blocks,
 * from the start of the partition. The sums tell whether two drivers read the same. "free": how much of the processor other tasks get meanwhile */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/timer.h>
#include <devices/trackdisk.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Device *TimerBase;
static volatile ULONG count; static volatile BOOL stop; static struct Task *me;
static void idle(void) { while (!stop) count++; Forbid(); Signal(me, SIGBREAKF_CTRL_F); }
static ULONG ms(struct EClockVal *a, struct EClockVal *b, ULONG e) { return (b->ev_lo - a->ev_lo) / (e / 1000); }
int main(int argc, char **argv)
{
	static const struct { ULONG piece, n; const char *t; } W[] = { { 65536, 256, "64 KB pieces" }, { 4096, 1024, "4 KB pieces" }, { 512, 500, "single blocks" } };
	struct DosList *d; struct FileSysStartupMsg *f; struct DosEnvec *e; char dev[64]; ULONG unit, flags, low, r, i, k, rounds = argc > 2 ? atoi(argv[2]) : 3, per; struct MsgPort *p; struct IOStdReq *io; struct timerequest tr; UBYTE *b, *n; struct Library *l;
	if (argc < 2) { puts("devspeed DH0 [ROUNDS]"); return 10; }
	d = LockDosList(LDF_DEVICES | LDF_READ); d = FindDosEntry(d, argv[1], LDF_DEVICES);
	if (!d || !(f = BADDR(d->dol_misc.dol_handler.dol_Startup))) { UnLockDosList(LDF_DEVICES | LDF_READ); puts("no such drive"); return 10; }
	n = BADDR(f->fssm_Device); memcpy(dev, n + 1, n[0]); dev[n[0]] = 0; unit = f->fssm_Unit; flags = f->fssm_Flags; e = BADDR(f->fssm_Environ); low = e->de_LowCyl * e->de_Surfaces * e->de_BlocksPerTrack; UnLockDosList(LDF_DEVICES | LDF_READ);
	p = CreateMsgPort(); io = (APTR)CreateIORequest(p, sizeof *io); b = AllocMem(65536, MEMF_PUBLIC); memset(&tr, 0, sizeof tr);
	if (!b || !io || OpenDevice(dev, unit, (struct IORequest *)io, flags) || OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)&tr, 0)) { printf("cannot open it: %s unit %ld error %d, memory %d, largest piece %ld\n", dev, unit, io ? io->io_Error : 0, !!b, AvailMem(MEMF_LARGEST)); return 10; }
	TimerBase = tr.tr_node.io_Device; l = (struct Library *)io->io_Device; me = FindTask(0);
	printf("%s: %s %d.%d unit %ld, from block %ld, buffer at $%lx\n%s", argv[1], dev, l->lib_Version, l->lib_Revision, unit, low, (ULONG)b, l->lib_IdString ? (char *)l->lib_IdString : "\n");
	SetTaskPri(me, 5); { struct EClockVal a, c; ULONG ef; count = 0; stop = FALSE; CreateNewProcTags(NP_Entry, (ULONG)idle, NP_Priority, 0, NP_Name, (ULONG)"devspeed idle", TAG_END); ef = ReadEClock(&a); Delay(50); ReadEClock(&c); per = count / ms(&a, &c, ef); }
	for (r = 0; r < rounds; r++) for (i = 0; i < 3; i++) {
		struct EClockVal a, c; ULONG ef, s = 0, err = 0, t, c0;
		c0 = count; ef = ReadEClock(&a);
		for (k = 0; k < W[i].n; k++) { io->io_Command = CMD_READ; io->io_Data = b; io->io_Length = W[i].piece; io->io_Offset = (low << 9) + k * W[i].piece; if (DoIO((struct IORequest *)io)) err++; }
		ReadEClock(&c); t = ms(&a, &c, ef); c0 = count - c0;
		for (k = 0; k < W[i].n; k++) { ULONG *q = (ULONG *)b, j; io->io_Command = CMD_READ; io->io_Data = b; io->io_Length = W[i].piece; io->io_Offset = (low << 9) + k * W[i].piece; DoIO((struct IORequest *)io); for (j = W[i].piece >> 2; j; j--) s = (s << 1 | s >> 31) + *q++; if (W[i].piece == 65536 && k > 15) break; }
		printf("%-14s %6lu ms %6lu KB/s  free %2lu %%  sum %08lx errors %lu\n", W[i].t, t, W[i].n * (W[i].piece >> 9) * 500 / t, c0 / t * 100 / per, s, err);
	}
	stop = TRUE; Wait(SIGBREAKF_CTRL_F); io->io_Command = TD_MOTOR; io->io_Length = 0; DoIO((struct IORequest *)io); CloseDevice((struct IORequest *)io); CloseDevice((struct IORequest *)&tr); DeleteIORequest(io); DeleteMsgPort(p); FreeMem(b, 65536);
	return 0;
}
