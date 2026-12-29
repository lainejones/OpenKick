/* SPDX-License-Identifier: MPL-2.0 */
/* devraw DEVICE UNIT BLOCK [WRITE] - how fast is a drive, without a file system? Reads: 16 MB in pieces of 64 KB, 4 MB in pieces of 4 KB, 500 single blocks, from BLOCK on, three rounds, with sums.
 * WRITE: only on a drive of up to 1 GB. 8 MB from BLOCK on are kept in memory, written over with a pattern (64 KB and 4 KB pieces), compared, and put back. Nothing else may use the drive meanwhile */
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/timer.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Device *TimerBase;
static struct IOStdReq *io;
static ULONG err;
static ULONG ms(struct EClockVal *a, struct EClockVal *b, ULONG e) { return (b->ev_lo - a->ev_lo) / (e / 1000); }
static void go(UWORD cmd, UBYTE *b, ULONG block, ULONG bytes) { io->io_Command = cmd; io->io_Data = b; io->io_Length = bytes; io->io_Offset = block << 9; if (DoIO((struct IORequest *)io)) err++; }
static ULONG all(UWORD cmd, UBYTE *b, ULONG low, ULONG piece, ULONG total, int walk)
{
	struct EClockVal a, c; ULONG e = ReadEClock(&a), o;
	for (o = 0; o < total; o += piece) go(cmd, walk ? b + o : b, low + (o >> 9), piece);
	if (cmd == CMD_WRITE) go(CMD_UPDATE, 0, 0, 0);
	ReadEClock(&c); return ms(&a, &c, e);
}
int main(int argc, char **argv)
{
	static const struct { ULONG piece, total; const char *t; } W[] = { { 65536, 16UL << 20, "read 64 KB" }, { 4096, 4UL << 20, "read 4 KB" }, { 512, 500 * 512UL, "read 500 blocks" } };
	struct MsgPort *p; struct timerequest tr; struct DriveGeometry g; struct Library *l; UBYTE *b, *keep, *pat, *chk; ULONG low, i, r, t, N = 8UL << 20;
	if (argc < 4) { puts("devraw DEVICE UNIT BLOCK [WRITE]"); return 10; }
	low = strtoul(argv[3], 0, 0); p = CreateMsgPort(); io = (APTR)CreateIORequest(p, sizeof *io); b = AllocMem(65536, MEMF_PUBLIC); memset(&tr, 0, sizeof tr); memset(&g, 0, sizeof g);
	if (!io || !b || OpenDevice(argv[1], atoi(argv[2]), (struct IORequest *)io, 0) || OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)&tr, 0)) { printf("cannot open %s: %d\n", argv[1], io ? io->io_Error : 0); return 10; }
	TimerBase = tr.tr_node.io_Device; l = (struct Library *)io->io_Device; SetTaskPri(FindTask(0), 5);
	io->io_Command = TD_GETGEOMETRY; io->io_Data = &g; io->io_Length = sizeof g; DoIO((struct IORequest *)io);
	printf("%s %d.%d unit %s: %lu blocks of %lu\n", argv[1], l->lib_Version, l->lib_Revision, argv[2], g.dg_TotalSectors, g.dg_SectorSize);
	for (r = 0; r < 3; r++) for (i = 0; i < 3; i++) {
		ULONG s = 0, o, j, *q; err = 0; t = all(CMD_READ, b, low, W[i].piece, W[i].total, 0);
		for (o = 0; o < W[i].total && o < 1UL << 20; o += W[i].piece) { go(CMD_READ, b, low + (o >> 9), W[i].piece); for (q = (ULONG *)b, j = W[i].piece >> 2; j; j--) s = (s << 1 | s >> 31) + *q++; }
		printf("%-16s %6lu ms %6lu KB/s sum %08lx errors %lu\n", W[i].t, t, (W[i].total >> 9) * 500 / t, s, err);
	}
	if (argc > 4) {
		if (g.dg_SectorSize != 512 || !g.dg_TotalSectors || g.dg_TotalSectors > 2200000 || low + (N >> 9) > g.dg_TotalSectors) { puts("no writing: not a drive of up to 1 GB, or too near its end"); goto out; }
		keep = AllocMem(N, MEMF_PUBLIC); pat = AllocMem(N, MEMF_PUBLIC); chk = AllocMem(N, MEMF_PUBLIC);
		if (!keep || !pat || !chk) { puts("no memory"); goto out; }
		err = 0; all(CMD_READ, keep, low, 65536, N, 1); if (err) { puts("cannot read what is there: nothing written"); goto out; }
		for (r = 0; r < 4; r++) {
			ULONG piece = r & 1 ? 4096 : 65536, x = 0x1234567 + r + (ULONG)argc; err = 0;
			for (i = 0; i < N >> 2; i++) { x = x * 69069 + 1; ((ULONG *)pat)[i] = x ^ x >> 15; }
			t = all(CMD_WRITE, pat, low, piece, N, 1); memset(chk, 0, N); all(CMD_READ, chk, low, 65536, N, 1);
			printf("write %2lu KB      %6lu ms %6lu KB/s %s errors %lu\n", piece >> 10, t, (N >> 9) * 500 / t, memcmp(pat, chk, N) ? "WRONG" : "read back equal", err);
		}
		err = 0; all(CMD_WRITE, keep, low, 65536, N, 1); all(CMD_READ, chk, low, 65536, N, 1); printf("put back: %s errors %lu\n", memcmp(keep, chk, N) ? "WRONG" : "equal", err);
	}
out:	CloseDevice((struct IORequest *)io); CloseDevice((struct IORequest *)&tr); return 0;		/* its memory goes at the next start */
}
