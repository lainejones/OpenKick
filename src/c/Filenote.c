/* SPDX-License-Identifier: MPL-2.0 */
#define WALK
#include "cmd.h"
COMMAND("filenote", "FILE/A,COMMENT,ALL/S,QUIET/S")
static LONG note(struct Cmd *b, char *name, struct FileInfoBlock *f) { return SetComment(name, STR(1)); }
static LONG start(struct Cmd *b)
{
    LONG rc = 0, e;
    if (!STR(1)) b->a[1] = (LONG)"";
    if (c_len(STR(1)) > 79) { STR(1)[79] = 0; PutStr("Note truncated to 79 characters\n"); rc = 5; }
    e = walk(b, STR(0), b->a[2], !b->a[3], 1, note);
    if (e > 0) { SetIoErr(e); return fault(b, NULL); }
    if (e) { b->err = IoErr(); PutStr("Note failed\n"); return FAIL; }
    return rc;
}
