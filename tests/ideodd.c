/* SPDX-License-Identifier: MPL-2.0 */
/* ideodd DEVICE UNIT BLOCK - reads and writes with buffers at odd addresses, which a 68000 cannot move words to. 40 blocks from BLOCK on are changed and put back */
#include <exec/io.h>
#include <exec/memory.h>
#include <devices/scsidisk.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define N (40 * 512)
static struct IOStdReq *io;
static int go(int cmd, void *p, ULONG len, ULONG off) { io->io_Command = cmd; io->io_Data = p; io->io_Length = len; io->io_Offset = off; DoIO((struct IORequest *)io); return io->io_Error; }
static int scsi(void *p, ULONG len, ULONG block, int w)
{
	static struct SCSICmd s; static UBYTE c[10]; c[0] = w ? 0x2A : 0x28; c[2] = block >> 24; c[3] = block >> 16; c[4] = block >> 8; c[5] = block; c[8] = (len + 511) >> 9;
	s.scsi_Data = p; s.scsi_Length = len; s.scsi_Command = c; s.scsi_CmdLength = 10; s.scsi_Flags = w ? SCSIF_WRITE : SCSIF_READ; return go(HD_SCSICMD, &s, sizeof s, 0);
}
int main(int argc, char **argv)
{
	struct MsgPort *p = CreateMsgPort(); UBYTE *a = AllocMem(N + 16, MEMF_PUBLIC), *b = AllocMem(N + 16, MEMF_PUBLIC), *k = AllocMem(N, MEMF_PUBLIC); ULONG at, i; int e;
	if (argc < 4) return 20;
	io = (APTR)CreateIORequest(p, sizeof *io); if (OpenDevice(argv[1], atoi(argv[2]), (APTR)io, 0)) { puts("no unit"); return 10; }
	at = atoi(argv[3]) * 512UL; e = go(CMD_READ, k, N, at); printf("even read %d\n", e); if (e) return 10;
	memset(b, 0x55, N + 16); e = go(CMD_READ, b + 1, N, at); printf("odd read %d %s\n", e, !memcmp(k, b + 1, N) && *b == 0x55 && b[N + 1] == 0x55 ? "right" : "WRONG");
	memset(b, 0x55, N + 16); e = scsi(b + 3, N, at >> 9, 0); printf("odd scsi read %d %s\n", e, !memcmp(k, b + 3, N) && b[2] == 0x55 && b[N + 3] == 0x55 ? "right" : "WRONG");
	memset(b, 0x55, N + 16); e = scsi(b + 1, 700, at >> 9, 0); printf("odd scsi read of 700 bytes %d %s\n", e, !memcmp(k, b + 1, 700) && *b == 0x55 && b[701] == 0x55 ? "right" : "WRONG");
	for (i = 0; i < N; i++) a[i + 1] = i * 7 + (i >> 8);
	e = go(CMD_WRITE, a + 1, N, at); memset(b, 0, N); go(CMD_READ, b, N, at); printf("odd write %d %s\n", e, memcmp(a + 1, b, N) ? "WRONG" : "right");
	for (i = 0; i < N; i++) a[i + 1] ^= 0xFF;
	e = scsi(a + 1, N, at >> 9, 1); memset(b, 0, N); go(CMD_READ, b, N, at); printf("odd scsi write %d %s\n", e, memcmp(a + 1, b, N) ? "WRONG" : "right");
	e = go(CMD_WRITE, k, N, at); memset(b, 0, N); go(CMD_READ, b, N, at); printf("put back %d %s\n", e, memcmp(k, b, N) ? "WRONG" : "right"); go(CMD_UPDATE, 0, 0, 0);
	CloseDevice((APTR)io); return 0;
}
