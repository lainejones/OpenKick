/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("join", "FILE/M/A,AS=TO/K/A")
#define SIZE 16384
/* 3.1 empties the output first, also when it is one of the files to read, which is then gone. Here nothing is touched. */
static LONG start(struct Cmd *b)
{
    char **from, *buf = AllocVec(SIZE, MEMF_PUBLIC); BPTR old = Lock(STR(1), SHARED_LOCK), out = 0, in; LONG rc = 0, e, n, pass;
    struct AnchorPath *ap = c_anchor(b, NULL);
    if (!buf || !ap) { SetIoErr(ERROR_NO_FREE_STORE); rc = fault(b, NULL); }
    for (pass = old ? 0 : 1; pass < 2 && !rc; pass++) {
        if (pass) { UnLock(old); old = 0; if (!(out = Open(STR(1), MODE_NEWFILE))) { rc = fault(b, STR(1)); break; } }
        for (from = LIST(0); *from && !rc; from++) {
            c_anchor(b, ap);
            for (e = MatchFirst(*from, ap); !e && !rc; e = MatchNext(ap)) {
                char *name = *ap->ap_Buf ? (char *)ap->ap_Buf : *from;
                if (!pass) {
                    in = Lock(name, SHARED_LOCK);
                    if (in && SameLock(in, old) == LOCK_SAME) { say("Can't open %s\n", name); b->err = ERROR_OBJECT_IN_USE; rc = FAIL; }
                    UnLock(in);
                    continue;
                }
                if (!(in = Open(name, MODE_OLDFILE))) { b->err = IoErr(); say("Can't open %s\n", name); rc = FAIL; break; }
                while (!rc && (n = Read(in, buf, SIZE))) {
                    if (n < 0 || Write(out, buf, n) != n) rc = fault(b, n < 0 ? name : STR(1));
                    else if (CheckSignal(SIGBREAKF_CTRL_C)) { SetIoErr(ERROR_BREAK); rc = fault(b, NULL); }
                }
                Close(in);
            }
            MatchEnd(ap);
            if (!rc && pass && e != ERROR_NO_MORE_ENTRIES) { b->err = e; if (e == ERROR_BREAK) PrintFault(e, NULL); else say("Can't open %s\n", *from); rc = FAIL; }
        }
    }
    UnLock(old);
    if (out) Close(out);
    FreeVec(ap); FreeVec(buf);
    return rc;
}
