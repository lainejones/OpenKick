/* SPDX-License-Identifier: MPL-2.0 */
#define EXTRA UBYTE *line, *want; LONG plain, found, path, fresh; char name[512];
#include "cmd.h"
COMMAND("search", "FROM/M,SEARCH/A,ALL/S,NONUM/S,QUIET/S,QUICK/S,FILE/S,PATTERN/S")
enum { FROM, SEARCH, ALL, NONUM, QUIET, QUICK, FILE_, PATTERN };
#define LINE 4096
/* The text is compared in small letters once made so; a pattern is one for a piece of the line. The return code of a file: 0 go on, 10 broken off */
static LONG fits(struct Cmd *b, UBYTE *s)
{
    UBYTE *w = b->want, *p, *q;
    if (b->a[PATTERN]) return MatchPatternNoCase(w, s);
    do { for (p = s, q = w; *q && c_up(*p) == *q; p++, q++) ; if (!*q) return 1; } while (*s++);
    return 0;
}
static void whole(struct Cmd *b, char *f) { BPTR l = Lock(f, SHARED_LOCK); if (!l || !NameFromLock(l, b->name, 512)) { char *t = b->name; WORD n = 511; while (*f && n--) *t++ = *f++; *t = 0; } UnLock(l); }
static LONG file(struct Cmd *b, char *f, LONG level, LONG show)
{
    BPTR in; LONG n = 0, i;
    if (b->a[FILE_]) { if (MatchPatternNoCase(b->want, FilePart(f))) { whole(b, f); say("%s\n", b->name); b->found = 1; } return 0; }
    if (b->a[QUIET]) b->a[QUICK] = 0;
    if (b->a[QUIET] || b->a[QUICK]) whole(b, f);
    if (show && !b->a[QUIET]) {
        if (b->a[QUICK]) say("%s\33[K\r", b->name);
        else { for (i = 0; i < level; i++) PutStr("     "); say("   %s..\n", FilePart(f)); }
        Flush(Output());
    }
    if (!(in = Open(f, MODE_OLDFILE))) { fault(b, f); return 0; }
    b->fresh = 1;
    while (FGets(in, b->line, LINE - 1)) {
        LONG sig = CheckSignal(SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D);
        if (sig & SIGBREAKF_CTRL_C) { Close(in); SetIoErr(ERROR_BREAK); fault(b, NULL); return 10; }
        if (sig) break;                          /* Ctrl-D: the next file */
        n++; i = c_len(b->line);
        if (i && b->line[i - 1] == '\n') b->line[i - 1] = 0;
        if (!fits(b, b->line)) continue;
        b->found = 1;
        if (b->a[QUIET]) { say("%s\n", b->name); break; }
        if (b->a[QUICK] && b->fresh) { PutStr("\n"); b->fresh = 0; }
        if (!b->a[NONUM]) say("%6ld ", n);
        say("%s\n", b->line);
    }
    Close(in);
    return 0;
}
static LONG start(struct Cmd *b)
{
    char *here[2] = { "", NULL }, **from = LIST(FROM), *s = STR(SEARCH), *t; struct AnchorPath *ap = c_anchor(b, NULL); LONG n = c_len(s), rc = 0, many, e;
    b->line = AllocVec(LINE, MEMF_PUBLIC); b->want = AllocVec(2 * n + 20, MEMF_PUBLIC); t = AllocVec(n + 5, MEMF_PUBLIC);
    if (!ap || !b->line || !b->want || !t) { SetIoErr(ERROR_NO_FREE_STORE); rc = fault(b, NULL); goto end; }
    if (b->a[PATTERN] || b->a[FILE_]) {
        char *o = t; if (!b->a[FILE_]) { *o++ = '#'; *o++ = '?'; }
        while (*s) *o++ = *s++;
        if (!b->a[FILE_]) { *o++ = '#'; *o++ = '?'; } *o = 0;
        if (ParsePatternNoCase(t, b->want, 2 * n + 20) < 0) { rc = fault(b, NULL); goto end; }
    } else { UBYTE *o = b->want; do *o++ = c_up(*s); while (*s++); }
    if (!from || !*from) from = here;
    many = from[1] != NULL;
    for (; *from && !rc; from++) {
        LONG level = 0, top = 1, i;
        c_anchor(b, ap);
        for (e = MatchFirst(*from, ap); !e && !rc; e = MatchNext(ap)) {
            LONG wild = ap->ap_Flags & APF_ITSWILD, dir = ap->ap_Info.fib_DirEntryType > 0; char *f = ap->ap_Buf;
            if (ap->ap_Flags & APF_DIDDIR) { ap->ap_Flags &= ~APF_DIDDIR; level--; continue; }
            if (!dir) { rc = file(b, f, level, many || wild || level || !top); continue; }
            if (*FilePart(f)) {
                if (!b->a[QUIET] && !b->a[QUICK] && !b->a[FILE_]) { for (i = -1; i < level; i++) PutStr("     "); say("%s (dir)\n", FilePart(f)); }
            } else level--;                      /* a volume has no line and does not count */
            if (b->a[ALL] || (top && !wild)) { ap->ap_Flags |= APF_DODIR; level++; } else if (!*FilePart(f)) level++;
            top = 0;
        }
        MatchEnd(ap);
        if (rc || e == ERROR_NO_MORE_ENTRIES) { if (!rc && !b->found) b->err = e; continue; }
        SetIoErr(e); rc = fault(b, NULL); if (e == ERROR_BREAK) rc = 10;
    }
    if (!rc && !b->found) rc = 5; else if (!rc) b->err = 0;
end:
    FreeVec(t); FreeVec(b->want); FreeVec(b->line); FreeVec(ap);
    return rc;
}
