/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("makelink", "FROM/A,TO/A,HARD/S,FORCE/S")
static LONG start(struct Cmd *b)
{
    BPTR to = Lock(STR(1), SHARED_LOCK), p, q; struct FileInfoBlock *f; LONG rc = 0, loop = 0;
    if (!to) { LONG e = IoErr(); say("Can't find %s ", STR(1)); SetIoErr(e); return fault(b, NULL); }
    if ((f = AllocDosObject(DOS_FIB, NULL)) && Examine(to, f)) {
        if (f->fib_DirEntryType > 0) {
            if (!b->a[3]) { PutStr("Links to directories require use of the FORCE keyword\n"); rc = FAIL; }
            else {
                char *n = STR(0), *end = PathPart(n), c = *end;
                *end = 0; p = Lock(n, SHARED_LOCK); *end = c;
                while (p) { if (SameLock(p, to) == LOCK_SAME) loop = 1; q = ParentDir(p); UnLock(p); p = q; }
                if (loop) { say("Link loop from %s to %s not allowed\n", STR(0), STR(1)); rc = FAIL; }
            }
        }
        if (!rc && !MakeLink(STR(0), to, LINK_HARD)) rc = fault(b, NULL);
    } else rc = fault(b, NULL);
    if (f) FreeDosObject(DOS_FIB, f);
    UnLock(to);
    return rc;
}
