/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: locks and files. Every call is a packet to a file system; here is who gets it, with which lock, and what happens when it fails.
 * Written from the autodocs and from the packets that 3.1's library sends (tests/dosfile.c), see docs/dos.md */
#include "dos.h"
#include <dos/filehandler.h>
#include <utility/hooks.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (*(struct ExecBase **)4)

#define NAMEMAX 254                                             /* longer ones are refused; 3.1 takes the first part, or anything */

static struct Process *self(void) { return (struct Process *)SysBase->ThisTask; }

static LONG pkt(struct MsgPort *to, LONG type, LONG a, LONG b, LONG c, LONG d) { LONG x[5]; x[0] = a; x[1] = b; x[2] = c; x[3] = d; x[4] = 0; return o_DoPkt(to, type, x); }

/* with "please insert the disk again" and the like; bad is the answer that means failure */
static LONG ask(struct DosLibrary *DOSBase, struct MsgPort *to, LONG kind, ULONG what, LONG bad, LONG type, LONG a, LONG b, LONG c, LONG d)
{
    LONG r;
    do r = pkt(to, type, a, b, c, d); while (r == bad && !ErrorReport(IoErr(), kind, what, to));
    return r;
}
#define ASKLOCK(l, bad, type, a, b) ask(DOSBase, taskof(l), REPORT_LOCK, l, bad, type, a, b, 0, 0)
#define ASKFILE(h, bad, type, a, b, c) ask(DOSBase, (h)->fh_Type, REPORT_STREAM, MKBADDR(h), bad, type, a, b, c, 0)

/* no lock: the file system that the process started from */
static struct MsgPort *taskof(BPTR l) { return l ? ((struct FileLock *)BADDR(l))->fl_Task : (struct MsgPort *)self()->pr_FileSystemTask; }

/* a name as the packets want it, on a long word */
static BOOL toname(ULONG *to, UBYTE *s)
{
    UBYTE *b = (UBYTE *)to + 1; LONG n;
    for (n = 0; s[n]; n++) { if (n == NAMEMAX) { seterr(ERROR_INVALID_COMPONENT_NAME); return 0; } b[n] = s[n]; }
    b[n] = 0; b[-1] = n;
    return DOSTRUE;
}
#define NAMESIZE ((NAMEMAX + 2 + 3) / 4)
/* room for one on the stack, which may be on any even address: a program decides that. gcc does not look after it, and the BPTR would lose the 2 */
#define NAME(b) ULONG b##_room[NAMESIZE + 1], *b = (ULONG *)(((ULONG)b##_room + 3) & ~3)

static BOOL isname(UBYTE *s, const char *t) { for (; *t; s++, t++) if (up(*s) != *t) return 0; return !*s; }

/* ---- calls with a name ---- */

/* a[at] gets the lock and a[at + 1] the name. Goes through all the directories of an assign, and follows soft links */
#define ONLYFIRST 1             /* not the other directories */
#define ISOPEN 2                /* a[0] is a file handle */
static LONG onname(struct DosLibrary *DOSBase, LONG type, STRPTR name, LONG at, LONG *a, LONG flags)
{
    NAME(b); struct DevProc *dp = 0, *next; UBYTE *link = 0; LONG r = 0, e, links = 0;
    if (!toname(b, name) || !(dp = GetDeviceProc(name, 0))) return 0;
    a[at + 1] = MKBADDR(b);
    for (;;) {
        a[at] = dp->dvp_Lock;
        if (flags & ISOPEN) ((struct FileHandle *)BADDR(a[0]))->fh_Type = dp->dvp_Port;
        if ((r = o_DoPkt(dp->dvp_Port, type, a))) break;
        e = IoErr();
        if (e == ERROR_OBJECT_NOT_FOUND && dp->dvp_Flags & DVPF_ASSIGN && !(flags & ONLYFIRST)) {
            if (!(dp = GetDeviceProc(name, dp))) { seterr(e); break; }
            continue;
        }
        if (e == ERROR_IS_SOFT_LINK && links++ < 15 && (link || (link = getmem(256)))) {
            if (ReadLink(dp->dvp_Port, dp->dvp_Lock, (UBYTE *)b + 1, link, 256) < 0) { if (!IoErr()) seterr(ERROR_LINE_TOO_LONG); break; }
            if (!toname(b, link)) break;
            name = (UBYTE *)b + 1;
            for (e = 0; name[e] && name[e] != ':'; e++) ;       /* without a device it means the same place as the link's own name; 3.1 takes the current directory */
            if (e && name[e]) { next = GetDeviceProc(name, 0); if (!next) break; FreeDeviceProc(dp); dp = next; }
            continue;
        }
        if (ErrorReport(e, REPORT_LOCK, dp->dvp_Lock, dp->dvp_Port)) { seterr(e); break; }
    }
    if (dp) { e = IoErr(); FreeDeviceProc(dp); seterr(e); }
    if (link) { e = IoErr(); freemem(link); seterr(e); }
    return r;
}

BPTR o_Lock(STRPTR name, LONG mode, struct DosLibrary *dos) { LONG a[5]; a[2] = mode; a[3] = a[4] = 0; return onname(dos, ACTION_LOCATE_OBJECT, name, 0, a, 0); }
BPTR o_CreateDir(STRPTR name, struct DosLibrary *dos) { LONG a[5]; a[2] = a[3] = a[4] = 0; return onname(dos, ACTION_CREATE_DIR, name, 0, a, 0); }
LONG o_DeleteFile(STRPTR name, struct DosLibrary *dos) { LONG a[5]; a[2] = a[3] = a[4] = 0; return onname(dos, ACTION_DELETE_OBJECT, name, 0, a, 0); }
LONG o_MakeLink(STRPTR name, LONG to, LONG soft, struct DosLibrary *dos) { LONG a[5]; a[2] = to; a[3] = soft; a[4] = 0; return onname(dos, ACTION_MAKE_LINK, name, 0, a, 0); }
LONG o_SetAny(STRPTR name, LONG value, LONG type, struct DosLibrary *dos) { LONG a[5]; a[0] = 0; a[3] = value; a[4] = 0; return onname(dos, type, name, 1, a, 0); }     /* protection, date, owner */
LONG o_SetComment(STRPTR name, STRPTR text, struct DosLibrary *dos) { NAME(b); return toname(b, text) ? o_SetAny(name, MKBADDR(b), ACTION_SET_COMMENT, dos) : 0; }

LONG o_Rename(STRPTR from, STRPTR to, struct DosLibrary *DOSBase)
{
    NAME(b); NAME(c); struct DevProc *p, *q; LONG r = 0, e;
    if (!toname(b, from) || !toname(c, to) || !(p = GetDeviceProc(from, 0))) return 0;
    if ((q = GetDeviceProc(to, 0))) {
        if (p->dvp_Port != q->dvp_Port) seterr(ERROR_RENAME_ACROSS_DEVICES);
        else r = ask(DOSBase, p->dvp_Port, REPORT_LOCK, p->dvp_Lock, 0, ACTION_RENAME_OBJECT, p->dvp_Lock, MKBADDR(b), q->dvp_Lock, MKBADDR(c));
    }
    e = IoErr(); if (q) FreeDeviceProc(q); FreeDeviceProc(p); seterr(e);
    return r;
}

/* ---- calls for a whole device ---- */

static LONG ondevice(struct DosLibrary *DOSBase, STRPTR name, LONG type, LONG a, LONG b)
{
    struct DevProc *p = GetDeviceProc(name, 0); LONG r, e;
    if (!p) return 0;
    r = ask(DOSBase, p->dvp_Port, REPORT_LOCK, p->dvp_Lock, 0, type, a, b, 0, 0);
    e = IoErr(); FreeDeviceProc(p); seterr(e);
    return r;
}
LONG o_Inhibit(STRPTR name, LONG on, struct DosLibrary *dos) { return ondevice(dos, name, ACTION_INHIBIT, on, 0); }
LONG o_AddBuffers(STRPTR name, LONG n, struct DosLibrary *dos) { return ondevice(dos, name, ACTION_MORE_CACHE, n, 0); }
LONG o_Relabel(STRPTR name, STRPTR label, struct DosLibrary *dos) { NAME(b); return toname(b, label) ? ondevice(dos, name, ACTION_RENAME_DISK, MKBADDR(b), 0) : 0; }
LONG o_Format(STRPTR name, STRPTR label, ULONG type, struct DosLibrary *dos) { NAME(b); return toname(b, label) ? ondevice(dos, name, ACTION_FORMAT, MKBADDR(b), type) : 0; }

/* one that does not know the question is a file system if it has a root directory */
LONG o_IsFileSystem(STRPTR name, struct DosLibrary *DOSBase)
{
    ULONG b[NAMESIZE]; UBYTE *t = (UBYTE *)b; LONG r, i; BPTR l;
    if (isname(name, "NIL:") || isname(name, "*")) { seterr(ERROR_ACTION_NOT_KNOWN); return 0; }        /* *: the window, also when there is none */
    r = ondevice(DOSBase, name, ACTION_IS_FILESYSTEM, 0, 0);
    if (r || IoErr() != ERROR_ACTION_NOT_KNOWN) return r;
    for (i = 0; name[i] && name[i] != ':' && i < NAMEMAX - 1; i++) t[i] = name[i];
    if (name[i] != ':') i = 0;
    t[i] = ':'; t[i + 1] = 0;
    if (!(l = o_Lock(t, SHARED_LOCK, DOSBase))) return 0;
    UnLock(l);
    return DOSTRUE;
}

/* ---- calls with a lock ---- */

void o_UnLock(BPTR l) { LONG e; if (l) { e = self()->pr_Result2; pkt(taskof(l), ACTION_FREE_LOCK, l, 0, 0, 0); seterr(e); } }
BPTR o_DupLock(BPTR l, struct DosLibrary *DOSBase) { return l ? ASKLOCK(l, 0, ACTION_COPY_DIR, l, 0) : 0; }
/* file systems put name and comment there as BCPL strings, programs want them with a zero */
static void cstring(UBYTE *s, LONG most) { LONG n = *s; if (n > most) n = most; for (; n > 0; n--, s++) *s = s[1]; *s = 0; }
static LONG ctext(LONG ok, struct FileInfoBlock *f) { if (ok) { cstring(f->fib_FileName, sizeof(f->fib_FileName) - 1); cstring(f->fib_Comment, sizeof(f->fib_Comment) - 1); } return ok; }

LONG o_Examine(BPTR l, struct FileInfoBlock *f, struct DosLibrary *DOSBase) { return ctext(ASKLOCK(l, 0, ACTION_EXAMINE_OBJECT, l, MKBADDR(f)), f); }
LONG o_ExNext(BPTR l, struct FileInfoBlock *f, struct DosLibrary *DOSBase) { if (!l) { seterr(ERROR_INVALID_LOCK); return 0; } return ctext(ASKLOCK(l, 0, ACTION_EXAMINE_NEXT, l, MKBADDR(f)), f); }
LONG o_Info(BPTR l, struct InfoData *d, struct DosLibrary *DOSBase) { return ASKLOCK(l, 0, ACTION_INFO, l, MKBADDR(d)); }
BPTR o_ParentDir(BPTR l, struct DosLibrary *DOSBase) { return ASKLOCK(l, 0, ACTION_PARENT, l, 0); }

LONG o_SameLock(BPTR a, BPTR b)
{
    struct FileLock *x = BADDR(a), *y = BADDR(b);
    if (a == b) return LOCK_SAME;
    if (!a || !b || x->fl_Task != y->fl_Task || x->fl_Volume != y->fl_Volume) return LOCK_DIFFERENT;
    return pkt(x->fl_Task, ACTION_SAME_LOCK, a, b, 0, 0) ? LOCK_SAME : LOCK_SAME_VOLUME;
}
LONG o_SameDevice(BPTR a, BPTR b) { return a && b && taskof(a) == taskof(b) ? DOSTRUE : 0; }

/* a path is written from its end to its beginning */
LONG o_NameFromLock(BPTR l, STRPTR buf, LONG size, struct DosLibrary *DOSBase)
{
    BPTR up; LONG e = 0, at = size, n, first = 1; struct FileInfoBlock *f; UBYTE *s;
    if (size <= 0) { seterr(ERROR_LINE_TOO_LONG); return 0; }
    if (!l) { if (size < 5) { *buf = 0; seterr(ERROR_LINE_TOO_LONG); return 0; } for (s = "SYS:"; (*buf++ = *s++); ) ; return DOSTRUE; }
    *buf = 0;
    if (!(l = o_DupLock(l, DOSBase))) return 0;
    if (!(f = getmem(sizeof(*f)))) { o_UnLock(l); seterr(ERROR_NO_FREE_STORE); return 0; }
    buf[--at] = 0;
    for (;;) {
        up = o_ParentDir(l, DOSBase); e = up ? 0 : IoErr();
        if (e) break;
        if (up) { if (!o_Examine(l, f, DOSBase)) { e = IoErr(); o_UnLock(up); break; } s = f->fib_FileName; for (n = 0; s[n]; n++) ; }
        else {
            struct DosList *v = BADDR(((struct FileLock *)BADDR(l))->fl_Volume);
            if (!v || !v->dol_Name) { e = ERROR_DEVICE_NOT_MOUNTED; break; }
            s = BADDR(v->dol_Name); n = *s++;
        }
        if (n + (up ? !first : 1) > at) { if (up) o_UnLock(up); e = ERROR_LINE_TOO_LONG; break; }
        if (!up) buf[--at] = ':'; else if (!first) buf[--at] = '/';
        while (n > 0) buf[--at] = s[--n];
        first = 0; o_UnLock(l); l = up;
        if (!l) break;
    }
    freemem(f);
    if (l) o_UnLock(l);
    if (e) { *buf = 0; seterr(e); return 0; }
    s = buf + at;
    if (s[0]) { for (n = 0; s[n + 1]; n++) ; if (s[n] == '/') s[n] = 0; }
    while ((*buf++ = *s++)) ;
    seterr(0);
    return DOSTRUE;
}

/* ---- calls with a file ---- */

/* no file system: what is written is gone, nothing to read */
static BPTR nothing(struct FileHandle *h) { h->fh_Func1 = h->fh_Func2 = h->fh_Func3 = 0; return MKBADDR(h); }

BPTR o_Open(STRPTR name, LONG mode, struct DosLibrary *DOSBase)
{
    struct FileHandle *h = o_AllocDosObject(DOS_FILEHANDLE, 0, DOSBase); LONG a[5], r, e;
    if (!h) return 0;
    a[0] = MKBADDR(h); a[3] = a[4] = 0;
    if (isname(name, "NIL:")) return nothing(h);
    if (name[0] == '*' && !name[1] || isname(name, "CONSOLE:")) {
        ULONG room[5], *b = (ULONG *)(((ULONG)room + 3) & ~3); struct MsgPort *c = self()->pr_ConsoleTask;
        if (!c) return nothing(h);
        toname(b, name); h->fh_Type = c; r = ask(DOSBase, c, REPORT_TASK, 0, 0, mode, a[0], 0, MKBADDR(b), 0);
    } else r = onname(DOSBase, mode, name, 1, a, ISOPEN | (mode == MODE_NEWFILE ? ONLYFIRST : 0));
    if (r) return MKBADDR(h);
    e = IoErr(); o_FreeDosObject(DOS_FILEHANDLE, h); seterr(e);
    return 0;
}

BPTR o_OpenFromLock(BPTR l, struct DosLibrary *DOSBase)
{
    struct FileHandle *h; LONG e;
    if (!l) { seterr(ERROR_OBJECT_WRONG_TYPE); return 0; }
    if (!(h = o_AllocDosObject(DOS_FILEHANDLE, 0, DOSBase))) return 0;
    h->fh_Type = taskof(l);
    if (ASKLOCK(l, 0, ACTION_FH_FROM_LOCK, MKBADDR(h), l)) return MKBADDR(h);
    e = IoErr(); o_FreeDosObject(DOS_FILEHANDLE, h); seterr(e);
    return 0;
}

/* Read(), Write() and Seek() know nothing of the buffer */
/* a handle of 0: from an Open() that failed and whose answer nobody looked at. 3.1 bears it, and so do the calls in buffer.c */
static LONG nofile(void) { seterr(ERROR_INVALID_LOCK); return -1; }
LONG o_Read(struct FileHandle *h, APTR buf, LONG n, struct DosLibrary *DOSBase) { return !h ? nofile() : h->fh_Type ? ASKFILE(h, -1, ACTION_READ, h->fh_Arg1, (LONG)buf, n) : 0; }
LONG o_Write(struct FileHandle *h, APTR buf, LONG n, struct DosLibrary *DOSBase) { return !h ? nofile() : h->fh_Type ? ASKFILE(h, -1, ACTION_WRITE, h->fh_Arg1, (LONG)buf, n) : n; }
LONG o_SeekFile(struct FileHandle *h, LONG pos, LONG mode, struct DosLibrary *DOSBase) { return h->fh_Type ? ASKFILE(h, -1, ACTION_SEEK, h->fh_Arg1, pos, mode) : 0; }
LONG o_EndFile(struct FileHandle *h, struct DosLibrary *DOSBase) { return ASKFILE(h, 0, ACTION_END, h->fh_Arg1, 0, 0); }

LONG o_WaitForChar(struct FileHandle *h, LONG us) { return h && h->fh_Type ? pkt(h->fh_Type, ACTION_WAIT_CHAR, us, 0, 0, 0) : 0; }
LONG o_SetMode(struct FileHandle *h, LONG mode) { return h && h->fh_Type ? pkt(h->fh_Type, ACTION_SCREEN_MODE, mode, 0, 0, 0) : 0; }
LONG o_IsInteractive(struct FileHandle *h) { return h && h->fh_Port ? DOSTRUE : 0; }
LONG o_SetFileSize(struct FileHandle *h, LONG pos, LONG mode) { LONG r = h->fh_Type ? pkt(h->fh_Type, ACTION_SET_FILE_SIZE, h->fh_Arg1, pos, mode, 0) : 0; return r < 0 ? -1 : r; }
BPTR o_DupLockFromFH(struct FileHandle *h, struct DosLibrary *DOSBase) { return h->fh_Type ? ASKFILE(h, 0, ACTION_COPY_DIR_FH, h->fh_Arg1, 0, 0) : 0; }
BPTR o_ParentOfFH(struct FileHandle *h, struct DosLibrary *DOSBase) { return h->fh_Type ? ASKFILE(h, 0, ACTION_PARENT_FH, h->fh_Arg1, 0, 0) : 0; }
LONG o_ExamineFH(struct FileHandle *h, struct FileInfoBlock *f, struct DosLibrary *DOSBase) { return h->fh_Type ? ctext(ASKFILE(h, 0, ACTION_EXAMINE_FH, h->fh_Arg1, MKBADDR(f), 0), f) : 0; }

LONG o_ChangeMode(LONG what, BPTR x, LONG mode)
{
    struct MsgPort *to = what == CHANGE_LOCK ? taskof(x) : ((struct FileHandle *)BADDR(x))->fh_Type;
    return to ? pkt(to, ACTION_CHANGE_MODE, what, x, mode, 0) : 0;
}

LONG o_NameFromFH(struct FileHandle *h, STRPTR buf, LONG size, struct DosLibrary *DOSBase)
{
    BPTR l; struct FileInfoBlock *f; LONG r = 0, e;
    if (!(l = o_ParentOfFH(h, DOSBase))) return 0;
    if (!(f = getmem(sizeof(*f)))) seterr(ERROR_NO_FREE_STORE);
    else if (o_ExamineFH(h, f, DOSBase) && o_NameFromLock(l, buf, size, DOSBase)) r = AddPart(buf, f->fib_FileName, size);
    e = IoErr(); freemem(f); o_UnLock(l); seterr(e);
    return r;
}

LONG o_ReadLink(struct MsgPort *to, BPTR l, STRPTR path, STRPTR buf, ULONG size) { return pkt(to, ACTION_READ_LINK, l, (LONG)path, (LONG)buf, size); }

/* ---- a directory in one go ---- */

/* for a file system that cannot do it. Between two calls eac_LastKey holds the FileInfoBlock, with an entry in it that did not fit any more */
static BOOL wanted(struct ExAllControl *c, struct ExAllData *d, LONG type, struct DosLibrary *DOSBase)
{
    if (c->eac_MatchString && !o_MatchPattern(c->eac_MatchString, d->ed_Name, 1)) return 0;
    if (c->eac_MatchFunc) {
        register struct Hook *a0 __asm("a0") = c->eac_MatchFunc; register struct ExAllData *a1 __asm("a1") = d; register LONG *a2 __asm("a2") = &type; register LONG d0 __asm("d0");
        __asm volatile("move.l 8(%1),%0; exg %0,a3; jsr (a3); move.l %0,a3" : "=&d"(d0), "+a"(a0), "+a"(a1) : "a"(a2), "m"(type) : "d1", "cc", "memory");
        return d0 != 0;
    }
    return DOSTRUE;
}

/* gives the size, 0 if there is no room */
static LONG entry(struct ExAllData *d, LONG room, LONG type, struct FileInfoBlock *f)
{
    static const UBYTE fixed[] = { 0, 8, 12, 16, 20, 32, 36, 40 }; UBYTE *s; LONG n = fixed[type], name = n, note = 0;
    n += len(f->fib_FileName) + 1;
    if (type >= ED_COMMENT) { note = n; n += len(f->fib_Comment) + 1; }
    n = (n + 1) & ~1;
    if (n > room) return 0;
    d->ed_Next = 0; d->ed_Name = (UBYTE *)d + name;
    for (s = f->fib_FileName; (*((UBYTE *)d + name++) = *s++); ) ;
    if (type >= ED_TYPE) d->ed_Type = f->fib_DirEntryType;
    if (type >= ED_SIZE) d->ed_Size = f->fib_Size;
    if (type >= ED_PROTECTION) d->ed_Prot = f->fib_Protection;
    if (type >= ED_DATE) { d->ed_Days = f->fib_Date.ds_Days; d->ed_Mins = f->fib_Date.ds_Minute; d->ed_Ticks = f->fib_Date.ds_Tick; }
    if (note) { d->ed_Comment = (UBYTE *)d + note; for (s = f->fib_Comment; (*((UBYTE *)d + note++) = *s++); ) ; }
    if (type >= ED_OWNER) { d->ed_OwnerUID = f->fib_OwnerUID; d->ed_OwnerGID = f->fib_OwnerGID; }
    return n;
}

LONG o_ExAll(BPTR l, struct ExAllData *buf, LONG size, LONG type, struct ExAllControl *c, struct DosLibrary *DOSBase)
{
    LONG a[5], n, e; struct FileInfoBlock *f; struct ExAllData *d = buf, *last = 0; BOOL ready;
    a[0] = l; a[1] = (LONG)buf; a[2] = size; a[3] = type; a[4] = (LONG)c;
    if ((n = o_DoPkt(taskof(l), ACTION_EXAMINE_ALL, a)) || IoErr() != ERROR_ACTION_NOT_KNOWN) return n;
    c->eac_Entries = 0; f = (struct FileInfoBlock *)c->eac_LastKey; ready = f != 0;
    if (!f) {
        if (!(f = getmem(sizeof(*f)))) { seterr(ERROR_NO_FREE_STORE); return 0; }
        if (!o_Examine(l, f, DOSBase)) { e = IoErr(); goto over; }
        if (type < ED_NAME || type > ED_OWNER) { e = ERROR_BAD_NUMBER; goto over; }
        if (f->fib_DirEntryType < 0) { e = ERROR_OBJECT_WRONG_TYPE; goto over; }
    }
    for (;;) {
        if (!ready && !o_ExNext(l, f, DOSBase)) { e = IoErr(); goto over; }
        ready = 0;
        if (!(n = entry(d, size, type, f))) break;
        if (!wanted(c, d, type, DOSBase)) continue;
        if (last) last->ed_Next = d;
        last = d; d = (struct ExAllData *)((UBYTE *)d + n); size -= n; c->eac_Entries++;
    }
    if (!last) { e = ERROR_BUFFER_OVERFLOW; goto over; }        /* 3.1 says "go on" here, for ever */
    c->eac_LastKey = (ULONG)f; seterr(0);
    return DOSTRUE;
over:
    freemem(f); c->eac_LastKey = 0; seterr(e);
    return 0;
}

void o_ExAllEnd(BPTR l, struct ExAllData *buf, LONG size, LONG type, struct ExAllControl *c)
{
    LONG a[5];
    a[0] = l; a[1] = (LONG)buf; a[2] = size; a[3] = type; a[4] = (LONG)c;
    if (!o_DoPkt(taskof(l), ACTION_EXAMINE_ALL_END, a) && self()->pr_Result2 == ERROR_ACTION_NOT_KNOWN && c->eac_LastKey) { freemem((APTR)c->eac_LastKey); c->eac_LastKey = 0; seterr(ERROR_ACTION_NOT_KNOWN); }
}
