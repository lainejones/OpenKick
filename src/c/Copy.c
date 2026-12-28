/* SPDX-License-Identifier: MPL-2.0 */
#define EXTRA UBYTE *buf; LONG size, show, many; BPTR to; LONG rc, stop;
#define HEAD "Copy"
#include "cmd.h"
COMMAND("copy", "FROM/M,TO/A,ALL/S,QUIET/S,BUF=BUFFER/K/N,CLONE/S,DATES/S,NOPRO/S,COM/S,NOREQ/S")
enum { FROM, TO, ALL, QUIET, BUF, CLONE, DATES_, NOPRO, COM, NOREQ };
static void cant(struct Cmd *b, const char *name, const char *how, LONG e) { char why[84]; Fault(e, NULL, why, 84); say("Can't open %s for %sput - %s\n", name, how, why); if (b->rc < 5) b->rc = 5; }
#define INDENT(n) { LONG i_ = n; while (i_-- > 0) PutStr("    "); }
/* the file 'name' in the current directory goes to 'to' under the name 'as'. Nothing half done stays there */
static void file(struct Cmd *b, char *name, BPTR to, char *as, char *shown, LONG level)
{
    BPTR in, out, old; struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); LONG n = 0, e = 0;
    if (!f || !(in = Open(name, MODE_OLDFILE))) { cant(b, name, "in", IoErr()); if (!b->many) { b->err = IoErr(); b->rc = FAIL; } if (f) FreeDosObject(DOS_FIB, f); return; }
    if (!((struct FileHandle *)BADDR(in))->fh_Type || !ExamineFH(in, f))         /* NIL: has nobody to ask */
        f->fib_FileName[0] = 0;
    old = CurrentDir(to); out = Open(as, MODE_NEWFILE); e = IoErr(); CurrentDir(old);
    if (!out) cant(b, shown, "out", e);
    else {
        if (b->show) { INDENT(2 * level) say("   %s..", FilePart(name)); Flush(Output()); }
        while ((n = Read(in, b->buf, b->size)) > 0) {
            if (Write(out, b->buf, n) != n) { n = -2; break; }
            if (CheckSignal(SIGBREAKF_CTRL_C)) { SetIoErr(ERROR_BREAK); n = -3; break; }
        }
        if (n < 0) e = IoErr();
        if (!Close(out) && !n) { n = -2; e = IoErr(); }
        CurrentDir(to);
        if (n) {
            DeleteFile(as);
            if (b->show) PutStr("\n");
            if (n == -3) PrintFault(e, NULL);
            else { char why[84]; Fault(e, NULL, why, 84); say("Error in %s - %s\nDestination file \"%s\" removed.\n", n == -2 ? "writing" : "reading", why, shown); }
            b->err = e; b->rc = 10; b->stop = 1;
        } else if (f->fib_FileName[0]) {
            if (b->a[CLONE] || b->a[COM]) if (f->fib_Comment[0]) SetComment(as, f->fib_Comment);
            if (b->a[CLONE] || b->a[DATES_]) SetFileDate(as, &f->fib_Date);
            if (!b->a[NOPRO] && (f->fib_Protection & ~FIBF_ARCHIVE)) SetProtection(as, f->fib_Protection & ~FIBF_ARCHIVE);
        }
        CurrentDir(old);
        if (!n && b->show) PutStr("copied.\n");
    }
    Close(in); FreeDosObject(DOS_FIB, f);
}
static void contents(struct Cmd *b, BPTR from, BPTR to, LONG level);
/* a drawer that was met: with ALL it is made and filled */
static void drawer(struct Cmd *b, char *name, BPTR to, LONG level)
{
    char *as = FilePart(name); BPTR from, sub, old; LONG new = 0;
    if (b->show) { INDENT(2 * level + 2) say("%s (Dir)", as); }
    if (!b->a[ALL]) { if (b->show) PutStr("\n"); return; }
    if (!(from = Lock(name, SHARED_LOCK))) { b->err = IoErr(); if (b->show) PutStr("\n"); cant(b, name, "in", b->err); return; }
    if (SameLock(from, b->to) == LOCK_SAME) {
        if (b->show) PutStr("\n");
        say("Infinite loop in \"%s\".\n", as); b->rc = FAIL; b->stop = 1; UnLock(from); return;
    }
    old = CurrentDir(to);
    if (!(sub = Lock(as, SHARED_LOCK)) && (sub = CreateDir(as))) { UnLock(sub); sub = Lock(as, SHARED_LOCK); new = 1; }        /* CreateDir()'s lock is exclusive */
    if (!sub) b->err = IoErr();
    CurrentDir(old);
    if (b->show) PutStr(new ? "   [created]\n" : "\n");
    if (sub) { contents(b, from, sub, level + 1); UnLock(sub); } else cant(b, as, "out", b->err);
    UnLock(from);
}
static void contents(struct Cmd *b, BPTR from, BPTR to, LONG level)
{
    struct FileInfoBlock *f = NULL; BPTR old = CurrentDir(from); LONG e;
    if ((UBYTE *)&f - (UBYTE *)b->me->pr_Task.tc_SPLower < 1200 || !(f = AllocDosObject(DOS_FIB, NULL))) { SetIoErr(ERROR_NO_FREE_STORE); b->rc = fault(b, "Copy"); b->stop = 1; }
    else if (!Examine(from, f)) b->rc = fault(b, "Copy");
    else {
        while (!b->stop && ExNext(from, f)) {
            if (f->fib_DirEntryType > 0) drawer(b, f->fib_FileName, to, level); else file(b, f->fib_FileName, to, f->fib_FileName, f->fib_FileName, level);
            if (!b->stop && CheckSignal(SIGBREAKF_CTRL_C)) { SetIoErr(ERROR_BREAK); fault(b, NULL); b->rc = 10; b->stop = 1; }
        }
        if (!b->stop && (e = IoErr()) != ERROR_NO_MORE_ENTRIES) { SetIoErr(e); b->rc = fault(b, "Copy"); }
    }
    if (f) FreeDosObject(DOS_FIB, f);
    CurrentDir(old);
}
static LONG start(struct Cmd *b)
{
    char *here[2] = { "", NULL }, **from = LIST(FROM), *to = STR(TO); struct AnchorPath *ap = NULL; BPTR l; LONG e, dir = 0, first, wild; APTR window = b->me->pr_WindowPtr;
    if (!from || !*from) from = here;            /* the current drawer */
    if (b->a[NOREQ]) b->me->pr_WindowPtr = (APTR)-1;
    for (b->size = b->a[BUF] && NUM(BUF) > 0 && NUM(BUF) < 0x100000 ? NUM(BUF) << 9 : 0x20000; !(b->buf = AllocVec(b->size, MEMF_PUBLIC)) && b->size > 512; b->size >>= 1) ;
    if (!b->buf || !(ap = c_anchor(b, NULL))) { SetIoErr(ERROR_NO_FREE_STORE); b->rc = fault(b, "Copy"); goto end; }
    if ((l = Lock(to, SHARED_LOCK))) { if (Examine(l, &ap->ap_Info) && ap->ap_Info.fib_DirEntryType > 0) { dir = 1; b->to = l; } else UnLock(l); }
    else if ((e = IoErr()) == ERROR_DEVICE_NOT_MOUNTED && !c_same(to, "NIL:")) { b->rc = fault(b, "Copy"); goto end; }
    first = l == 0;                              /* there is nothing of that name yet */
    b->many = from[1] != NULL;
    for (; *from && !b->stop; from++) {
        c_anchor(b, ap);
        e = MatchFirst(*from, ap); wild = ap->ap_Flags & APF_ITSWILD;
        if (e == ERROR_NO_MORE_ENTRIES && wild) { MatchEnd(ap); continue; }
        if (e) { cant(b, *from, "in", e); if (!b->many) { b->err = e; b->rc = FAIL; } MatchEnd(ap); if (e == ERROR_BREAK) break; continue; }
        if (!wild && ap->ap_Info.fib_DirEntryType <= 0 && !b->many) MatchEnd(ap);
        else {
            b->many = 1; b->show = !b->a[QUIET];
            if (!dir) {
                if (!first) { PutStr("Destination must be a directory.\n"); b->rc = 10; MatchEnd(ap); break; }
                if ((l = CreateDir(to))) { UnLock(l); l = Lock(to, SHARED_LOCK); }
                if (!(b->to = l)) { b->err = IoErr(); Fault(b->err, NULL, ap->ap_Buf, 84); say("Copy: %s - %s\n", to, ap->ap_Buf); b->rc = FAIL; MatchEnd(ap); break; }
                if (b->show) say("   %s   [created]\n", to);
                dir = 1;
            }
            if (wild) for (; !e && !b->stop; e = MatchNext(ap)) { if (ap->ap_Info.fib_DirEntryType > 0) drawer(b, ap->ap_Buf, b->to, 0); else file(b, ap->ap_Buf, b->to, FilePart(ap->ap_Buf), FilePart(ap->ap_Buf), 0); }
            MatchEnd(ap);
            if (e == ERROR_BREAK) { SetIoErr(e); fault(b, NULL); b->rc = 10; break; }
            if (wild) continue;
            if (ap->ap_Info.fib_DirEntryType > 0) { if ((l = Lock(*from, SHARED_LOCK))) { contents(b, l, b->to, 0); UnLock(l); } else cant(b, *from, "in", IoErr()); continue; }
        }
        file(b, *from, dir ? b->to : b->me->pr_CurrentDir, dir ? (char *)FilePart(*from) : to, b->many ? (char *)FilePart(*from) : to, 0);
    }
end:
    UnLock(b->to); FreeVec(ap); FreeVec(b->buf);
    b->me->pr_WindowPtr = window;
    return b->rc;
}
