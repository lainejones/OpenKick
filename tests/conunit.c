/* SPDX-License-Identifier: MPL-2.0 */
/* conunit FIRST LAST: every command to console.device opened as a library only (unit -1): what comes back, and which keymap counts afterwards */
#include <exec/memory.h>
#include <devices/conunit.h>
#include <devices/console.h>
#include <devices/inputevent.h>
#include <devices/keymap.h>
#include <proto/console.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/keymap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Device *ConsoleDevice; struct Library *KeymapBase;
static struct KeyMap def, mine, got; static ULONG lo[14]; static UBYTE ty[56];
static char key(struct KeyMap *k) { struct InputEvent e; char b[8]; LONG n; memset(&e, 0, sizeof e); e.ie_Class = IECLASS_RAWKEY; e.ie_Code = 0x20; n = RawKeyConvert(&e, b, 8, k); return n == 1 ? b[0] : '?'; }
int main(int argc, char **argv)
{
	struct MsgPort *p = CreateMsgPort(); struct IOStdReq *io = (APTR)CreateIORequest(p, sizeof(*io)); struct KeyMap *was; int c;
	KeymapBase = OpenLibrary("keymap.library", 37);
	printf("open %d", OpenDevice("console.device", -1, (APTR)io, 0)); ConsoleDevice = io->io_Device; printf(" unit %08x\n", (unsigned)io->io_Unit);
	was = AskKeyMapDefault(); def = *was; mine = def;
	memcpy(lo, def.km_LoKeyMap, sizeof lo); memcpy(ty, def.km_LoKeyMapTypes, sizeof ty); mine.km_LoKeyMap = lo; ty[0x20] = 0; lo[0x20 % 14] = 0; mine = def;
	fflush(stdout);
	{ static ULONG l[64]; static UBYTE t[64]; memcpy(l, def.km_LoKeyMap, 256); memcpy(t, def.km_LoKeyMapTypes, 64); t[0x20] = 0; l[0x20] = 0x51515151; mine.km_LoKeyMap = l; mine.km_LoKeyMapTypes = t; }
	printf("before %c, with mine %c\n", key(0), key(&mine));
	for (c = atoi(argv[1]); c <= atoi(argv[2]); c++) {
		io->io_Command = c; io->io_Flags = IOF_QUICK; io->io_Error = 77; io->io_Actual = 7777; io->io_Length = c == CMD_WRITE ? 0 : 32; io->io_Data = c == CD_SETKEYMAP || c == CD_SETDEFAULTKEYMAP ? (APTR)&mine : (APTR)&got;
		memset(&got, 0x55, sizeof got);
		if (c == CMD_READ) { printf("%2d not sent\n", c); continue; }
		SendIO((APTR)io); Delay(5);
		if (!CheckIO((APTR)io)) { printf("%2d waits\n", c); AbortIO((APTR)io); }
		WaitIO((APTR)io);
		printf("%2d error %d actual %d, key now %c, default %s, data %s\n", c, io->io_Error, (int)io->io_Actual, key(0), AskKeyMapDefault() == was ? "the same" : "another", !memcmp(&got, &def, 32) ? "the default" : !memcmp(&got, &mine, 32) ? "mine" : *(ULONG *)&got == 0x55555555 ? "untouched" : "other");
		fflush(stdout);
	}
	SetKeyMapDefault(was); CloseDevice((APTR)io); printf("done\n"); return 0;
}
