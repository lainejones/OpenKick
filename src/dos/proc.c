/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: names in a Shell, objects, the resident list, the list of devices, volumes and assigns, packets, time. The calls that only read or change
 * a field of the process are in glue.S. Written from the autodocs and from what 3.1's library answers (tests/dossys.c), see docs/dos.md */
#include "dos.h"
#include <dos/dostags.h>
#include <dos/filehandler.h>
#include <devices/timer.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define SysBase (*(struct ExecBase **)4)

static struct Process *self(void) { return (struct Process *)SysBase->ThisTask; }

/* ---- names ---- */

static LONG nameout(BSTR from, UBYTE *buf, LONG size)
{
    UBYTE *b = BADDR(from); LONG n = b ? *b : 0, i;
    if (size <= 0) { seterr(ERROR_LINE_TOO_LONG); return DOSTRUE; }
    seterr(n < size - 1 ? 0 : ERROR_LINE_TOO_LONG);         /* 3.1 wants one byte more than it needs */
    if (n > size - 1) n = size - 1;
    for (i = 0; i < n; i++) buf[i] = b[i + 1];
    buf[n] = 0;
    return DOSTRUE;
}

static LONG namein(BSTR to, UBYTE *s, LONG most)
{
    UBYTE *b = BADDR(to); LONG n;
    for (n = 0; n < most && s[n]; n++) b[n + 1] = s[n];
    b[0] = n; b[n + 1] = 0;
    return DOSTRUE;
}

/* the sizes of the buffers that 3.1's Shells have */
#define DIRNAME 80
#define PROGNAME 104
#define FILENAME 40
#define PROMPT 60

LONG o_SetName(UBYTE *s, LONG which)
{
    struct CommandLineInterface *c = BADDR(self()->pr_CLI);
    if (!c) return 0;
    return which == 0 ? namein(c->cli_SetName, s, DIRNAME - 2) : which == 1 ? namein(c->cli_CommandName, s, PROGNAME - 2) : namein(c->cli_Prompt, s, PROMPT - 2);
}

LONG o_GetName(UBYTE *buf, LONG size, LONG which, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); struct CommandLineInterface *c = BADDR(me->pr_CLI);
    if (!c) { if (!which) return NameFromLock(me->pr_CurrentDir, buf, size) ? DOSTRUE : 0; if (size > 0) *buf = 0; seterr(ERROR_OBJECT_WRONG_TYPE); return 0; }
    return nameout(which == 0 ? c->cli_SetName : which == 1 ? c->cli_CommandName : c->cli_Prompt, buf, size);
}

/* ---- Shells by number ---- */

static struct MsgPort **slot(LONG n, struct DosLibrary *dos)     /* the place of number n */
{
    struct CliProcList *c;
    for (c = (struct CliProcList *)dos->dl_Root->rn_CliList.mlh_Head; c->cpl_Node.mln_Succ; c = (struct CliProcList *)c->cpl_Node.mln_Succ)
        if (n >= c->cpl_First && n < c->cpl_First + (LONG)c->cpl_Array[0]) return c->cpl_Array + (n - c->cpl_First + 1);
    return 0;
}

struct Process *o_FindCliProc(LONG n, struct DosLibrary *dos)
{
    struct MsgPort **p, *m = 0;
    Forbid(); if (n > 0 && (p = slot(n, dos))) m = *p; Permit();
    return m ? (struct Process *)((UBYTE *)m - sizeof(struct Task)) : 0;
}

/* one more than the highest number in use, as in 3.1 */
LONG o_MaxCli(struct DosLibrary *dos)
{
    struct CliProcList *c; LONG i, most = 0;
    Forbid();
    for (c = (struct CliProcList *)dos->dl_Root->rn_CliList.mlh_Head; c->cpl_Node.mln_Succ; c = (struct CliProcList *)c->cpl_Node.mln_Succ)
        for (i = (LONG)c->cpl_Array[0]; i > 0; i--) if (c->cpl_Array[i]) { if (c->cpl_First + i - 1 > most) most = c->cpl_First + i - 1; break; }
    Permit();
    return most + 1;
}

/* ---- objects ---- */

static APTR clear(ULONG size) { return AllocVec(size, MEMF_CLEAR | MEMF_PUBLIC); }

void o_FreeDosObject(LONG type, APTR p)
{
    struct CommandLineInterface *c = p;
    if (!p || type < DOS_FILEHANDLE || type > DOS_RDARGS) return;
    if (type == DOS_STDPKT) p = (struct Message *)p - 1;
    if (type == DOS_CLI) { FreeVec(BADDR(c->cli_SetName)); FreeVec(BADDR(c->cli_CommandName)); FreeVec(BADDR(c->cli_CommandFile)); FreeVec(BADDR(c->cli_Prompt)); }
    FreeVec(p);
}

static BSTR text(ULONG size) { return MKBADDR(clear(size)); }

APTR o_AllocDosObject(LONG type, struct TagItem *tags, struct DosLibrary *dos)
{
    static const UWORD size[] = { 52, sizeof(struct ExAllControl), sizeof(struct FileInfoBlock), sizeof(struct StandardPacket), sizeof(struct CommandLineInterface), sizeof(struct RDArgs) };
    APTR p;
    if (type < DOS_FILEHANDLE || type > DOS_RDARGS) return 0;
    if (!(p = clear(size[type]))) goto full;
    if (type == DOS_FILEHANDLE) newhandle(p, dos);
    else if (type == DOS_STDPKT) {                              /* the caller gets the packet, the message is in front of it */
        struct StandardPacket *s = p;
        s->sp_Msg.mn_Node.ln_Name = (char *)&s->sp_Pkt; s->sp_Msg.mn_Length = sizeof(*s); s->sp_Pkt.dp_Link = &s->sp_Msg; return &s->sp_Pkt;
    } else if (type == DOS_CLI) {
        struct CommandLineInterface *c = p; ULONG n[4]; struct TagItem *t;
        n[0] = DIRNAME; n[1] = PROGNAME; n[2] = FILENAME; n[3] = PROMPT;
        for (t = tags; t && t->ti_Tag != TAG_DONE; t++) {
            if (t->ti_Tag == TAG_MORE) { if (!(t = (struct TagItem *)t->ti_Data)) break; t--; }
            else if (t->ti_Tag == TAG_SKIP) t += t->ti_Data;
            else if (t->ti_Tag >= ADO_DirLen && t->ti_Tag <= ADO_PromptLen) n[t->ti_Tag - ADO_DirLen] = t->ti_Data;
        }
        c->cli_FailLevel = 10; c->cli_Background = DOSTRUE;
        c->cli_SetName = text(n[0]); c->cli_CommandName = text(n[1]); c->cli_CommandFile = text(n[2]); c->cli_Prompt = text(n[3]);
        if (!c->cli_SetName || !c->cli_CommandName || !c->cli_CommandFile || !c->cli_Prompt) { o_FreeDosObject(type, p); goto full; }
    }
    return p;
full:
    seterr(ERROR_NO_FREE_STORE); return 0;
}

/* ---- the resident list ---- */

static BOOL sameb(UBYTE *b, UBYTE *s)                           /* a BSTR and a text, capitals or not */
{
    LONG n = *b++;
    for (; n > 0; n--) { UBYTE x = *b++, y = *s++; if (x != y && (!y || up(x) != up(y))) return 0; }
    return !*s;
}
static void putb(UBYTE *b, UBYTE *s, LONG n) { *b++ = n; for (; n > 0; n--) *b++ = *s++; *b = 0; }
static LONG len255(UBYTE *s) { LONG n = len(s); return n > 255 ? 255 : n; }

/* di_NetHand, whatever the header says about di_ResList */
static BPTR *segs(struct DosLibrary *dos) { return (BPTR *)&((struct DosInfo *)BADDR(dos->dl_Root->rn_Info))->di_NetHand; }

LONG o_AddSegment(STRPTR name, BPTR seg, LONG uc, struct DosLibrary *dos)
{
    LONG n = len255(name); struct Segment *s = clear(3 * 4 + n + 2); BPTR *head = segs(dos);
    if (!s) { seterr(ERROR_NO_FREE_STORE); return 0; }
    s->seg_UC = uc; s->seg_Seg = seg; putb(s->seg_Name, name, n);
    Forbid(); s->seg_Next = *head; *head = MKBADDR(s); Permit();
    return DOSTRUE;
}

struct Segment *o_FindSegment(STRPTR name, struct Segment *from, LONG system, struct DosLibrary *dos)
{
    struct Segment *s = BADDR(from ? from->seg_Next : *segs(dos));
    for (; s; s = BADDR(s->seg_Next)) if ((system ? s->seg_UC < 0 : s->seg_UC > 0) && sameb(s->seg_Name, name)) return s;
    seterr(ERROR_OBJECT_NOT_FOUND);
    return 0;
}

LONG o_RemSegment(struct Segment *seg, struct DosLibrary *DOSBase)
{
    BPTR *p; LONG y = 0;
    Forbid();
    if (seg->seg_UC == 0 || seg->seg_UC == 1) for (p = segs(DOSBase); *p; p = &((struct Segment *)BADDR(*p))->seg_Next) if (BADDR(*p) == seg) { *p = seg->seg_Next; y = DOSTRUE; break; }
    Permit();
    if (y) { UnLoadSeg(seg->seg_Seg); FreeVec(seg); }
    seterr(ERROR_OBJECT_IN_USE);                                /* 3.1 sets it in any case */
    return y;
}

/* ---- devices, volumes, assigns ---- */

/* what LockDosList() gives is no entry: the place where the list starts, which looks like an entry's dol_Next */
static struct DosInfo *info(struct DosLibrary *dos) { return BADDR(dos->dl_Root->rn_Info); }
static struct DosList *start(struct DosLibrary *dos) { return (struct DosList *)&info(dos)->di_DevInfo; }

struct DosList *o_LockDosList(ULONG f, struct DosLibrary *dos)
{
    struct DosInfo *d = info(dos); struct SignalSemaphore *s[3]; LONG i;
    if (!(f & (LDF_READ | LDF_WRITE))) return 0;
    s[0] = f & LDF_ENTRY ? &d->di_EntryLock : 0; s[1] = f & LDF_DELETE ? &d->di_DeleteLock : 0; s[2] = f & LDF_ALL ? &d->di_DevLock : 0;
    for (i = 0; i < 3; i++) if (s[i]) { if (f & LDF_WRITE) ObtainSemaphore(s[i]); else ObtainSemaphoreShared(s[i]); }
    Forbid();                                                   /* for the programs that walk the list the old way */
    return start(dos);
}

struct DosList *o_AttemptLockDosList(ULONG f, struct DosLibrary *dos)
{
    struct DosInfo *d = info(dos); struct SignalSemaphore *s[3]; LONG i;
    if (!(f & (LDF_READ | LDF_WRITE))) return 0;
    s[0] = f & LDF_ENTRY ? &d->di_EntryLock : 0; s[1] = f & LDF_DELETE ? &d->di_DeleteLock : 0; s[2] = f & LDF_ALL ? &d->di_DevLock : 0;
    for (i = 0; i < 3; i++) if (s[i] && !AttemptSemaphore(s[i])) {
        while (--i >= 0) if (s[i]) ReleaseSemaphore(s[i]);      /* 3.1 forgets these */
        return 0;
    }
    Forbid();
    return start(dos);
}

void o_UnLockDosList(ULONG f, struct DosLibrary *dos)
{
    struct DosInfo *d = info(dos);
    if (!(f & (LDF_READ | LDF_WRITE))) return;
    if (f & LDF_ALL) ReleaseSemaphore(&d->di_DevLock);
    if (f & LDF_DELETE) ReleaseSemaphore(&d->di_DeleteLock);
    if (f & LDF_ENTRY) ReleaseSemaphore(&d->di_EntryLock);
    Permit();
}

static BOOL kind(LONG type, ULONG f) { return type == DLT_DEVICE ? f & LDF_DEVICES : type == DLT_VOLUME ? f & LDF_VOLUMES : type == DLT_DIRECTORY || type == DLT_LATE || type == DLT_NONBINDING ? f & LDF_ASSIGNS : 0; }

struct DosList *o_NextDosEntry(struct DosList *d, ULONG f) { while ((d = BADDR(d->dol_Next)) && !kind(d->dol_Type, f)) ; return d; }

struct DosList *o_FindDosEntry(struct DosList *d, STRPTR name, ULONG f, struct DosLibrary *dos)
{
    if (d == start(dos)) d = BADDR(d->dol_Next);
    for (; d; d = BADDR(d->dol_Next)) if (kind(d->dol_Type, f) && sameb(BADDR(d->dol_Name), name)) return d;
    return 0;
}

struct DosList *o_MakeDosEntry(STRPTR name, LONG type)
{
    LONG n = len255(name); struct DosList *d = clear(sizeof(*d)); UBYTE *b = clear(n + 2);
    if (!d || !b) { FreeVec(d); FreeVec(b); seterr(ERROR_NO_FREE_STORE); return 0; }
    putb(b, name, n); d->dol_Type = type; d->dol_Name = MKBADDR(b);
    return d;
}

void o_FreeDosEntry(struct DosList *d) { if (d) { FreeVec(BADDR(d->dol_Name)); FreeVec(d); } }

/* a volume may have any name, but not twice with the same date; the others only a free one */
LONG o_AddDosEntry(struct DosList *n, struct DosLibrary *dos)
{
    struct DosList *d; LONG y = DOSTRUE; UBYTE *b = BADDR(n->dol_Name), *c; LONG i;
    o_LockDosList(LDF_ALL | LDF_WRITE, dos);
    for (d = BADDR(start(dos)->dol_Next); d && y; d = BADDR(d->dol_Next)) {
        c = BADDR(d->dol_Name); if (*c != *b) continue;
        for (i = *b; i > 0 && up(b[i]) == up(c[i]); i--) ;
        if (i > 0) continue;
        if (n->dol_Type == DLT_VOLUME && (d->dol_Type != DLT_VOLUME || o_CompareDates(&d->dol_misc.dol_volume.dol_VolumeDate, &n->dol_misc.dol_volume.dol_VolumeDate))) continue;
        y = 0;
    }
    if (y) { n->dol_Next = start(dos)->dol_Next; start(dos)->dol_Next = MKBADDR(n); }
    o_UnLockDosList(LDF_ALL | LDF_WRITE, dos);
    if (!y) seterr(ERROR_OBJECT_EXISTS);
    return y;
}

LONG o_RemDosEntry(struct DosList *x, struct DosLibrary *dos)
{
    struct DosList *d; LONG y = 0;
    Forbid();
    for (d = start(dos); d; d = BADDR(d->dol_Next)) if (d->dol_Next && BADDR(d->dol_Next) == x) { d->dol_Next = x->dol_Next; x->dol_Next = 0; y = DOSTRUE; break; }
    Permit();
    return y;
}

/* ---- packets ---- */

void o_SendPkt(struct DosPacket *p, struct MsgPort *to, struct MsgPort *back)
{
    p->dp_Port = back; p->dp_Link->mn_ReplyPort = back; PutMsg(to, p->dp_Link);
}

static struct Message *nextmsg(struct Process *me)
{
    struct Message *m;
    if (me->pr_PktWait) return ((struct Message *(*)(void))me->pr_PktWait)();
    while (!(m = GetMsg(&me->pr_MsgPort))) WaitPort(&me->pr_MsgPort);
    return m;
}
struct DosPacket *o_WaitPkt(void) { return (struct DosPacket *)nextmsg(self())->mn_Node.ln_Name; }

void o_ReplyPkt(struct DosPacket *p, LONG r1, LONG r2)
{
    struct MsgPort *to = p->dp_Port;
    p->dp_Res1 = r1; p->dp_Res2 = r2; p->dp_Port = &self()->pr_MsgPort; PutMsg(to, p->dp_Link);
}

static void newport(struct MsgPort *m, LONG sig)
{
    struct List *l = &m->mp_MsgList;
    m->mp_Node.ln_Type = NT_MSGPORT; m->mp_Node.ln_Pri = 0; m->mp_Node.ln_Name = 0; m->mp_Flags = PA_SIGNAL; m->mp_SigBit = sig; m->mp_SigTask = SysBase->ThisTask;
    l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (struct Node *)&l->lh_Head;
}

/* arg: five arguments in a row */
LONG o_DoPkt(struct MsgPort *to, LONG type, LONG *arg)
{
    ULONG room[sizeof(struct StandardPacket) / 4 + 1]; struct StandardPacket *s = (struct StandardPacket *)(((ULONG)room + 3) & ~3);       /* a BCPL handler gets it as a BPTR */
    struct Process *me = self(); struct MsgPort own; struct Message *m; struct Node *aside = 0, **last = &aside; LONG i, *a = &s->sp_Pkt.dp_Arg1;
    s->sp_Msg.mn_Node.ln_Name = (char *)&s->sp_Pkt; s->sp_Msg.mn_Node.ln_Pri = 0; s->sp_Msg.mn_Length = sizeof(*s); s->sp_Pkt.dp_Link = &s->sp_Msg;
    s->sp_Pkt.dp_Type = type; s->sp_Pkt.dp_Res1 = s->sp_Pkt.dp_Res2 = 0;
    for (i = 0; i < 5; i++) a[i] = arg[i];
    a[5] = a[6] = 0;
    if (me->pr_Task.tc_Node.ln_Type != NT_PROCESS) {            /* a task has no port, 3.1 waits here for ever */
        newport(&own, SIGB_SINGLE); SetSignal(0, SIGF_SINGLE);
        o_SendPkt(&s->sp_Pkt, to, &own);
        while (!GetMsg(&own)) Wait(SIGF_SINGLE);
        return s->sp_Pkt.dp_Res1;
    }
    o_SendPkt(&s->sp_Pkt, to, &me->pr_MsgPort);
    while ((m = nextmsg(me)) != &s->sp_Msg) { m->mn_Node.ln_Succ = 0; *last = &m->mn_Node; last = &m->mn_Node.ln_Succ; }   /* somebody else's: 3.1 stops the machine */
    if (aside) {                                                /* back they go, in the order they came, in front of later ones */
        struct Node *n, *at = 0;
        Forbid();
        while ((n = aside)) { aside = n->ln_Succ; Insert(&me->pr_MsgPort.mp_MsgList, n, at); at = n; }
        Permit();
        SetSignal(1L << me->pr_MsgPort.mp_SigBit, 1L << me->pr_MsgPort.mp_SigBit);
    }
    me->pr_Result2 = s->sp_Pkt.dp_Res2;
    return s->sp_Pkt.dp_Res1;
}

/* ---- time ---- */

struct DateStamp *o_DateStamp(struct DateStamp *d, struct DosLibrary *dos)
{
    struct timeval t; ULONG v; struct DateStamp *r = &dos->dl_Root->rn_Time;
    register struct Device *base __asm("a6") = dos->dl_TimeReq->tr_node.io_Device; register struct timeval *a0 __asm("a0") = &t;
    __asm volatile("jsr a6@(-66:W)" : : "r"(base), "r"(a0) : "d0", "d1", "a1", "cc", "memory");       /* GetSysTime() */
    v = t.tv_secs; d->ds_Tick = udiv(&v, 60) * 50; d->ds_Minute = udiv(&v, 1440); d->ds_Days = v;
    v = t.tv_micro; udiv(&v, 20000); d->ds_Tick += v;
    Forbid(); *r = *d; Permit();
    return d;
}

void o_Delay(ULONG ticks, struct DosLibrary *dos)
{
    struct timerequest t; struct MsgPort p;
    if (!ticks) return;
    newport(&p, SIGB_SINGLE);
    t.tr_node.io_Message.mn_Node.ln_Type = NT_MESSAGE; t.tr_node.io_Message.mn_Node.ln_Pri = 0; t.tr_node.io_Message.mn_Node.ln_Name = 0;
    t.tr_node.io_Message.mn_ReplyPort = &p; t.tr_node.io_Message.mn_Length = sizeof(t);
    t.tr_node.io_Device = dos->dl_TimeReq->tr_node.io_Device; t.tr_node.io_Unit = dos->dl_TimeReq->tr_node.io_Unit;
    t.tr_node.io_Command = TR_ADDREQUEST; t.tr_node.io_Flags = 0;
    t.tr_time.tv_micro = udiv(&ticks, 50) * 20000L; t.tr_time.tv_secs = ticks;
    SetSignal(0, SIGF_SINGLE); SendIO((struct IORequest *)&t);
    while (!GetMsg(&p)) Wait(SIGF_SINGLE);
}
