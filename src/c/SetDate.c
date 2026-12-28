/* SPDX-License-Identifier: MPL-2.0 */
#define WALK
#define DATES
#include "cmd.h"
COMMAND("setdate", "FILE/A,WEEKDAY,DATE,TIME,ALL/S")
static LONG set(struct Cmd *b, char *name, struct FileInfoBlock *f) { return SetFileDate(name, (struct DateStamp *)&b->a[5]); }
static LONG start(struct Cmd *b)
{
    LONG e;
    DateStamp((struct DateStamp *)&b->a[5]);
    if (when(b, (char **)&b->a[1], 3, (struct DateStamp *)&b->a[5]) < 2) { PutStr("SetDate failed: Invalid DATE or TIME string!\n"); return FAIL; }
    e = walk(b, STR(0), b->a[4], 0, 0, set);
    if (!e || e == ERROR_NO_MORE_ENTRIES) return 0;
    if (e > 0) SetIoErr(e);
    return fault(b, "SetDate failed");
}
