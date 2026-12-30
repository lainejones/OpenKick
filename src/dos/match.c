/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: MatchFirst(), MatchNext(), MatchEnd(), notification and record locks. Written from the autodocs, dos/dosasl.h, dos/notify.h, dos/record.h and from
 * what 3.1's library answers and sends (tests/dosmatch.c), see docs/dos.md
 *
 * A pattern becomes a chain, a part of the path in each: what comes before the first pattern in one piece ("RAM:a/b/"), then a pattern, or names up to the next pattern
 * ("sub/"), the last one without its '/'. The part behind them, if a directory is entered (APF_DODIR), is "everything" (DDF_AllBit). Programs look at an_Lock of the
 * last one: the directory where the entry in ap_Info is. */
#include "dos.h"
#include <dos/notify.h>
#include <dos/record.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (*(struct ExecBase **)4)

#define PAT DDF_PatternBit
#define EXD DDF_ExaminedBit
#define FULL DDF_Completed      /* the last part of what was asked for */
#define ALL DDF_AllBit
#define ONE DDF_Single
#define NAMEMAX 254

static LONG ioerr(void) { return ((struct Process *)SysBase->ThisTask)->pr_Result2; }
static void copy(UBYTE *to, const UBYTE *from) { while ((*to++ = *from++)) ; }

/* room for a text of n characters */
static struct AChain *part(struct AnchorPath *a, struct AChain *after, LONG n, LONG flags)
{
    struct AChain *c = AllocVec(sizeof(*c) + n, MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) { a->ap_Flags |= APF_NOMEMERR; return 0; }
    c->an_Flags = flags; c->an_Parent = after;
    if (after) after->an_Child = c; else a->ap_Base = c;
    return c;
}

/* this one and all behind it */
static void drop(struct AnchorPath *a, struct AChain *c, struct DosLibrary *DOSBase)
{
    struct AChain *n;
    if (!c) return;
    if (c->an_Parent) c->an_Parent->an_Child = 0; else a->ap_Base = 0;
    for (; c; c = n) { n = c->an_Child; UnLock(c->an_Lock); FreeVec(c); }
}

/* the locks of the directories behind this one are out of date */
static void close(struct AChain *c, struct DosLibrary *DOSBase) { while (c) { UnLock(c->an_Lock); c->an_Lock = 0; c->an_Flags &= ~EXD; c = c->an_Child; } }

static BPTR lockin(BPTR dir, STRPTR name, struct DosLibrary *DOSBase)
{
    BPTR old = CurrentDir(dir), l = Lock(name, ACCESS_READ); LONG e = ioerr();
    CurrentDir(old); seterr(e);
    return l;
}

/* where the first part leads to. ":name" begins at the root, but RAM: takes it from the current directory */
static BPTR begin(STRPTR name, struct DosLibrary *DOSBase)
{
    BPTR l, up;
    if (name[0] != ':') return Lock(name, ACCESS_READ);
    if (!(l = Lock("", ACCESS_READ))) return 0;
    while ((up = ParentDir(l))) { UnLock(l); l = up; }
    if (name[1]) { up = l; l = lockin(up, name + 1, DOSBase); UnLock(up); }
    return l;
}

#define INFO(c) MKBADDR(&(c)->an_Info)

/* The next entry that fits this part: 0, or an error. Its an_Info tells about it */
static LONG entry(struct AnchorPath *a, struct AChain *c, struct DosLibrary *DOSBase)
{
    LONG e; BPTR l;
    if (c->an_Flags & PAT) {
        if (!(c->an_Flags & EXD)) {
            if (!Examine(c->an_Lock, (struct FileInfoBlock *)BADDR(INFO(c)))) return ioerr();
            c->an_Flags |= EXD;
            if (c->an_Info.fib_DirEntryType < 0) return ERROR_NO_MORE_ENTRIES;          /* a file has nothing in it */
        }
        for (;;) {
            if (a->ap_BreakBits && (e = SetSignal(0, a->ap_BreakBits) & a->ap_BreakBits)) { a->ap_FoundBreak = e; return ERROR_BREAK; }
            if (!ExNext(c->an_Lock, &c->an_Info)) return ERROR_NO_MORE_ENTRIES;         /* whatever the reason is, as in 3.1 */
            if (c->an_Child && c->an_Info.fib_DirEntryType < 0) continue;
            if (c->an_String[0] == P_ANY && !c->an_String[1] || o_MatchPattern(c->an_String, c->an_Info.fib_FileName, 1)) return 0;
        }
    }
    if (c->an_Flags & EXD) return ERROR_NO_MORE_ENTRIES;
    c->an_Flags |= EXD;
    if (a->ap_BreakBits && (e = SetSignal(0, a->ap_BreakBits) & a->ap_BreakBits)) { a->ap_FoundBreak = e; return ERROR_BREAK; }
    if (!(l = lockin(c->an_Lock, c->an_String, DOSBase))) {
        e = ioerr();                                            /* a file has nothing in it */
        return e == ERROR_OBJECT_WRONG_TYPE && Examine(c->an_Lock, &c->an_Info) && c->an_Info.fib_DirEntryType < 0 ? ERROR_NO_MORE_ENTRIES : e;
    }
    e = Examine(l, &c->an_Info) ? 0 : ioerr();
    if (c->an_Child && !e) c->an_Child->an_Lock = l; else UnLock(l);
    if (!e) {                                                   /* the name as it was asked for: a link tells that of the other */
        UBYTE *n = FilePart(c->an_String), *t = c->an_Info.fib_FileName; LONG i;
        for (i = 0; i < 107 && n[i]; i++) t[i] = n[i];
        t[i] = 0;
    }
    return e;
}

/* The path of the entry in ap_Buf; what does not fit is cut off. 3.1 wants a byte to spare for every part of the chain, so we do too */
static LONG path(struct AnchorPath *a)
{
    UBYTE *p = a->ap_Buf, *q, *end = p + a->ap_Strlen - 1; struct AChain *c; LONG spare = 1;
    if (a->ap_Strlen <= 0) return 0;
    for (c = a->ap_Base; ; c = c->an_Child, spare++) {
        for (q = c->an_Flags & PAT ? (UBYTE *)c->an_Info.fib_FileName : c->an_String; *q && p < end; ) *p++ = *q++;
        if (c == a->ap_Last || *q) break;
        if (p > a->ap_Buf && p < end && p[-1] != '/' && p[-1] != ':') *p++ = '/';
    }
    *p = 0;
    return p + spare > end ? ERROR_BUFFER_OVERFLOW : 0;
}

static LONG found(struct AnchorPath *a, struct AChain *c, struct AChain *before)
{
    LONG e;
    if (c != before) a->ap_Flags |= APF_DirChanged;
    a->ap_Last = c; CopyMem(&c->an_Info, &a->ap_Info, sizeof(a->ap_Info));
    e = path(a); seterr(e);
    return e;
}

/* after an error, and at the end, there is nothing more: MatchNext() says so from then on */
static LONG over(struct AnchorPath *a, LONG e, struct DosLibrary *DOSBase)
{
    if (!a->ap_Last || a->ap_Base->an_Child) a->ap_Flags |= APF_DirChanged;
    drop(a, a->ap_Base, DOSBase); a->ap_Last = 0; seterr(e);
    return e;
}

/* goes on from part c, which is open */
static LONG walk(struct AnchorPath *a, struct AChain *c, struct AChain *before, struct DosLibrary *DOSBase)
{
    LONG e; struct AChain *n;
    for (;;) {
        if (!(e = entry(a, c, DOSBase))) {
            if (!(n = c->an_Child)) return found(a, c, before);
            if (!n->an_Lock && !(n->an_Lock = lockin(c->an_Lock, c->an_Info.fib_FileName, DOSBase))) {
                if ((e = ioerr()) != ERROR_OBJECT_NOT_FOUND) return over(a, e, DOSBase);         /* gone since: the next one */
                continue;
            }
            n->an_Flags &= ~EXD; c = n; before = 0;
            continue;
        }
        if (e == ERROR_OBJECT_NOT_FOUND && !(a->ap_Flags & APF_ITSWILD) && !(c->an_Flags & ALL)) return over(a, e, DOSBase);
        if (e != ERROR_NO_MORE_ENTRIES && e != ERROR_OBJECT_NOT_FOUND) return over(a, e, DOSBase);
        close(c, DOSBase);
        if (!(n = c->an_Parent) || n == a->ap_Base && !(n->an_Flags & (PAT | FULL))) return over(a, ERROR_NO_MORE_ENTRIES, DOSBase);
        if (c->an_Flags & ALL) {                                /* entered: now the directory itself once more */
            drop(a, c, DOSBase); a->ap_Flags |= APF_DIDDIR;
            return found(a, n, 0);
        }
        c = n;
    }
}

static BOOL isnil(const UBYTE *s) { return up(s[0]) == 'N' && up(s[1]) == 'I' && up(s[2]) == 'L' && s[3] == ':'; }

LONG o_MatchFirst(STRPTR pat, struct AnchorPath *a, struct DosLibrary *DOSBase)
{
    LONG n = len(pat), size = n * 2 + 4, e = 0, w, k; UBYTE *s, *q, *mem, *raw, *cooked, *start, *first; struct AChain *c = 0; BOOL into = (a->ap_Flags & APF_DODIR) != 0;
    a->ap_Base = a->ap_Last = 0; a->ap_FoundBreak = 0; a->ap_Flags &= ~(APF_ITSWILD | APF_DODIR | APF_DIDDIR | APF_NOMEMERR | APF_DirChanged);
    if (a->ap_Strlen > 0) a->ap_Buf[0] = 0;
    if (!(mem = getmem(n + 1 + n + 1 + size))) { a->ap_Flags |= APF_NOMEMERR; seterr(ERROR_NO_FREE_STORE); return ERROR_NO_FREE_STORE; }
    s = mem; raw = s + n + 1; cooked = raw + n + 1; copy(s, pat);
    for (first = q = s; *q; q++) if (*q == ':') { first = q + 1; break; }          /* a device cannot be a pattern */
    q = s + n;
    if (q > first + 1 && q[-1] == '/' && q[-2] != '/') *--q = 0;
    /* start: what is not yet in the chain. q: the part that is looked at */
    for (start = s, q = first; ; ) {
        for (n = 0; q[n] && q[n] != '/'; n++) raw[n] = q[n];
        raw[n] = 0;
        if ((w = o_ParsePattern(raw, cooked, size, 0, DOSBase)) < 0) { e = ERROR_BAD_TEMPLATE; break; }
        if (w) {                                                /* only quoted ones: a name, but not as it is written here */
            for (k = 0; cooked[k] && (cooked[k] < 0x80 || cooked[k] > 0x8b); k++) ;
            if (!cooked[k]) w = -1;
        }
        if (!w && q[n]) { q += n + 1; continue; }
        if (q > start) {                                        /* names up to here */
            k = q - start;
            if (!(c = part(a, c, k, 0))) { e = ERROR_NO_FREE_STORE; break; }
            CopyMem(start, c->an_String, k);
        }
        if (w > 0 && o_ParsePattern(raw, cooked, size, 1, DOSBase) < 0) { e = ERROR_BAD_TEMPLATE; break; }
        if (!(c = part(a, c, len(cooked), w > 0 ? PAT : 0))) { e = ERROR_NO_FREE_STORE; break; }
        copy(c->an_String, cooked);
        if (w > 0) a->ap_Flags |= APF_ITSWILD;
        if (!q[n]) break;
        start = q += n + 1;
    }
    if (e) { freemem(mem); k = a->ap_Flags & APF_NOMEMERR; over(a, e, DOSBase); a->ap_Flags = a->ap_Flags & ~(APF_ITSWILD | APF_DirChanged) | k; seterr(e); return e; }
    if (!a->ap_Base->an_Child) a->ap_Base->an_Flags |= ONE;
    if (!(c->an_Flags & PAT)) c->an_Flags |= FULL;
    c = a->ap_Base;
    if (pat[0] == '*' && !pat[1] && !(a->ap_Flags & APF_ITSWILD)) {           /* the window, unless there is a file with that name: Copy * file */
        BPTR l = Lock(pat, ACCESS_READ);
        if (l) UnLock(l); else { drop(a, a->ap_Base, DOSBase); goto device; }
    }
    if (start = c->an_Child && !(c->an_Flags & PAT) ? c->an_String : 0) {       /* where it begins. The lock is the second part's; the first one has none */
        c->an_Flags |= ONE | EXD;
        if (!(c->an_Child->an_Lock = begin(start, DOSBase))) {
            e = ioerr(); w = a->ap_Flags & APF_ITSWILD; drop(a, a->ap_Base, DOSBase); a->ap_Flags &= ~APF_ITSWILD;
            if (first > s && !w && (e != ERROR_DEVICE_NOT_MOUNTED || isnil(pat)) && !IsFileSystem(pat)) {        /* a device without files: it is its own only entry */
device:         freemem(mem); for (k = 0; k < sizeof(a->ap_Info); k++) ((UBYTE *)&a->ap_Info)[k] = 0;
                if (!(c = part(a, 0, len(pat), ONE | FULL | EXD))) { seterr(ERROR_NO_FREE_STORE); return ERROR_NO_FREE_STORE; }
                copy(c->an_String, pat); for (k = 0; k < 107 && (a->ap_Info.fib_FileName[k] = pat[k]); k++) ;
                a->ap_Info.fib_DirEntryType = a->ap_Info.fib_EntryType = -1; c->an_Info = a->ap_Info; c->an_Lock = DupLock(((struct Process *)SysBase->ThisTask)->pr_CurrentDir); a->ap_Last = c; seterr(0);
                return 0;
            }
            freemem(mem); seterr(e);
            return e;
        }
        c = c->an_Child;
    } else if (!(c->an_Lock = Lock("", ACCESS_READ))) { freemem(mem); return over(a, ioerr(), DOSBase); }
    freemem(mem);
    if ((e = walk(a, c, 0, DOSBase)) || !into || a->ap_Flags & APF_ITSWILD || a->ap_Info.fib_DirEntryType < 0) return e;
    a->ap_Flags |= APF_DODIR;                                   /* wanted before there was anything to enter */
    return o_MatchNext(a, DOSBase);
}

LONG o_MatchNext(struct AnchorPath *a, struct DosLibrary *DOSBase)
{
    struct AChain *c = a->ap_Last, *n; LONG e, type; BOOL into = (a->ap_Flags & APF_DODIR) != 0;
    a->ap_Flags &= ~(APF_DODIR | APF_DirChanged);
    if (!c) { seterr(ERROR_NO_MORE_ENTRIES); return ERROR_NO_MORE_ENTRIES; }
    type = c->an_Info.fib_DirEntryType;
    if (into && type > 0) {
        if (type == ST_LINKDIR && !(a->ap_Flags & APF_FollowHLinks)) { a->ap_Flags |= APF_DIDDIR; return found(a, c, c); }
        if (!(n = part(a, c, 1, PAT | ALL))) return over(a, ERROR_NO_FREE_STORE, DOSBase);
        n->an_String[0] = P_ANY;
        if ((n->an_Lock = lockin(c->an_Lock, c->an_Flags & PAT ? c->an_Info.fib_FileName : c->an_String, DOSBase))) return walk(a, n, 0, DOSBase);
        if ((e = ioerr()) != ERROR_OBJECT_NOT_FOUND) return over(a, e, DOSBase);
        drop(a, n, DOSBase);                                             /* gone since */
    }
    return walk(a, c, c, DOSBase);
}

void o_MatchEnd(struct AnchorPath *a, struct DosLibrary *DOSBase) { LONG e = ioerr(); drop(a, a->ap_Base, DOSBase); a->ap_Last = 0; seterr(e); }

/* ---- notification ---- */

LONG o_StartNotify(struct NotifyRequest *n, struct DosLibrary *DOSBase)
{
    struct DevProc *p; UBYTE *s = n->nr_Name, *q, *b, *t; LONG r, e, x[5], size;
    n->nr_FullName = 0;
    if (!(p = GetDeviceProc(s, 0))) return 0;
    n->nr_Handler = p->dvp_Port; b = s;
    if (p->dvp_Lock) {                                          /* the file system gets a name that does not need one */
        for (q = s; *q; q++) if (*q == ':') { s = q + 1; break; }
        for (size = 256 + len(s) + 2; ; size *= 2) {
            if (!(b = getmem(size))) { e = ERROR_NO_FREE_STORE; r = 0; goto out; }
            if (NameFromLock(p->dvp_Lock, b, size - len(s) - 2)) break;
            e = ioerr(); freemem(b); r = 0;
            if (e != ERROR_LINE_TOO_LONG || size > 8000) goto out;
        }
        t = b + len(b); if (t > b && t[-1] != ':') *t++ = '/';
        copy(t, s);
    }
    n->nr_FullName = b; x[0] = (LONG)n; x[1] = x[2] = x[3] = x[4] = 0;
    r = o_DoPkt(p->dvp_Port, ACTION_ADD_NOTIFY, x); e = ioerr();
    if (!r) { if (b != n->nr_Name) freemem(b); n->nr_FullName = 0; }
out:
    FreeDeviceProc(p); seterr(e);
    return r;
}

void o_EndNotify(struct NotifyRequest *n, struct DosLibrary *DOSBase)
{
    LONG x[5], e; struct Message *m, *next; struct MsgPort *mp;
    if (!n->nr_FullName) return;                                /* it was never started */
    x[0] = (LONG)n; x[1] = x[2] = x[3] = x[4] = 0;
    n->nr_Flags &= ~NRF_MAGIC;
    o_DoPkt(n->nr_Handler, ACTION_REMOVE_NOTIFY, x); e = ioerr();
    if (n->nr_Flags & NRF_SEND_MESSAGE && n->nr_MsgCount && (mp = n->nr_stuff.nr_Msg.nr_Port)) {        /* those that nobody has looked at */
        Forbid();
        for (m = (struct Message *)mp->mp_MsgList.lh_Head; (next = (struct Message *)m->mn_Node.ln_Succ); m = next)
            if (((struct NotifyMessage *)m)->nm_Class == NOTIFY_CLASS && ((struct NotifyMessage *)m)->nm_Code == NOTIFY_CODE && ((struct NotifyMessage *)m)->nm_NReq == n) { Remove((struct Node *)m); n->nr_MsgCount--; ReplyMsg(m); }
        Permit();
    }
    if (n->nr_FullName != n->nr_Name) { freemem(n->nr_FullName); n->nr_FullName = 0; }
    seterr(e);
}

/* ---- record locks ---- */

LONG o_LockRecord(struct FileHandle *h, ULONG off, ULONG size, ULONG mode, ULONG ticks)
{
    LONG x[5];
    if (!h) { seterr(ERROR_INVALID_LOCK); return 0; }
    if (!h->fh_Type) return 0;
    x[0] = h->fh_Arg1; x[1] = off; x[2] = size; x[3] = mode; x[4] = ticks;
    return o_DoPkt(h->fh_Type, ACTION_LOCK_RECORD, x);
}

LONG o_UnLockRecord(struct FileHandle *h, ULONG off, ULONG size)
{
    LONG x[5];
    if (!h) { seterr(ERROR_INVALID_LOCK); return 0; }
    if (!h->fh_Type) return 0;
    x[0] = h->fh_Arg1; x[1] = off; x[2] = size; x[3] = x[4] = 0;
    return o_DoPkt(h->fh_Type, ACTION_FREE_RECORD, x);
}

/* all of them or none */
LONG o_LockRecords(struct RecordLock *r, ULONG ticks)
{
    struct RecordLock *q; LONG e;
    for (q = r; q->rec_FH; q++) if (!o_LockRecord(BADDR(q->rec_FH), q->rec_Offset, q->rec_Length, q->rec_Mode, ticks)) {
        e = ioerr();
        while (q-- > r) o_UnLockRecord(BADDR(q->rec_FH), q->rec_Offset, q->rec_Length);
        seterr(e);
        return 0;
    }
    return DOSTRUE;
}

/* every one is tried */
LONG o_UnLockRecords(struct RecordLock *r)
{
    LONG ok = DOSTRUE;
    for (; r->rec_FH; r++) if (!o_UnLockRecord(BADDR(r->rec_FH), r->rec_Offset, r->rec_Length)) ok = 0;
    return ok;
}
