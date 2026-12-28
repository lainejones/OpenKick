/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("makedir", "NAME/M")
static LONG start(struct Cmd *b)
{
    char **n = LIST(0); LONG rc = 0;
    if (!n || !*n) { PutStr("No name given\n"); return FAIL; }
    for (; *n; n++) {
        BPTR l = Lock(*n, SHARED_LOCK);
        if (l) { say("%s already exists\n", *n); rc = 10; }
        else if (!(l = CreateDir(*n))) { LONG e = IoErr(); say("Can't create directory %s\n", *n); SetIoErr(e); fault(b, NULL); rc = 10; }
        UnLock(l);
    }
    return rc;
}
