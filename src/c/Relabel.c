/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("relabel", "DRIVE/A,NAME/A")
static LONG start(struct Cmd *b)
{
    LONG n = c_len(STR(0)); struct DevProc *d = NULL; char *p; APTR w = b->me->pr_WindowPtr;
    if (n && STR(0)[n - 1] == ':') { b->me->pr_WindowPtr = (APTR)-1; d = GetDeviceProc(STR(0), NULL); b->me->pr_WindowPtr = w; }
    if (!d) { PutStr("Invalid device or volume name\n"); return FAIL; }
    FreeDeviceProc(d);
    for (p = STR(1); *p; p++) if (*p == ':') { PutStr("':' not legal character in volume name\n"); return FAIL; }
    return Relabel(STR(0), STR(1)) ? 0 : fault(b, NULL);
}
