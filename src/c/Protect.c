/* SPDX-License-Identifier: MPL-2.0 */
#define WALK
#include "cmd.h"
COMMAND("protect", "FILE/A,FLAGS,ADD/S,SUB/S,ALL/S,QUIET/S")
/* a[6]: the bits, 1 = allowed or set, as they are written */
static LONG set(struct Cmd *b, char *name, struct FileInfoBlock *f)
{
    LONG now = f->fib_Protection ^ 15, bits = b->a[6];
    if (SetProtection(name, (b->a[2] ? now | bits : b->a[3] ? now & ~bits : bits) ^ 15)) return 1;
    b->err = IoErr(); say("Can't set protection for %s\n", name);
    return 0;
}
static LONG start(struct Cmd *b)
{
    static const char flags[] = "dewrapsh"; char *p = STR(1) ? STR(1) : ""; LONG e, i;
    for (e = *p; *p; p++) {
        if (*p == '+') { b->a[2] = 1; continue; }
        if (*p == '-') { b->a[3] = 1; continue; }
        for (i = 0; i < 8 && flags[i] != (*p | 32); i++) ;
        if (i == 8) break;
        b->a[6] |= 1 << i;
    }
    if (*p || (e && !b->a[6])) { PutStr("Invalid flag - must be one of SPARWED\n"); return FAIL; }
    if (b->a[2] && b->a[3]) { PutStr("Can't specify both ADD (+) and SUB (-)\n"); return FAIL; }
    e = walk(b, STR(0), b->a[4], !b->a[5], 0, set);
    if (e > 0) { b->err = e; if (e != ERROR_NO_MORE_ENTRIES) PrintFault(e, NULL); }
    return e ? FAIL : 0;
}
