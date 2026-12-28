/* SPDX-License-Identifier: MPL-2.0 */
/* what src/dos/text.c needs from the machine, for a doscmp that runs under vamos: see ours.h */
#include "../src/dos/dos.h"
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdlib.h>
UBYTE up(UBYTE c) { return (c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7) ? c - 32 : c; }
APTR getmem(ULONG size) { ULONG *p = AllocMem(size + 4, MEMF_CLEAR); if (!p) return 0; *p = size + 4; return p + 1; }
void freemem(APTR p) { ULONG *q = p; q--; FreeMem(q, *q); }
void seterr(LONG code) { SetIoErr(code); }
LONG inget(struct DosLibrary *dos) { return -1; }
void inunget(struct DosLibrary *dos) { }
void prompt(struct DosLibrary *dos, STRPTR text) { }
void o_now(struct DateStamp *d, struct DosLibrary *dos) { char *s = getenv("DAY"); d->ds_Days = s ? atoi(s) : 17889; d->ds_Minute = d->ds_Tick = 0; }
UBYTE *stacklow(void) { return 0; }
const char *systext(LONG code, struct DosLibrary *dos) { return code > 0 ? (const char *)o_GetText(code) : 0; }
BOOL starflag(struct DosLibrary *dos) { return 0; }
