/* SPDX-License-Identifier: MPL-2.0 */
#define EXTRA struct Work *w; LONG files, dirs, blocks, allfiles, alldirs, allblocks, first, last, stop, some;
#include "cmd.h"
COMMAND("list", "DIR/M,P=PAT/K,KEYS/S,DATES/S,NODATES/S,TO/K,SUB/K,SINCE/K,UPTO/K,QUICK/S,BLOCK/S,NOHEAD/S,FILES/S,DIRS/S,LFORMAT/K,ALL/S")
enum { DIR_, PAT, KEYS, DATES_, NODATES, TO, SUB, SINCE, UPTO, QUICK, BLOCK, NOHEAD, FILES, DIRS, LFORMAT, ALL };
struct Work { struct AnchorPath *ap; UBYTE *pat; char path[512], whole[512], day[LEN_DATSTRING], date[LEN_DATSTRING], time[LEN_DATSTRING], num[12], part[108]; };
#define PLAIN (!b->a[NOHEAD] && !b->a[LFORMAT])          /* with the lines around the entries */

static void date(struct Cmd *b, struct DateStamp *d, LONG names)
{
    struct DateTime t;
    t.dat_Stamp = *d; t.dat_Format = FORMAT_DOS; t.dat_Flags = names ? DTF_SUBST : 0; t.dat_StrDay = b->w->day; t.dat_StrDate = b->w->date; t.dat_StrTime = b->w->time;
    DateToStr(&t);
}
/* what stands in front of a name in this directory */
static const char *sep(const char *path) { LONG n = c_len(path); return n && path[n - 1] != ':' && path[n - 1] != '/' ? "/" : ""; }
static void format(struct Cmd *b, struct FileInfoBlock *f, BPTR dir)
{
    char *p, *q, fmt[24]; LONG s = 0, i = 0, isdir = f->fib_DirEntryType > 0;
    for (p = STR(LFORMAT); *p; p++) if (*p == '%') { while ((p[1] >= '0' && p[1] <= '9') || p[1] == '-' || p[1] == '.') p++; if ((p[1] | 32) == 's') s++; }
    for (p = STR(LFORMAT); *p; p++) {
        char *o = fmt, *t = NULL, *cut = NULL; LONG v = 0; UBYTE c;
        if (*p != '%') { FPutC(Output(), (UBYTE)*p); continue; }
        q = p; *o++ = '%';
        while (((q[1] >= '0' && q[1] <= '9') || q[1] == '-' || q[1] == '.') && o < fmt + 18) *o++ = *++q;
        c = *++q | 32;
        if (c == 's') { i++; c = (i == s && (s & 1)) || !(i & 1) ? 'n' : 'p'; }
        switch (c) {
        case 'n': t = f->fib_FileName; break;
        case 'a': { static const char bits[] = "hsparwed"; WORD k; for (t = b->w->part, k = 0; k < 8; k++) t[k] = ((f->fib_Protection ^ 15) >> (7 - k)) & 1 ? bits[k] : '-'; t[8] = 0; break; }
        case 'c': t = f->fib_Comment; break;
        case 'd': t = b->w->date; break;
        case 't': t = b->w->time; break;
        case 'k': v = f->fib_DiskKey; break;
        case 'l': case 'b': if (isdir) t = "Dir"; else if (!f->fib_Size) t = "empty"; else v = c == 'l' ? f->fib_Size : f->fib_NumBlocks; break;
        case 'e': case 'm': { char *n = f->fib_FileName; for (t = b->w->part; (*t = *n++); t++) if (*t == '.') cut = t; t = c == 'e' ? cut ? cut + 1 : "" : b->w->part; if (cut) *cut = 0; break; }
        case 'p': case 'f': {
            char *n = b->w->path, *e;
            if (c == 'f') { n = b->w->whole; if (!NameFromLock(dir, n, 510)) *n = 0; }
            if (*sep(n)) { e = n + c_len(n); if (e - n < 511) { *e++ = '/'; *e = 0; o[0] = 's'; o[1] = 0; say(fmt, n); e[-1] = 0; p = q; continue; } }
            t = n; break; }
        default: FPutC(Output(), '%'); continue;         /* not one of ours: as it is */
        }
        if (t) { o[0] = 's'; o[1] = 0; say(fmt, t); } else { o[0] = 'l'; o[1] = 'd'; o[2] = 0; say(fmt, v); }
        p = q;
    }
    PutStr("\n");
}
static LONG wanted(struct Cmd *b, struct FileInfoBlock *f)
{
    LONG isdir = f->fib_DirEntryType > 0, day = f->fib_Date.ds_Days;
    if (b->a[FILES] != b->a[DIRS] && (isdir ? !b->a[DIRS] : !b->a[FILES])) return 0;
    if ((b->a[SINCE] && day < b->first) || (b->a[UPTO] && day > b->last)) return 0;
    if (b->w->pat && !MatchPatternNoCase(b->w->pat, f->fib_FileName)) return 0;
    if (b->a[SUB]) {
        UBYTE *p, *q, *s = f->fib_FileName;
        for (;; s++) { for (p = s, q = STR(SUB); *q && c_up(*p) == c_up(*q); p++, q++) ; if (!*q) break; if (!*s) return 0; }
    }
    return 1;
}
static void entry(struct Cmd *b, struct FileInfoBlock *f, BPTR dir)
{
    LONG isdir = f->fib_DirEntryType > 0; char *size = "Dir";
    if (!wanted(b, f)) return;
    if (isdir) b->dirs++; else b->files++;
    b->blocks += 1 + f->fib_NumBlocks;
    date(b, &f->fib_Date, !b->a[DATES_]);
    if (b->a[LFORMAT]) { format(b, f, dir); return; }
    if (b->a[QUICK]) { if (b->a[DATES_]) say("%-25s %s %s\n", f->fib_FileName, b->w->date, b->w->time); else say("%s\n", f->fib_FileName); return; }
    if (b->a[KEYS]) say("%-17s [%5ld]", f->fib_FileName, f->fib_DiskKey); else say("%-24s", f->fib_FileName);
    if (!isdir) size = f->fib_Size ? NULL : "empty";
    if (size) say(" %7s ", size); else say(" %7ld ", b->a[BLOCK] ? f->fib_NumBlocks : f->fib_Size);
    { static const char bits[] = "hsparwed"; WORD k; for (k = 7; k >= 0; k--) FPutC(Output(), ((f->fib_Protection ^ 15) >> k) & 1 ? bits[7 - k] : '-'); }
    if (!b->a[NODATES]) say(" %-9s %s", b->w->date, b->w->time);
    PutStr("\n");
    if (f->fib_Comment[0]) say(": %s\n", f->fib_Comment);
}
static void count(struct Cmd *b, LONG files, LONG dirs, LONG blocks)
{
    if (files) say("%ld file%s - ", files, files == 1 ? "" : "s");
    if (dirs) say("%ld director%s - ", dirs, dirs == 1 ? "y" : "ies");
    say("%ld blocks used\n", blocks);
}
static void sum(struct Cmd *b)                   /* one directory is done */
{
    if (b->files + b->dirs && PLAIN && !(b->a[FILES] && b->a[DIRS])) count(b, b->files, b->dirs, b->blocks);
    b->allfiles += b->files; b->alldirs += b->dirs; b->allblocks += b->blocks; b->files = b->dirs = b->blocks = 0;
}
static void head(struct Cmd *b)
{
    struct DateStamp now;
    if (!PLAIN || b->a[QUICK]) return;
    DateStamp(&now); date(b, &now, 0);
    say("Directory \"%s\" on %s %s\n", b->w->path, b->w->day, b->w->date);
}
static LONG broken(struct Cmd *b) { if (b->stop || !CheckSignal(SIGBREAKF_CTRL_C)) return b->stop; SetIoErr(ERROR_BREAK); fault(b, NULL); return b->stop = 10; }
/* b->w->path is its name; 'deep': found by ALL */
static void directory(struct Cmd *b, BPTR dir, LONG deep)
{
    struct FileInfoBlock *f = NULL; LONG any = 0, n;
    if ((UBYTE *)&f - (UBYTE *)b->me->pr_Task.tc_SPLower < 1000 || !(f = AllocDosObject(DOS_FIB, NULL))) { SetIoErr(ERROR_NO_FREE_STORE); b->stop = fault(b, NULL); return; }
    if (Examine(dir, f)) while (!broken(b) && ExNext(dir, f)) {
        if (!any++) { if (deep && PLAIN && !b->a[QUICK]) PutStr("\n"); if (deep || *b->w->path) head(b); }
        entry(b, f, dir);
    }
    if (!b->stop && IoErr() != ERROR_NO_MORE_ENTRIES) b->stop = fault(b, b->w->path);
    if (!any && !b->stop && PLAIN) { if (b->some) PutStr("\n"); say("Directory \"%s\" is empty\n", b->w->path); }
    sum(b); b->some = 1;
    if (b->a[ALL] && any && Examine(dir, f)) {
        n = c_len(b->w->path);
        while (!b->stop && ExNext(dir, f)) if (f->fib_DirEntryType == ST_USERDIR) {      /* not into links */
            BPTR old = CurrentDir(dir), l = Lock(f->fib_FileName, SHARED_LOCK);
            CurrentDir(old);
            if (l && AddPart(b->w->path, f->fib_FileName, 510)) directory(b, l, 1);
            UnLock(l); b->w->path[n] = 0;
        }
    }
    FreeDosObject(DOS_FIB, f);
}
static LONG path(struct Cmd *b, char *s, char *end)      /* 1: another one than before */
{
    char *t = b->w->path; LONG n = 510, other = 0;
    while (s < end && n--) { if (*t != *s) { other = 1; *t = *s; } t++; s++; }
    if (*t) other = 1;
    *t = 0;
    return other;
}
static LONG missing(struct Cmd *b, char *name, LONG e)
{
    char why[84];
    b->err = e; Fault(e, NULL, why, 84);
    if (b->a[LFORMAT]) say(": %s\n", why); else say("No information for \"%s\": %s\n", name, why);
    return b->stop = FAIL;
}
static void one(struct Cmd *b, char *name)
{
    struct AnchorPath *ap = c_anchor(b, b->w->ap); struct FileInfoBlock *f = &ap->ap_Info; LONG e, some = 0; BPTR l;
    e = MatchFirst(name, ap);
    if (!(ap->ap_Flags & APF_ITSWILD)) {
        MatchEnd(ap); c_anchor(b, ap);
        if (!(l = Lock(name, SHARED_LOCK)) || !Examine(l, f)) { missing(b, name, IoErr()); UnLock(l); return; }
        if (f->fib_DirEntryType > 0) { path(b, name, name + c_len(name)); directory(b, l, 0); }
        else { BPTR d = ParentDir(l); path(b, name, PathPart(name)); entry(b, f, d); UnLock(d); sum(b); b->some = 1; }
        UnLock(l);
        return;
    }
    for (*b->w->path = 0; !e && !broken(b); e = MatchNext(ap)) {
        if (path(b, ap->ap_Buf, PathPart(ap->ap_Buf)) || !some) { sum(b); if (*b->w->path) head(b); some = 1; }
        l = Lock(b->w->path, SHARED_LOCK); entry(b, f, l); UnLock(l);
    }
    MatchEnd(ap); sum(b); b->some |= some;
    if (e && e != ERROR_NO_MORE_ENTRIES) { if (e == ERROR_BREAK) { SetIoErr(e); fault(b, NULL); b->stop = 10; } else missing(b, name, e); }
    if (b->a[ALL] && some && !b->stop) {
        c_anchor(b, ap);
        for (e = MatchFirst(name, ap); !e && !b->stop; e = MatchNext(ap)) if (f->fib_DirEntryType == ST_USERDIR && (l = Lock(ap->ap_Buf, SHARED_LOCK))) { path(b, ap->ap_Buf, ap->ap_Buf + c_len(ap->ap_Buf)); directory(b, l, 1); UnLock(l); }
        MatchEnd(ap);
    }
}
static LONG day(struct Cmd *b, LONG n)
{
    struct DateTime t;
    DateStamp(&t.dat_Stamp); t.dat_Format = FORMAT_DOS; t.dat_Flags = 0; t.dat_StrDay = t.dat_StrTime = NULL; t.dat_StrDate = STR(n);
    if (!STR(n) || StrToDate(&t)) return t.dat_Stamp.ds_Days;
    PutStr("*** Invalid 'UPTO' or 'SINCE' parameter - ignored\n"); b->a[n] = 0;
    return 0;
}
static LONG start(struct Cmd *b)
{
    static const char here[] = ""; char **n = LIST(DIR_); BPTR old = 0, to = 0; LONG k; UBYTE *p;
    b->first = day(b, SINCE); b->last = day(b, UPTO);
    if (!(b->w = AllocVec(sizeof *b->w, MEMF_PUBLIC))) { SetIoErr(ERROR_NO_FREE_STORE); return fault(b, NULL); }
    for (p = (UBYTE *)b->w + sizeof *b->w; p > (UBYTE *)b->w; ) *--p = 0;
    if (!(b->w->ap = c_anchor(b, NULL))) { b->stop = fault(b, NULL); goto end; }
    if (b->a[PAT]) {
        k = 2 * c_len(STR(PAT)) + 2;
        if (!(b->w->pat = AllocVec(k, MEMF_PUBLIC))) SetIoErr(ERROR_NO_FREE_STORE);
        if (!b->w->pat || ParsePatternNoCase(STR(PAT), b->w->pat, k) < 0) { b->stop = fault(b, NULL); goto end; }
    }
    if (b->a[TO]) { if (!(to = Open(STR(TO), MODE_NEWFILE))) { char why[84]; Fault(IoErr(), NULL, why, 84); say("*** Can't open %s - %s\n", STR(TO), why); goto end; } old = SelectOutput(to); }
    if (n && *n) for (; *n && !b->stop; n++) one(b, *n); else one(b, (char *)here);
    if (b->a[ALL] && !b->stop && PLAIN && b->allfiles + b->alldirs && !(b->a[FILES] && b->a[DIRS])) { PutStr("\nTOTAL: "); count(b, b->allfiles, b->alldirs, b->allblocks); }
    if (to) { SelectOutput(old); Close(to); }
end:
    FreeVec(b->w->pat); FreeVec(b->w->ap); FreeVec(b->w);
    return b->stop;
}
