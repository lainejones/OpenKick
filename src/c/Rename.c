/* SPDX-License-Identifier: MPL-2.0 */
#include "cmd.h"
COMMAND("rename", "FROM/A/M,TO=AS/A,QUIET/S")
static LONG cant(struct Cmd *b, char *from, char *to, LONG e) { char why[84]; b->err = e; Fault(e, NULL, why, 84); say("Can't rename %s as %s because %s\n", from, to, why); return FAIL; }
static LONG one(struct Cmd *b, char *from, BPTR dir, char *to)
{
    char path[512];
    if (dir) {                                   /* into a drawer; the drawer itself, with other capitals, is not one */
        BPTR l = Lock(from, SHARED_LOCK); LONG same = l && SameLock(l, dir) == LOCK_SAME;
        UnLock(l);
        if (!same) {
            if (!NameFromLock(dir, path, 512) || !AddPart(path, FilePart(from), 512)) return fault(b, from);
            to = path;
            if (!b->a[2]) say("Renaming %s as %s\n", from, to);
        }
    }
    return Rename(from, to) ? 0 : cant(b, from, to, IoErr());
}
static LONG start(struct Cmd *b)
{
    char **from = LIST(0), *to = STR(1); struct AnchorPath *ap = c_anchor(b, NULL); BPTR dir = Lock(to, SHARED_LOCK); LONG rc = 0, e;
    if (!ap) { UnLock(dir); return fault(b, NULL); }
    if (dir && !(Examine(dir, &ap->ap_Info) && ap->ap_Info.fib_DirEntryType > 0)) { UnLock(dir); dir = 0; }
    for (; *from && !rc; from++) {
        c_anchor(b, ap);
        e = MatchFirst(*from, ap);
        if (!dir && (from[1] || from != LIST(0) || (ap->ap_Flags & APF_ITSWILD))) {
            if (e) { SetIoErr(e); rc = fault(b, NULL); } else say("Destination \"%s\" is not a directory.\n", to);
            MatchEnd(ap); break;
        }
        if (!(ap->ap_Flags & APF_ITSWILD)) { MatchEnd(ap); rc = e ? cant(b, *from, to, e) : one(b, *from, dir, to); continue; }
        if (e) { SetIoErr(e); rc = fault(b, NULL); }
        for (; !e && !rc; e = MatchNext(ap)) rc = one(b, ap->ap_Buf, dir, to);
        if (!rc && e != ERROR_NO_MORE_ENTRIES) { SetIoErr(e); rc = fault(b, NULL); }
        MatchEnd(ap);
    }
    UnLock(dir); FreeVec(ap);
    return rc;
}
