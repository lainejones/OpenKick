/* SPDX-License-Identifier: MPL-2.0 */
#define BADARGS 5
#include "cmd.h"
COMMAND("which", "FILE/A,NORES/S,RES/S,ALL/S")
struct Path { BPTR next, lock; };
/* the file in this drawer (0: the current one) with its whole name; 'any': a drawer is right too, as in "Which C:" */
static LONG in(struct Cmd *b, BPTR dir, LONG any)
{
    char path[512]; BPTR old = 0, l; struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); LONG ok;
    if (dir) old = CurrentDir(dir);
    l = Lock(STR(0), SHARED_LOCK);
    if (dir) CurrentDir(old);
    if ((ok = l && f && Examine(l, f) && (any || f->fib_DirEntryType < 0) && NameFromLock(l, path, 512))) say("%s\n", path);
    UnLock(l);
    if (f) FreeDosObject(DOS_FIB, f);
    return ok;
}
static LONG start(struct Cmd *b)
{
    LONG found = 0, all = b->a[3]; char *p; struct CommandLineInterface *cli = BADDR(b->me->pr_CLI); struct Path *d; BPTR c;
    if (!b->a[1]) {
        struct Segment *s; LONG kind = 0;
        Forbid();
        if (!(s = FindSegment(STR(0), NULL, FALSE))) s = FindSegment(STR(0), NULL, TRUE);
        if (s) kind = s->seg_UC;
        Permit();
        if (s) { say("%s %s\n", kind == CMD_INTERNAL ? "INTERNAL" : "RES", STR(0)); found = 1; }
    }
    if (b->a[2] || (found && !all)) goto end;
    for (p = STR(0); *p; p++) if (*p == ':' || *p == '/') { found |= in(b, 0, *p == ':' && !p[1]); goto end; }
    found |= in(b, 0, 0);
    for (d = BADDR(cli->cli_CommandDir); d && (all || !found); d = BADDR(d->next)) found |= in(b, d->lock, 0);
    if ((all || !found) && (c = Lock("C:", SHARED_LOCK))) { found |= in(b, c, 0); UnLock(c); }
end:
    if (!found) b->err = ERROR_OBJECT_NOT_FOUND;
    return found ? 0 : 5;
}
