/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: assigns, who is behind a name (GetDeviceProc), and the requesters that want a disk (ErrorReport). See docs/dos.md */
#include "dos.h"
#include <dos/filehandler.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#define SysBase (*(struct ExecBase **)4)

#define MAXNAME 30              /* of an assign */
#define AS dol_misc.dol_assign

static struct Process *self(void) { return (struct Process *)SysBase->ThisTask; }
static struct MsgPort *taskof(BPTR l) { return l ? ((struct FileLock *)BADDR(l))->fl_Task : 0; }
static LONG same(const UBYTE *s, const char *t, LONG n) { while (n && up(*s) == *t) { s++; t++; n--; } return !n && !*t; }

/* ---- assigns ---- */

static struct DosList *find(struct DosLibrary *DOSBase, STRPTR name, ULONG kinds) { return FindDosEntry(LockDosList(LDF_ALL | (kinds & (LDF_READ | LDF_WRITE))), name, kinds & ~(LDF_READ | LDF_WRITE)); }
#define UNLOCK(how) UnLockDosList(LDF_ALL | (how))

static void freeold(struct DosLibrary *DOSBase, BPTR lock, struct AssignList *a, STRPTR path)
{
    struct AssignList *next;
    if (lock) UnLock(lock);
    for (; a; a = next) { next = a->al_Next; UnLock(a->al_Lock); FreeVec(a); }
    FreeVec(path);
}

/* makes the assign, or makes it into this one; type -1 takes it away. only: just an entry of this type, or -1 */
static LONG assign(struct DosLibrary *DOSBase, STRPTR name, LONG type, BPTR lock, STRPTR path, LONG only)
{
    struct DosList *d, *gone = 0; BPTR olock = 0; struct AssignList *olist = 0; UBYTE *opath = 0, *p = 0; LONG n, r = DOSTRUE;
    if (len(name) > MAXNAME) { seterr(ERROR_INVALID_COMPONENT_NAME); return 0; }
    if (type == DLT_LATE || type == DLT_NONBINDING) {
        if (!path) path = "";
        n = len(path) + 1; if (!(p = AllocVec(n, MEMF_ANY))) { seterr(ERROR_NO_FREE_STORE); return 0; }
        CopyMem(path, p, n);
    }
    d = find(DOSBase, name, LDF_ASSIGNS | LDF_WRITE);
    if (only >= 0 && (!d || d->dol_Type != only)) r = 0;
    else if (!d && type >= 0) {
        if ((d = MakeDosEntry(name, type)) && !AddDosEntry(d)) { FreeDosEntry(d); d = 0; }
        if (!d) r = 0;
    }
    if (r && d) {
        olock = d->dol_Lock; olist = d->AS.dol_List; opath = d->AS.dol_AssignName;
        d->AS.dol_List = 0; d->AS.dol_AssignName = p; p = 0;
        if (type < 0) { RemDosEntry(d); gone = d; } else { d->dol_Type = type; d->dol_Lock = lock; d->dol_Task = taskof(lock); }
    }
    UNLOCK(LDF_WRITE);
    if (gone) FreeDosEntry(gone);
    n = IoErr(); FreeVec(p); if (r && d) { freeold(DOSBase, olock, olist, opath); if (!olock && !olist) seterr(n); }
    return r;
}

LONG o_AssignLock(STRPTR name, BPTR lock, struct DosLibrary *dos) { return assign(dos, name, lock ? DLT_DIRECTORY : -1, lock, 0, -1); }
LONG o_AssignLate(STRPTR name, STRPTR path, struct DosLibrary *dos) { return assign(dos, name, DLT_LATE, 0, path, -1); }
LONG o_AssignPath(STRPTR name, STRPTR path, struct DosLibrary *dos) { return assign(dos, name, DLT_NONBINDING, 0, path, -1); }

LONG o_AssignAdd(STRPTR name, BPTR lock, struct DosLibrary *DOSBase)
{
    struct AssignList *a = AllocVec(sizeof(*a), MEMF_CLEAR), **p; struct DosList *d;
    if (!a) { seterr(ERROR_NO_FREE_STORE); return 0; }
    a->al_Lock = lock;
    d = find(DOSBase, name, LDF_ASSIGNS | LDF_WRITE);
    if (d && d->dol_Type != DLT_DIRECTORY) d = 0;
    if (d) { for (p = &d->AS.dol_List; *p; p = &(*p)->al_Next) ; *p = a; }
    UNLOCK(LDF_WRITE);
    if (d) return DOSTRUE;
    FreeVec(a);
    return 0;
}

/* number n of the directories, with its place in the list: 0 for the first */
static BOOL nth(struct DosList *d, LONG n, BPTR *lock, struct AssignList ***at)
{
    struct AssignList **p;
    *at = 0; *lock = d->dol_Lock;
    if (!n) return DOSTRUE;
    for (p = &d->AS.dol_List; *p; p = &(*p)->al_Next) if (!--n) { *at = p; *lock = (*p)->al_Lock; return DOSTRUE; }
    return 0;
}

LONG o_RemAssignList(STRPTR name, BPTR lock, struct DosLibrary *DOSBase)
{
    struct DosList *d; struct AssignList **at, *a; BPTR l, have = 0; LONG n; BOOL there;
    for (n = 0; ; n++) {                                        /* SameLock() asks the file system: not with the list locked */
        d = find(DOSBase, name, LDF_ASSIGNS | LDF_READ); there = d && d->dol_Type == DLT_DIRECTORY && nth(d, n, &have, &at); UNLOCK(LDF_READ);
        if (!there) return 0;
        if (have == lock || (have && lock && SameLock(have, lock) == LOCK_SAME)) break;
    }
    d = find(DOSBase, name, LDF_ASSIGNS | LDF_WRITE); a = 0;
    there = d && d->dol_Type == DLT_DIRECTORY && nth(d, n, &l, &at) && l == have;
    if (there) {
        if (at) { a = *at; *at = a->al_Next; }
        else if ((a = d->AS.dol_List)) { d->AS.dol_List = a->al_Next; d->dol_Lock = a->al_Lock; d->dol_Task = taskof(a->al_Lock); }
        else RemDosEntry(d);
    }
    UNLOCK(LDF_WRITE);
    if (!there) return 0;
    if (!a) FreeDosEntry(d);
    FreeVec(a); if (have) UnLock(have);
    return DOSTRUE;
}

/* ---- who is behind a name ---- */

/* what begins with its length wants to be started like a program in BCPL: the ROM's file system and L:Port-Handler do, although they are not. One from a disk gets
 * 1200 bytes more than it asks for: the functions of our kernel (kernel.c) use more of its stack than 3.1's do */
static BOOL bcpl(struct DeviceNode *v) { ULONG *s = BADDR(v->dn_SegList); return v->dn_GlobalVec != -1 && s[1] && s[1] < 0x10000 && (!TypeOfMem(s) || s[1] <= s[-1] / 4); }
struct Process *o_bcplproc(STRPTR name, LONG pri, BPTR seg, LONG stack, BOOL packet, struct DosLibrary *DOSBase);

/* The port of a device's handler; starts it if it is not there. The entry semaphore keeps others from starting it too */
static __attribute__((noinline)) struct MsgPort *handler(struct DosLibrary *DOSBase, struct DosList *d, STRPTR name)
{
    struct DosInfo *info = BADDR(((struct RootNode *)DOSBase->dl_Root)->rn_Info); struct DeviceNode *v = (struct DeviceNode *)d;
    UBYTE b[260]; UBYTE *s; LONG n, i; struct Process *p = 0; struct MsgPort *port; LONG x[5];
    ObtainSemaphore(&info->di_EntryLock);
    if (!(port = d->dol_Task)) {
        if (!v->dn_SegList && !v->dn_Handler && v->dn_Startup) v->dn_SegList = ((struct RootNode *)DOSBase->dl_Root)->rn_FileHandlerSegment;       /* a disk without a file system of its own gets the ROM's, mounted at the start or later */
        if (!v->dn_SegList && v->dn_Handler && *(s = BADDR(v->dn_Handler))) { n = *s; CopyMem(s + 1, b, n); b[n] = 0; v->dn_SegList = LoadSeg(b); }
        if (v->dn_SegList) {
            struct TagItem t[12]; static const ULONG tags[] = { NP_Seglist, NP_FreeSeglist, NP_Name, NP_StackSize, NP_Priority, NP_Input, NP_Output, NP_CurrentDir, NP_HomeDir, NP_WindowPtr, NP_CopyVars, TAG_DONE };
            for (i = 0; i < 12; i++) { t[i].ti_Tag = tags[i]; t[i].ti_Data = 0; }
            s = BADDR(d->dol_Name); n = *s; CopyMem(s + 1, b, n); b[n] = 0;
            t[0].ti_Data = v->dn_SegList; t[2].ti_Data = (ULONG)b; t[3].ti_Data = v->dn_StackSize < 1000 ? 4096 : v->dn_StackSize; t[4].ti_Data = v->dn_Priority; t[9].ti_Data = -1;
            Forbid();                                           /* the packet is there before the handler runs: 3.1's for RAM: does not wait for it */
            if (!bcpl(v)) p = CreateNewProc(t);
            else if ((p = o_bcplproc(b, v->dn_Priority, v->dn_SegList, ((v->dn_StackSize < 500 ? 500 : v->dn_StackSize) << 2) + (TypeOfMem(BADDR(v->dn_SegList)) ? 1200 : 0), 1, DOSBase))) p->pr_WindowPtr = (APTR)-1;
            if (p) {
                ULONG *l = (ULONG *)b;                          /* the whole name goes to it, as a BSTR */
                l = (ULONG *)(((ULONG)b + 3) & ~3); s = (UBYTE *)l; for (n = 0; name[n] && n < 254; n++) s[n + 1] = name[n]; s[0] = n; s[n + 1] = 0;
                x[0] = MKBADDR(l); x[1] = v->dn_Startup; x[2] = MKBADDR(d); x[3] = x[4] = 0;
                if (o_DoPkt(&p->pr_MsgPort, ACTION_STARTUP, x)) port = d->dol_Task ? d->dol_Task : &p->pr_MsgPort;
            }
            Permit();
        }
    }
    ReleaseSemaphore(&info->di_EntryLock);
    return port;
}

void o_FreeDeviceProc(struct DevProc *p, struct DosLibrary *DOSBase)
{
    if (!p) return;
    if (p->dvp_Flags & DVPF_UNLOCK && p->dvp_Lock) UnLock(p->dvp_Lock);
    freemem(p);
}

/* the next directory of an assign */
static struct DevProc *next(struct DosLibrary *DOSBase, struct DevProc *p)
{
    struct DosList *d = 0; struct AssignList *a = 0; LONG e = IoErr();
    if (p->dvp_Flags & DVPF_ASSIGN) {
        for (d = NextDosEntry(LockDosList(LDF_ALL | LDF_READ), LDF_ASSIGNS); d && d != p->dvp_DevNode; d = NextDosEntry(d, LDF_ASSIGNS)) ;       /* it may be gone */
        if (d && d->dol_Type == DLT_DIRECTORY) {
            a = d->AS.dol_List;
            if (p->dvp_Lock != d->dol_Lock) { while (a && a->al_Lock != p->dvp_Lock) a = a->al_Next; if (a) a = a->al_Next; }
            if (a) { p->dvp_Lock = a->al_Lock; p->dvp_Port = taskof(a->al_Lock); p->dvp_Flags = a->al_Next ? DVPF_ASSIGN : 0; }
        }
        UNLOCK(LDF_READ);
        if (a) { seterr(ERROR_NO_MORE_ENTRIES); return p; }
    }
    o_FreeDeviceProc(p, DOSBase); seterr(e);
    return 0;
}

struct DevProc *o_GetDeviceProc(STRPTR name, struct DevProc *p, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); struct DosList *d = 0; struct FileLock *l; UBYTE b[MAXNAME + 2], *path; LONG n, i, type;
    if (p) return next(DOSBase, p);
    if (!(p = getmem(sizeof(*p)))) { seterr(ERROR_NO_FREE_STORE); return 0; }
    p->dvp_Lock = p->dvp_Flags = 0; p->dvp_DevNode = 0; p->dvp_Port = 0; seterr(ERROR_DEVICE_NOT_MOUNTED);
    for (n = 0; name[n] && name[n] != ':'; n++) ;
    if (!n || !name[n]) {                                       /* the current directory, or the root of its disk */
        if ((l = BADDR(me->pr_CurrentDir))) { p->dvp_Port = l->fl_Task; p->dvp_DevNode = BADDR(l->fl_Volume); if (name[0] != ':' || !name[1]) p->dvp_Lock = me->pr_CurrentDir; }
        else p->dvp_Port = me->pr_FileSystemTask;
        return p;
    }
    if (same(name, "NIL", n)) goto fail;
    for (i = 0; i < n && i < MAXNAME; i++) b[i] = name[i];
    b[i] = 0;
    for (;;) {
        path = 0; type = -1;
        if (same(name, "CONSOLE", n)) { if ((p->dvp_Port = me->pr_ConsoleTask)) return p; }
        else if (same(name, "PROGDIR", n)) { if ((p->dvp_Lock = me->pr_HomeDir)) { p->dvp_Port = taskof(p->dvp_Lock); return p; } }
        else if (n <= MAXNAME) {
            d = find(DOSBase, b, LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
            while (d && d->dol_Type == DLT_VOLUME && !d->dol_Task) if ((d = NextDosEntry(d, LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS))) d = FindDosEntry(d, b, LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS);      /* not in a drive */
            if (d) {
                type = d->dol_Type; p->dvp_DevNode = d; p->dvp_Port = d->dol_Task;
                if (type == DLT_DIRECTORY) { p->dvp_Lock = d->dol_Lock; if (d->AS.dol_List) p->dvp_Flags = DVPF_ASSIGN; }
                if (type == DLT_LATE || type == DLT_NONBINDING) { i = len(d->AS.dol_AssignName) + 1; if ((path = getmem(i))) CopyMem(d->AS.dol_AssignName, path, i); }
            }
            UNLOCK(LDF_READ);
        }
        if (type == DLT_DEVICE && !p->dvp_Port) {
            if (!((struct DeviceNode *)d)->dn_SegList && !((struct DeviceNode *)d)->dn_Handler && !((struct DeviceNode *)d)->dn_Startup) type = -1;
            else if (!(p->dvp_Port = handler(DOSBase, d, name))) goto fail;
        }
        if (type == DLT_DEVICE || type == DLT_DIRECTORY || type == DLT_VOLUME) return p;
        if (type >= 0) {                                        /* one with a path */
            if (!path) { seterr(ERROR_NO_FREE_STORE); goto fail; }
            if (stacklow() + 1000 > (UBYTE *)&type) { seterr(ERROR_TOO_MANY_LEVELS); i = 0; }       /* one that leads to itself */
            else i = Lock(path, SHARED_LOCK);
            n = IoErr(); freemem(path); seterr(n);
            if (!i) goto fail;
            if (type == DLT_NONBINDING) { p->dvp_Lock = i; p->dvp_Port = taskof(i); p->dvp_Flags = DVPF_UNLOCK; return p; }
            if (!assign(DOSBase, b, DLT_DIRECTORY, i, 0, DLT_LATE)) UnLock(i);  /* someone else was faster */
            for (n = 0; name[n] != ':'; n++) ;
            continue;
        }
        if (o_ErrorReport(ERROR_DEVICE_NOT_MOUNTED, REPORT_INSERT, (ULONG)b, 0, DOSBase)) goto fail;
        seterr(ERROR_DEVICE_NOT_MOUNTED);
    }
fail:
    freemem(p);
    return 0;
}

/* the old way. An assign with a path has a lock that nobody would free, so: no */
struct MsgPort *o_DeviceProc(STRPTR name, struct DosLibrary *DOSBase)
{
    struct DevProc *p = o_GetDeviceProc(name, 0, DOSBase); struct MsgPort *port; BPTR l;
    if (!p) return 0;
    port = p->dvp_Port; l = p->dvp_Lock;
    if (p->dvp_Flags & DVPF_UNLOCK) { port = 0; l = ERROR_DEVICE_NOT_MOUNTED; }
    o_FreeDeviceProc(p, DOSBase); seterr(l);
    return port;
}

/* ---- the requesters ---- */

static UBYTE *put(UBYTE *to, UBYTE *end, const UBYTE *s) { if (s) while (*s && to < end) *to++ = *s++; *to = 0; return to; }
static void bname(UBYTE *to, struct DosList *d) { UBYTE *s = d ? BADDR(d->dol_Name) : 0; LONG n = 0, k = s ? *s++ : 0; while (n < k && n < 63) to[n++] = *s++; to[n] = 0; }

static UBYTE *textf(UBYTE *to, const char *f, ULONG *a) { static const UWORD store[] = { 0x16c0, 0x4e75 }; RawDoFmt(f ? (STRPTR)f : (STRPTR)"", a, (void (*)())store, to); return to + len(to); }      /* move.b d0,(a3)+; rts */

/* the texts by their numbers, first line and last line; 0: the place where the disk belongs */
static const struct { WORD code; BYTE first, second; } texts[] = { { ERROR_DISK_NOT_VALIDATED, -100, -101 }, { ERROR_DISK_WRITE_PROTECTED, -100, -102 }, { ERROR_DEVICE_NOT_MOUNTED, -105, 0 }, { ERROR_DISK_FULL, -100, -103 }, { ERROR_NOT_A_DOS_DISK, -107, 0 },
    { ERROR_NO_DISK, -108, 0 }, { ABORT_BUSY, -110, 0 }, { ABORT_DISK_ERROR, -100, -109 } };

LONG o_ErrorReport(LONG code, LONG type, ULONG arg, struct MsgPort *port, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); struct DosList *vol = 0, *d; LONG i, drive, unit = -1, r; UBYTE *v, *b, *p, *end; struct MsgPort *flush; LONG none[5];
    for (i = 0; texts[i].code != code; i++) if (i == sizeof(texts) / sizeof(*texts) - 1) return DOSTRUE;
    if (me->pr_Task.tc_Node.ln_Type != NT_PROCESS || (type == REPORT_INSERT && !arg)) return DOSTRUE;
    drive = code == ERROR_NOT_A_DOS_DISK || code == ERROR_NO_DISK || code == ABORT_BUSY;        /* it is about a drive, whatever is in it now */
    switch (type) {
        case REPORT_STREAM: port = arg ? ((struct FileHandle *)BADDR(arg))->fh_Type : 0; break;
        case REPORT_LOCK: if (arg) { struct FileLock *l = BADDR(arg); vol = BADDR(l->fl_Volume); port = l->fl_Task; if (drive) { port = vol ? vol->dol_Task : 0; vol = 0; } } break;
        case REPORT_VOLUME: vol = BADDR(arg); port = vol ? vol->dol_Task : 0; break;
        default: port = 0;
    }
    flush = type == REPORT_VOLUME ? 0 : port;
    for (i = 0; i < 5; i++) none[i] = 0;
    if (port && !vol) { vol = BADDR(o_DoPkt(port, ACTION_CURRENT_VOLUME, none)); unit = IoErr(); }
    if (code != ABORT_BUSY && code != ABORT_DISK_ERROR && (flush || (flush = me->pr_FileSystemTask))) o_DoPkt(flush, ACTION_FLUSH, none);
    r = DOSTRUE;
    /* the texts not on the stack: intuition needs 2 KB of it for the requester, and many programs have 4 in all (tests/reqstack.c) */
    if (me->pr_WindowPtr != (APTR)-1 && (v = getmem(64 + 260))) {
        struct Library *IntuitionBase = OpenLibrary("intuition.library", 0); struct EasyStruct es; ULONG id = type == REPORT_VOLUME ? 0 : IDCMP_DISKINSERTED; ULONG a[2]; const char *how, *line[3]; WORD t, n;
        if (type == REPORT_INSERT) { for (i = 0; i < MAXNAME && ((UBYTE *)arg)[i] && ((UBYTE *)arg)[i] != ':'; i++) v[i] = ((UBYTE *)arg)[i]; v[i] = 0; }
        else bname(v, vol);
        b = v + 64; end = b + 259;
        for (i = 0; texts[i].code != code; i++) ;
        /* the lines one by one, as 3.1 hands them on: AssignWedge looks for the name of the volume among them (tests/errform.c) */
        t = texts[i].first; n = 0; line[n++] = systext(t == -105 && type == REPORT_INSERT ? -104 : t, DOSBase);
        if (type == REPORT_INSERT || vol) line[n++] = (const char *)v;
        if (texts[i].second) line[n++] = systext(texts[i].second, DOSBase);
        else {
            how = code == ABORT_BUSY ? "!!!" : ""; d = 0; p = b + 64;
            if (port && (drive || type == REPORT_STREAM)) { for (d = NextDosEntry(LockDosList(LDF_DEVICES | LDF_READ), LDF_DEVICES); d && d->dol_Task != port; d = NextDosEntry(d, LDF_DEVICES)) ; if (d) bname(b, d); UnLockDosList(LDF_DEVICES | LDF_READ); }
            if (d) { a[0] = (ULONG)b; a[1] = (ULONG)how; textf(p, systext(-112, DOSBase), a); }
            else if (port && unit >= 0 && (drive || type == REPORT_STREAM)) { a[0] = unit; a[1] = (ULONG)how; textf(p, systext(-111, DOSBase), a); }
            else put(put(p, end, systext(-106, DOSBase)), end, how);
            line[n++] = (const char *)p;
        }
        es.es_StructSize = sizeof(es); es.es_Flags = 0; es.es_Title = 0; es.es_TextFormat = n == 3 ? "%s\n%s\n%s" : "%s\n%s"; es.es_GadgetFormat = (UBYTE *)systext(-126, DOSBase); if (!es.es_GadgetFormat) es.es_GadgetFormat = "Retry|Cancel";
        if (IntuitionBase) { if (EasyRequestArgs(me->pr_WindowPtr, &es, &id, line)) r = 0; CloseLibrary(IntuitionBase); }          /* -1: a disk was put in */
        freemem(v);
    }
    seterr(code);
    return r;
}
