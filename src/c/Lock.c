/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("lock", "DRIVE/A,ON/S,OFF/S,PASSKEY")
static LONG start(struct Cmd *b)
{
    struct DevProc *d = GetDeviceProc(STR(0), NULL); ULONG key = 0; char *p; LONG ok;
    if (!d) return fault(b, NULL);
    for (p = STR(3); p && *p; p++) key = (key << 5 | key >> 27) ^ (UBYTE)*p;         /* the file system only compares it */
    ok = DoPkt(d->dvp_Port, ACTION_WRITE_PROTECT, b->a[1] ? DOSTRUE : DOSFALSE, key, 0, 0, 0); b->err = IoErr();
    FreeDeviceProc(d);
    if (ok) say("%s %slocked\n", STR(0), b->a[1] ? "" : "un"); else say("Attempt to lock drive %s failed\n", STR(0));
    return ok ? b->err = 0 : FAIL;
}
