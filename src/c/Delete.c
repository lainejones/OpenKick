/* SPDX-License-Identifier: MPL-2.0 */
#define BADARGS 5
#include "cmd.h"
COMMAND("delete", "FILE/M/A,ALL/S,QUIET/S,FORCE/S")
static LONG one(struct Cmd *b, char *name)
{
    LONG ok = DeleteFile(name); char why[84];
    if (!ok && b->a[3] && IoErr() == ERROR_DELETE_PROTECTED && SetProtection(name, 0)) ok = DeleteFile(name);
    if (ok) { if (!b->a[2]) say("%s  Deleted\n", name); return 0; }
    b->err = IoErr(); Fault(b->err, NULL, why, 84); say("%s  Not Deleted: %s\n", name, why);
    return FAIL;
}
/* A file goes when the search has gone on to the next one: the file system never looks for "the one after" something that is gone.
 * Links to drawers are deleted and never entered, or ALL would empty the drawer they lead to. */
static LONG start(struct Cmd *b)
{
    char **n, *last = AllocVec(512, MEMF_PUBLIC); struct AnchorPath *ap = c_anchor(b, NULL); LONG rc = 0, e, any = 0, have, len;
    if (!last || !ap) { FreeVec(last); FreeVec(ap); SetIoErr(ERROR_NO_FREE_STORE); return fault(b, NULL); }
    for (n = LIST(0); *n && rc != FAIL; n++) {
        if ((len = c_len(*n)) && (*n)[len - 1] == ':') { say("%s is a device and cannot be deleted\n", *n); rc = rc ? rc : 5; any = 1; continue; }
        c_anchor(b, ap);
        for (have = 0, e = MatchFirst(*n, ap); !e; e = MatchNext(ap)) {
            LONG type = ap->ap_Info.fib_DirEntryType; char *f = ap->ap_Buf, *t = last;
            any = 1;
            if (have && one(b, last)) rc = FAIL;
            have = 0;
            if (type > 0 && type != ST_SOFTLINK && type != ST_LINKDIR && b->a[1] && !(ap->ap_Flags & APF_DIDDIR)) { ap->ap_Flags |= APF_DODIR; continue; }
            ap->ap_Flags &= ~APF_DIDDIR;
            while ((*t++ = *f++)) ;
            have = 1;
        }
        if (have && e != ERROR_BREAK && one(b, last)) rc = FAIL;
        MatchEnd(ap);
        if (e == ERROR_BREAK) { SetIoErr(e); fault(b, NULL); any = 1; rc = 10; break; }
        if (e == ERROR_BUFFER_OVERFLOW) { SetIoErr(e); rc = fault(b, *n); any = 1; }
    }
    FreeVec(ap); FreeVec(last);
    if (!any) { PutStr("No file to delete\n"); return 5; }
    return rc;
}
