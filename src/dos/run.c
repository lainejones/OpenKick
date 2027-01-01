/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: processes, commands and Shells: how they start and how they end. Written from the autodocs, from "Writing a UserShell" (Amiga Mail II-65) and
 * from what 3.1's library answers (tests/dosproc.c), see docs/dos.md */
#include "dos.h"
#include <dos/dostags.h>
#include <dos/var.h>
#include <exec/alerts.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#define SysBase (*(struct ExecBase **)4)

/* glue.S */
extern const ULONG kernelseg[];                 /* stands for the kernel of BCPL, see kernel.c */
extern const ULONG noseg[];                     /* a part of a program without anything in it: 3.1 has its own two there, some look at them */
extern void bcplkid(void), kidstart(void), kidend(void), trapcode(void);
void callexit(APTR code, LONG rc, LONG data);
LONG runon(ULONG *code, UBYTE *lower, ULONG size, UBYTE *args, LONG n, struct DosLibrary *dos);

struct handle { struct FileHandle h; LONG size; BPTR mem; };    /* as in buffer.c */
#define WRITING(f) ((f)->h.fh_Func3 == bufset.writing)
#define HASBUF(f) ((f)->h.fh_Buf && (f)->h.fh_Func1 == bufset.func1)
#define MINE 0x80

static void newlist(struct List *l) { l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (struct Node *)&l->lh_Head; }
static struct Process *self(void) { return (struct Process *)SysBase->ThisTask; }

/* ---- the arguments of a command, also to be read from its Input() ---- */

struct saved { struct handle *f; struct handle was; LONG some; UBYTE text[4]; };

static struct saved *pushargs(BPTR in, const UBYTE *args, LONG n, struct DosLibrary *DOSBase)
{
    struct handle *f = BADDR(in); struct saved *s; ULONG t;
    if (!f || n < 0 || !(s = getmem(sizeof(*s) + n))) return 0;
    if (WRITING(f)) Flush(in);
    s->f = f; s->was = *f; s->some = n != 0; CopyMem((APTR)args, s->text, n);
    t = (ULONG)s->text; f->h.fh_Buf = MKBADDR(t); f->h.fh_Pos = 0; f->h.fh_End = n; f->h.fh_Func1 = 0; f->h.fh_Func3 = bufset.reading;     /* not one to be read into: buffer.c gets another when it is empty */
    f->mem = 0; f->h.fh_Link = (struct Message *)((ULONG)f->h.fh_Link & ~MINE);
    return s;
}

/* The command has read on behind its arguments: what it did not take goes back to the file, or stays in the new buffer when nothing else is waiting. 3.1 loses it.
 * From a window it was the rest of the line for the command: that one is lost here too. An end of the file that the command met is not one for the Shell */
static void popargs(struct saved *s, struct DosLibrary *DOSBase)
{
    struct handle *f = s->f; BOOL over = !f->h.fh_End && s->some;         /* EndCLI sets fh_End to 0: that is how the Shell sees that it has to go. So it stays */
    if (HASBUF(f)) {
        LONG left = s->was.h.fh_End - s->was.h.fh_Pos; BOOL waiting = s->was.h.fh_Buf && s->was.h.fh_Func3 != bufset.writing && !(s->was.h.fh_Pos & 0x80000000) && left > 0;
        if (!waiting) {
            if (s->was.h.fh_Buf && s->was.h.fh_Func1 == bufset.func1 && !((ULONG)s->was.h.fh_Link & MINE)) freemem(BADDR(s->was.mem));
            if (!WRITING(f) && (f->h.fh_Port || f->h.fh_Pos & 0x80000000)) f->h.fh_Pos = f->h.fh_End = -1;
            if (over) f->h.fh_End = 0;
            freemem(s); return;
        }
        if (WRITING(f)) Flush(MKBADDR(f));
        else if (!f->h.fh_Port && f->h.fh_Pos >= 0 && f->h.fh_End > f->h.fh_Pos) o_SeekFile(&f->h, f->h.fh_Pos - f->h.fh_End, OFFSET_CURRENT, DOSBase);
        if (!((ULONG)f->h.fh_Link & MINE)) freemem(BADDR(f->mem));
    }
    f->h.fh_Buf = s->was.h.fh_Buf; f->h.fh_Pos = s->was.h.fh_Pos; f->h.fh_End = s->was.h.fh_End; f->h.fh_Func1 = s->was.h.fh_Func1; f->h.fh_Func3 = s->was.h.fh_Func3;     /* the rest is as the command left it */
    f->mem = s->was.mem; f->size = s->was.size; f->h.fh_Link = (struct Message *)((ULONG)f->h.fh_Link & ~MINE | (ULONG)s->was.h.fh_Link & MINE);
    if (over) f->h.fh_End = 0;
    freemem(s);
}

/* ---- commands ---- */

/* What the command hangs on tc_MemEntry is freed at its end, as if it had been a process of its own; it does not see what hangs there already */
static void movelist(struct List *to, struct List *from)
{
    newlist(to);
    if (from->lh_Head->ln_Succ) { to->lh_Head = from->lh_Head; to->lh_TailPred = from->lh_TailPred; to->lh_Head->ln_Pred = (struct Node *)&to->lh_Head; to->lh_TailPred->ln_Succ = (struct Node *)&to->lh_Tail; }
    newlist(from);
}

#define BELOW 8         /* not used: the start code of Aztec C writes a mark 4 bytes below its stack, here and in 3.1. That may be the end of the program's own code */
LONG o_RunCommand(BPTR seg, LONG stack, UBYTE *args, LONG n, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); UBYTE *mem, *oldargs = me->pr_Arguments; APTR oldret = me->pr_ReturnAddr; struct saved *s; struct List keep, *list = &me->pr_Task.tc_MemEntry; struct Node *n1; LONG rc, e;
    stack = (stack + 3) & ~3;
    if (!seg) { seterr(ERROR_REQUIRED_ARG_MISSING); return -1; }
    if (stack < 400 || !(mem = AllocMem(stack + BELOW, MEMF_PUBLIC))) { seterr(ERROR_NO_FREE_STORE); return -1; }
    s = pushargs(me->pr_CIS, args, n, DOSBase);
    me->pr_Arguments = args; movelist(&keep, list);
    rc = runon((ULONG *)BADDR(seg) + 1, mem + BELOW, stack, args, n, DOSBase);
    me->pr_Arguments = oldargs; me->pr_ReturnAddr = oldret;
    e = me->pr_Result2;
    while ((n1 = RemHead(list))) FreeEntry((struct MemList *)n1);
    movelist(list, &keep);
    if (s) popargs(s, DOSBase);
    FreeMem(mem, stack + BELOW); seterr(e);
    return rc;
}

/* ---- processes ---- */

/* what lies behind struct Process: the segments, a segment for a start that has none, the name */
enum { HOWMANY, SYS1, SYS2, SEG, SHELLSEG, ENTRY, ARGS, OWN, STUB };      /* pr_SegList: how many, 3.1's two of its own, the program; the rest is ours */
#define LONGS (STUB + 4)

static struct MsgPort **number(struct DosLibrary *dos, struct Process *p)      /* the first free one; Forbid() */
{
    struct CliProcList *c, *last = 0; LONG i, n;
    for (c = (struct CliProcList *)dos->dl_Root->rn_CliList.mlh_Head; c->cpl_Node.mln_Succ; c = (struct CliProcList *)c->cpl_Node.mln_Succ) {
        for (n = (LONG)c->cpl_Array[0], i = 1; i <= n; i++) if (!c->cpl_Array[i]) goto found;
        last = c;
    }
    n = 20;
    if (!(c = AllocVec(sizeof(*c) + (n + 1) * 4 + 4, MEMF_PUBLIC | MEMF_CLEAR))) return 0;
    c->cpl_Array = (struct MsgPort **)(((ULONG)(c + 1) + 3) & ~3); c->cpl_Array[0] = (struct MsgPort *)n; c->cpl_First = last ? last->cpl_First + (LONG)last->cpl_Array[0] : 1;
    AddTail((struct List *)&dos->dl_Root->rn_CliList, (struct Node *)c);
    i = 1;
found:
    p->pr_TaskNum = c->cpl_First + i - 1;
    c->cpl_Array[i] = &p->pr_MsgPort;
    return c->cpl_Array + i;
}

static void unnumber(struct DosLibrary *dos, struct Process *p)
{
    struct CliProcList *c; LONG i;
    Forbid();
    for (c = (struct CliProcList *)dos->dl_Root->rn_CliList.mlh_Head; c->cpl_Node.mln_Succ; c = (struct CliProcList *)c->cpl_Node.mln_Succ)
        if ((i = p->pr_TaskNum - c->cpl_First + 1) > 0 && i <= (LONG)c->cpl_Array[0] && c->cpl_Array[i] == &p->pr_MsgPort) c->cpl_Array[i] = 0;
    Permit();
}

static void freepath(BPTR b, struct DosLibrary *DOSBase) { while (b) { BPTR *q = BADDR(b); b = q[0]; UnLock(q[1]); FreeVec(q); } }

static BOOL copypath(BPTR from, BPTR *to, struct DosLibrary *DOSBase)
{
    for (*to = 0; from; from = ((BPTR *)BADDR(from))[0]) {
        BPTR l = ((BPTR *)BADDR(from))[1], *q;
        if (l && !(l = DupLock(l))) continue;                   /* its disk is gone */
        if (!(q = AllocVec(8, MEMF_PUBLIC))) { UnLock(l); return 0; }
        q[0] = 0; q[1] = l; *to = MKBADDR(q); to = &q[0];
    }
    return 1;
}

static void freevars(struct MinList *l)
{
    struct LocalVar *v, *next;
    for (v = (struct LocalVar *)l->mlh_Head; (next = (struct LocalVar *)v->lv_Node.ln_Succ); v = next) { if (v->lv_Value) FreeMem(v->lv_Value, v->lv_Len); FreeVec(v); }
    newlist((struct List *)l);
}

static BOOL copyvars(struct MinList *from, struct MinList *to)
{
    struct LocalVar *v, *w;
    for (v = (struct LocalVar *)from->mlh_Head; v->lv_Node.ln_Succ; v = (struct LocalVar *)v->lv_Node.ln_Succ) {
        LONG n = len(v->lv_Node.ln_Name) + 1;
        if (!(w = AllocVec(sizeof(*w) + n, MEMF_PUBLIC))) return 0;
        *w = *v; w->lv_Node.ln_Name = (char *)(w + 1); CopyMem(v->lv_Node.ln_Name, w + 1, n);
        w->lv_Value = 0;
        if (v->lv_Value && !(w->lv_Value = AllocMem(v->lv_Len, MEMF_PUBLIC))) { FreeVec(w); return 0; }
        if (w->lv_Value) CopyMem(v->lv_Value, w->lv_Value, v->lv_Len);
        AddTail((struct List *)to, &w->lv_Node);
    }
    return 1;
}

static void bcopy(BSTR to, BSTR from, LONG most) { UBYTE *t = BADDR(to), *f = BADDR(from); LONG n; if (!t || !f) return; n = *f; if (n > most) n = most; CopyMem(f + 1, t + 1, n); t[0] = n; t[n + 1] = 0; }
static void ctob(BSTR to, UBYTE *f, LONG most) { UBYTE *t = BADDR(to); LONG n = 0; if (!t) return; while (n < most && f[n]) { t[n + 1] = f[n]; n++; } t[0] = n; t[n + 1] = 0; }
#define ROOMFOR(b) ({ ULONG *p_ = BADDR(b); (p_ ? (LONG)p_[-1] - 6 > 253 ? 253 : (LONG)p_[-1] - 6 : 0); })           /* they are AllocVec()ed */

static void dirname(struct CommandLineInterface *c, BPTR lock, struct DosLibrary *DOSBase)
{
    UBYTE b[256];
    if (!lock) ctob(c->cli_SetName, "SYS:", ROOMFOR(c->cli_SetName));
    else if (NameFromLock(lock, b, sizeof(b))) ctob(c->cli_SetName, b, ROOMFOR(c->cli_SetName));
}

/* the memory of a process, ready but for what the caller sets; 0: not enough */
static struct Process *make(const UBYTE *name, LONG pri, LONG stack, BPTR seg, APTR entry, struct DosLibrary *DOSBase)
{
    struct { struct Node n; UWORD count; struct MemEntry e[2]; } want; struct MemList *m; struct Process *p, *par = self(); ULONG *s, *seglist; UBYTE *low; LONG n = len(name) + 1; BOOL isproc = par->pr_Task.tc_Node.ln_Type == NT_PROCESS;
    LONG spare;
    stack = (stack + 3) & ~3; if (stack < 400) stack = 4000;
    spare = stack < 4000 ? 800 : 0;         /* programs count on what 3.1's calls take: a Shell (3200) has a requester for `$name`, PatchRAM starts a process with 768. It is told the size it asked for */
    want.count = 2; want.e[0].me_Reqs = MEMF_PUBLIC | MEMF_CLEAR; want.e[0].me_Length = sizeof(*p) + LONGS * 4 + n; want.e[1].me_Reqs = MEMF_PUBLIC; want.e[1].me_Length = stack + spare;
    if ((LONG)(m = AllocEntry((struct MemList *)&want)) <= 0) { seterr(ERROR_NO_FREE_STORE); return 0; }
    p = m->ml_ME[0].me_Addr; low = (UBYTE *)m->ml_ME[1].me_Addr + spare;
    newlist(&p->pr_Task.tc_MemEntry); AddHead(&p->pr_Task.tc_MemEntry, &m->ml_Node);
    s = (ULONG *)(p + 1); CopyMem((APTR)name, s + LONGS, n);
    p->pr_Task.tc_Node.ln_Type = NT_PROCESS; p->pr_Task.tc_Node.ln_Pri = pri; p->pr_Task.tc_Node.ln_Name = (char *)(s + LONGS);
    p->pr_Task.tc_SPLower = low; p->pr_Task.tc_SPUpper = low + stack; p->pr_Task.tc_SPReg = low + stack - 4; *(ULONG *)(low + stack - 4) = stack;
    p->pr_Task.tc_TrapCode = trapcode;
    p->pr_ReturnAddr = low + stack - 4; p->pr_StackSize = stack; p->pr_StackBase = MKBADDR(low);
    p->pr_MsgPort.mp_Node.ln_Type = NT_MSGPORT; p->pr_MsgPort.mp_SigBit = SIGB_DOS; p->pr_MsgPort.mp_SigTask = p; newlist(&p->pr_MsgPort.mp_MsgList);
    newlist((struct List *)&p->pr_LocalVars);
    p->pr_GlobVec = DOSBase->dl_GV; p->pr_SegList = MKBADDR(s);
    s[HOWMANY] = 2; s[SYS1] = MKBADDR(kernelseg); s[SYS2] = MKBADDR(noseg); s[OWN] = (ULONG)DOSBase;
    if (isproc) {
        p->pr_ConsoleTask = par->pr_ConsoleTask; p->pr_FileSystemTask = par->pr_FileSystemTask;
        p->pr_WindowPtr = par->pr_WindowPtr == (APTR)-1 ? (APTR)-1 : 0;      /* a window of the parent's may be closed at any time */
    } else p->pr_FileSystemTask = (APTR)DOSBase->dl_Root->rn_BootProc;      /* made by a plain task, as by a click in an object of datatypes.library: a name without a volume needs somebody, too */
    if (!seg) {                                                 /* it looks like one with a jump to the entry */
        s[STUB] = 16; s[STUB + 2] = 0x4e714ef9; s[STUB + 3] = (ULONG)entry; seg = MKBADDR(s + STUB + 1);
    } else entry = (ULONG *)BADDR(seg) + 1;
    s[SEG] = seg; s[ENTRY] = (ULONG)entry;
    return p;
}

/* from kidstart: all that the new process does for itself. Gives the entry */
APTR o_begin(struct Process *me, struct DosLibrary *DOSBase)
{
    ULONG *s = BADDR(me->pr_SegList);
    if (me->pr_Arguments) s[ARGS] = (ULONG)pushargs(me->pr_CIS, me->pr_Arguments, len(me->pr_Arguments), DOSBase);
    return (APTR)s[ENTRY];
}

/* what a process owns; also for one that never ran */
static void release(struct Process *p, struct DosLibrary *DOSBase)
{
    struct CommandLineInterface *c;
    freevars(&p->pr_LocalVars);
    if (p->pr_Flags & PRF_FREEARGS) FreeVec(p->pr_Arguments);
    if (p->pr_TaskNum) unnumber(DOSBase, p);                    /* the first Shell too, which has no flags at all, as in 3.1: its entry stayed, and pointed into freed memory */
    if (p->pr_Flags & PRF_FREECLI && (c = BADDR(p->pr_CLI))) { freepath(c->cli_CommandDir, DOSBase); p->pr_CLI = 0; FreeDosObject(DOS_CLI, c); }
}

void o_finish(LONG rc, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); ULONG *s = (ULONG *)(me + 1); BPTR in, out, err;
    if (me->pr_ExitCode) callexit((APTR)me->pr_ExitCode, rc, me->pr_ExitData);
    in = me->pr_CIS; out = me->pr_COS; err = me->pr_CES;
    if (s[ARGS]) { if (BADDR(in) == ((struct saved *)s[ARGS])->f) popargs((struct saved *)s[ARGS], DOSBase); else freemem((APTR)s[ARGS]); }
    if (me->pr_Flags & PRF_CLOSEOUTPUT && out) Close(out); else out = 0;
    if (me->pr_Flags & PRF_CLOSEINPUT && in && in != out) Close(in);
    if (me->pr_Flags & PRF_CLOSEERROR && err && err != in && err != out) Close(err);
    if (me->pr_Flags & PRF_FREECURRDIR) UnLock(CurrentDir(0));
    UnLock(me->pr_HomeDir); me->pr_HomeDir = 0;
    release(me, DOSBase);
    Forbid();
    if (me->pr_Flags & PRF_FREESEGLIST) UnLoadSeg(((ULONG *)BADDR(me->pr_SegList))[SEG]);
    RemTask(0);
}

/* a program in BCPL, see start.c: a handler, that gets its first packet, or the first Shell */
struct Process *o_bcplproc(STRPTR name, LONG pri, BPTR seg, LONG stack, BOOL packet, struct DosLibrary *DOSBase)
{
    struct Process *p = make(name, pri, stack, seg, 0, DOSBase); ULONG *s = (ULONG *)(p + 1);
    if (!p) return 0;
    s[ENTRY] = (ULONG)bcplkid; s[STUB] = packet;
    AddTask(&p->pr_Task, kidstart, kidend);
    return p;
}

struct MsgPort *o_CreateProc(STRPTR name, LONG pri, BPTR seg, LONG stack, struct DosLibrary *DOSBase)
{
    struct Process *p;
    if (!seg) { seterr(ERROR_REQUIRED_ARG_MISSING); return 0; }
    if (!(p = make(name ? name : (STRPTR)"", pri, stack, seg, 0, DOSBase))) return 0;
    AddTask(&p->pr_Task, kidstart, kidend);
    return &p->pr_MsgPort;
}

#define TAG(x) ((x) - NP_Dummy)
#define NTAGS 26
#define SEEN(x) (seen >> TAG(x) & 1)
#define GET(x, other) (SEEN(x) ? v[TAG(x)] : (ULONG)(other))

static struct TagItem *next(struct TagItem **at)
{
    struct TagItem *t = *at;
    while (t) switch (t->ti_Tag) {
    case TAG_DONE: *at = 0; return 0;
    case TAG_IGNORE: t++; break;
    case TAG_MORE: t = (struct TagItem *)t->ti_Data; break;
    case TAG_SKIP: t += t->ti_Data + 1; break;
    default: *at = t + 1; return t;
    }
    return *at = 0;
}

struct Process *o_CreateNewProc(struct TagItem *tags, struct DosLibrary *DOSBase)
{
    struct Process *p, *par = self(); ULONG v[NTAGS], seen = 0; struct TagItem *t, *at = tags; BPTR in = 0, out = 0, dir = 0, home = 0, seg; LONG e, flags = 0; APTR entry; struct CommandLineInterface *c, *pc = 0; BOOL isproc = par->pr_Task.tc_Node.ln_Type == NT_PROCESS;
    while ((t = next(&at))) if (t->ti_Tag > NP_Dummy && t->ti_Tag < NP_Dummy + NTAGS && !(seen >> TAG(t->ti_Tag) & 1)) { seen |= 1L << TAG(t->ti_Tag); v[TAG(t->ti_Tag)] = t->ti_Data; }
    entry = (APTR)GET(NP_Entry, 0); seg = entry ? 0 : GET(NP_Seglist, 0);
    if (!entry && !seg) { seterr(ERROR_REQUIRED_ARG_MISSING); return 0; }
    if (!(p = make((UBYTE *)(GET(NP_Name, "New Process") ? GET(NP_Name, "New Process") : (ULONG)""), GET(NP_Priority, par->pr_Task.tc_Node.ln_Pri), GET(NP_StackSize, 4000), seg, entry, DOSBase))) return 0;
    if (!SEEN(NP_Input) && !(in = Open("NIL:", MODE_NEWFILE))) goto bad;
    if (!SEEN(NP_Output) && !(out = Open("NIL:", MODE_NEWFILE))) goto bad;
    p->pr_CIS = GET(NP_Input, in); p->pr_COS = GET(NP_Output, out); p->pr_CES = GET(NP_Error, 0);
    if (isproc) {
        if (!SEEN(NP_CurrentDir) && par->pr_CurrentDir) dir = DupLock(par->pr_CurrentDir);
        if (!SEEN(NP_HomeDir) && par->pr_HomeDir) home = DupLock(par->pr_HomeDir);
        pc = BADDR(par->pr_CLI);
        if (GET(NP_CopyVars, 1) && !copyvars(&par->pr_LocalVars, &p->pr_LocalVars)) goto full;
    }
    p->pr_CurrentDir = GET(NP_CurrentDir, dir); p->pr_HomeDir = GET(NP_HomeDir, home);
    p->pr_WindowPtr = (APTR)GET(NP_WindowPtr, p->pr_WindowPtr); p->pr_ConsoleTask = (APTR)GET(NP_ConsoleTask, p->pr_ConsoleTask);
    p->pr_ExitCode = (void (*)())GET(NP_ExitCode, 0); p->pr_ExitData = GET(NP_ExitData, 0);
    if (SEEN(NP_Arguments)) {
        UBYTE *a = (UBYTE *)v[TAG(NP_Arguments)]; LONG n;
        if (!a) a = "";
        n = len(a) + 1;
        if (!(p->pr_Arguments = AllocVec(n, MEMF_PUBLIC))) goto full;
        CopyMem(a, p->pr_Arguments, n); flags |= PRF_FREEARGS;
    }
    if (GET(NP_Cli, 0)) {
        if (!(c = AllocDosObject(DOS_CLI, tags))) goto full;
        p->pr_CLI = MKBADDR(c); p->pr_Flags = PRF_FREECLI;
        if (pc) { c->cli_FailLevel = pc->cli_FailLevel; bcopy(c->cli_Prompt, pc->cli_Prompt, ROOMFOR(c->cli_Prompt)); bcopy(c->cli_SetName, pc->cli_SetName, ROOMFOR(c->cli_SetName)); bcopy(c->cli_CommandName, pc->cli_CommandName, ROOMFOR(c->cli_CommandName)); }
        else ctob(c->cli_Prompt, "%N> ", ROOMFOR(c->cli_Prompt));
        if (SEEN(NP_CurrentDir)) dirname(c, v[TAG(NP_CurrentDir)], DOSBase);
        if (GET(NP_CommandName, 0)) ctob(c->cli_CommandName, (UBYTE *)v[TAG(NP_CommandName)], ROOMFOR(c->cli_CommandName));
        c->cli_StandardInput = c->cli_CurrentInput = p->pr_CIS; c->cli_StandardOutput = c->cli_CurrentOutput = p->pr_COS;
        c->cli_DefaultStack = p->pr_StackSize >> 2; c->cli_Module = ((ULONG *)(p + 1))[SEG];
        if (!SEEN(NP_Path) && pc && !copypath(pc->cli_CommandDir, &c->cli_CommandDir, DOSBase)) goto full;
        Forbid(); t = (struct TagItem *)number(DOSBase, p); Permit();
        if (!t) goto full;
        if (SEEN(NP_Path)) c->cli_CommandDir = v[TAG(NP_Path)];
        flags |= PRF_FREECLI;
    }
    if (GET(NP_FreeSeglist, 0) && seg) flags |= PRF_FREESEGLIST;
    if (p->pr_CurrentDir) flags |= PRF_FREECURRDIR;
    if (GET(NP_CloseInput, 1)) flags |= PRF_CLOSEINPUT;
    if (GET(NP_CloseOutput, 1)) flags |= PRF_CLOSEOUTPUT;
    if (GET(NP_CloseError, 0)) flags |= PRF_CLOSEERROR;
    p->pr_Flags = flags;
    AddTask(&p->pr_Task, kidstart, kidend);
    return p;
full:
    seterr(ERROR_NO_FREE_STORE);
bad:
    e = par->pr_Result2; p->pr_Flags |= flags & PRF_FREEARGS;
    release(p, DOSBase);
    if (in) Close(in); if (out) Close(out); if (dir) UnLock(dir); if (home) UnLock(home);
    FreeEntry((struct MemList *)RemHead(&p->pr_Task.tc_MemEntry));
    seterr(e);
    return 0;
}

/* ---- a program that crashed: from trapcode, on a stack of its own, for ever ---- */

void o_crashed(LONG trap)
{
    struct Process *me = self(); struct DosLibrary *DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 0); struct Library *IntuitionBase = OpenLibrary("intuition.library", 36); struct EasyStruct es; ULONG a[6]; struct CommandLineInterface *c = BADDR(me->pr_CLI); UBYTE b[260], *n; LONG r = 0, i;
    n = me->pr_Task.tc_Node.ln_Name;
    if (c && (n = BADDR(c->cli_CommandName))) { i = *n; CopyMem(n + 1, b, i); b[i] = 0; n = b; }
    if (!IntuitionBase) { Alert(AT_DeadEnd | trap); }
    es.es_StructSize = sizeof(es); es.es_Flags = 0; es.es_Title = (STRPTR)systext(-162, DOSBase); es.es_TextFormat = "%s\n%s%08lx).\n%s"; es.es_GadgetFormat = (STRPTR)systext(-127, DOSBase);
    a[0] = (ULONG)n; a[1] = (ULONG)systext(-114, DOSBase); a[2] = AT_DeadEnd | trap; a[3] = (ULONG)systext(-113, DOSBase);
    r = EasyRequestArgs(0, &es, 0, a);
    if (!r) ColdReboot();
    for (;;) Wait(0);
}

/* ---- System() and Execute() ---- */

/* The packet for a new Shell: dp_Arg1 the CLI of the caller, 2 and 3 its input and output, 4 where the commands are, 5 a lock on the directory, 6 whether 4 was made here,
 * 7 the tags. The Shell, or CliInitRun() for it, clears 4 (if made here) and 5 when it has taken them: that is how to see whether it got as far as that */
static LONG shell(LONG type, UBYTE *cmd, BPTR in, BPTR out, STRPTR which, struct TagItem *tags, LONG *res, struct DosLibrary *DOSBase)
{
    struct Process *me = self(), *p; ULONG room[sizeof(struct StandardPacket) / 4 + 1]; struct StandardPacket *sp = (struct StandardPacket *)(((ULONG)room + 3) & ~3); struct DosPacket *d = &sp->sp_Pkt; struct Segment *g; BPTR seg = 0; struct handle *f = 0; struct TagItem t[13]; LONG i, e, n, num; BOOL ok;
    static const ULONG tag[] = { NP_Seglist, NP_Name, NP_Cli, NP_StackSize, NP_CurrentDir, NP_HomeDir, NP_Input, NP_Output, NP_CloseInput, NP_CloseOutput, TAG_IGNORE, TAG_MORE };
    Forbid(); if ((g = FindSegment(which, 0, TRUE))) seg = g->seg_Seg; Permit();
    if (!seg) { seterr(ERROR_OBJECT_NOT_FOUND); return 0; }
    if (cmd) {                                                  /* the line is the buffer of a file without a handler, all else is 0: 3.1's own calls stumble over functions there */
        UBYTE *b;
        n = len(cmd);
        if (!(f = AllocVec(sizeof(*f) + n + 2, MEMF_PUBLIC | MEMF_CLEAR))) { seterr(ERROR_NO_FREE_STORE); return 0; }
        b = (UBYTE *)(f + 1); CopyMem(cmd, b, n); b[n] = '\n';
        f->h.fh_Buf = MKBADDR(b); f->h.fh_Pos = 0; f->h.fh_End = n + 1;
    }
    t[12].ti_Tag = TAG_DONE; for (i = 0; i < 12; i++) { t[i].ti_Tag = tag[i]; t[i].ti_Data = 0; }
    t[0].ti_Data = seg; t[1].ti_Data = (ULONG)"Background CLI"; t[2].ti_Data = 1; t[3].ti_Data = 3200; t[11].ti_Data = (ULONG)tags;
    if (type == RUN_SYSTEM_ASYNCH) { struct TagItem *x, *at = tags; t[10].ti_Tag = NP_WindowPtr; while ((x = next(&at))) if (x->ti_Tag == NP_WindowPtr) t[10].ti_Data = x->ti_Data; }	/* not the parent's, but the caller's */
    if (!tags) t[11].ti_Tag = TAG_DONE;
    d->dp_Arg5 = me->pr_CurrentDir ? DupLock(me->pr_CurrentDir) : 0;
    if (!(p = CreateNewProc(t))) { e = me->pr_Result2; UnLock(d->dp_Arg5); FreeVec(f); seterr(e); return 0; }
    sp->sp_Msg.mn_Node.ln_Name = (char *)d; sp->sp_Msg.mn_Length = sizeof(*sp); d->dp_Link = &sp->sp_Msg;
    d->dp_Type = type; d->dp_Res1 = d->dp_Res2 = 0; d->dp_Arg1 = me->pr_CLI; d->dp_Arg2 = in; d->dp_Arg3 = out; d->dp_Arg4 = f ? MKBADDR(f) : in; d->dp_Arg6 = f != 0; d->dp_Arg7 = (LONG)(tags ? tags : &t[12]);
    num = p->pr_TaskNum; i = d->dp_Arg5;                                             /* without a command the output stays the caller's: the Shell opens one of its own */
    SendPkt(d, &p->pr_MsgPort, &me->pr_MsgPort);
    while (WaitPkt() != d) ;
    ok = d->dp_Arg4 ? 0 : f || in || !i || !d->dp_Arg5;
    if (!ok) { UnLock(d->dp_Arg5); FreeVec(f); }
    if (ok && !f && Output()) FPrintf(Output(), "[CLI %ld]\n", num);
    *res = d->dp_Res1; seterr(d->dp_Res2);
    return ok ? DOSTRUE : 0;
}

LONG o_Execute(UBYTE *cmd, BPTR in, BPTR out, struct DosLibrary *DOSBase) { LONG r; return shell(RUN_EXECUTE, cmd, in, out, "BootShell", 0, &r, DOSBase); }

LONG o_SystemTagList(UBYTE *cmd, struct TagItem *tags, struct DosLibrary *DOSBase)
{
    BPTR in = Input(), out = Output(); STRPTR which = 0; BOOL user = 0, async = 0;      /* not given: the caller's. Given as 0: the Shell opens one */ LONG r; struct TagItem *t, *at = tags;
    while ((t = next(&at))) switch (t->ti_Tag) {
    case SYS_Input: in = t->ti_Data; break;
    case SYS_Output: out = t->ti_Data; break;
    case SYS_Asynch: async = t->ti_Data != 0; break;
    case SYS_UserShell: user = t->ti_Data != 0; break;
    case SYS_CustomShell: which = (STRPTR)t->ti_Data; break;
    }
    if (!shell(cmd ? async ? RUN_SYSTEM_ASYNCH : RUN_SYSTEM : RUN_EXECUTE, cmd, in, out, which ? which : user ? (STRPTR)"shell" : (STRPTR)"BootShell", tags, &r, DOSBase)) return -1;
    return r;
}

/* ---- for the Shell: its start ---- */

#define FN_CLOSEOUT 1           /* the output was opened here */
#define FN_KEEPIN 2             /* the input is the caller's */
#define FN_SYSTEM 4
#define FN_ASYNCH 8             /* answer the packet at once */
#define FN_LATER 16             /* not negative, and not 0 either: the packet is answered when the first command is loaded. 3.1 gives an address in the ROM here */
#define FN_VALID 0x80000000     /* the Shell is for one line: the packet is answered at the end */

static LONG failed(struct DosPacket *d, LONG e, struct DosLibrary *DOSBase) { ReplyPkt(d, 0, e); seterr((LONG)self()); return 0; }

static void taken(struct Process *me, struct CommandLineInterface *c)
{
    c->cli_Module = 0; ((ULONG *)BADDR(me->pr_SegList))[SEG] = 0;       /* the Shell's own segment is not a command that it loaded */
}

LONG o_CliInitRun(struct DosPacket *d, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); struct CommandLineInterface *c = BADDR(me->pr_CLI), *pc = BADDR(d->dp_Arg1); LONG fn = 0, e; BPTR in = d->dp_Arg2, out = d->dp_Arg6 ? d->dp_Arg3 : 0; struct FileHandle *f = BADDR(in), *o; struct TagItem *t, *at = (struct TagItem *)d->dp_Arg7;
    if (!c) return failed(d, ERROR_NO_FREE_STORE, DOSBase);
    if (!d->dp_Arg6) { if ((o = BADDR(d->dp_Arg3)) && (o->fh_Port || !o->fh_Type && !(pc && d->dp_Arg3 == pc->cli_StandardOutput))) me->pr_ConsoleTask = o->fh_Type; }      /* Run >NIL: takes the window away, a Shell without one that calls Run does not */
    else if (f && (f->fh_Port || !f->fh_Type || d->dp_Type == RUN_SYSTEM_ASYNCH)) me->pr_ConsoleTask = f->fh_Port ? f->fh_Type : 0;
    if (!in && d->dp_Arg6 && !(in = Open("NIL:", MODE_NEWFILE))) return failed(d, me->pr_Result2, DOSBase);
    if (!out) {
        if (!(out = Open("*", MODE_NEWFILE)) && !(out = Open("NIL:", MODE_NEWFILE))) { e = me->pr_Result2; if (in && in != d->dp_Arg2) Close(in); return failed(d, e, DOSBase); }
        fn |= FN_CLOSEOUT;
    }
    if (pc) c->cli_DefaultStack = pc->cli_DefaultStack;
    if (d->dp_Type != RUN_EXECUTE || !d->dp_Arg6) while ((t = next(&at))) if (t->ti_Tag == NP_StackSize) { c->cli_DefaultStack = t->ti_Data >> 2; break; }
    c->cli_StandardInput = in; c->cli_CurrentInput = d->dp_Arg4 ? d->dp_Arg4 : in; c->cli_StandardOutput = c->cli_CurrentOutput = out;
    c->cli_FailLevel = 10; c->cli_Background = d->dp_Type == RUN_SYSTEM || d->dp_Type == RUN_EXECUTE && f && f->fh_Port ? FALSE : DOSTRUE;
    dirname(c, d->dp_Arg5, DOSBase);
    CurrentDir(d->dp_Arg5); d->dp_Arg5 = 0;
    taken(me, c); seterr((LONG)d);                              /* that is how the Shell finds the packet again */
    d->dp_Arg4 = 0;
    if (!d->dp_Arg6) return FN_LATER;                                  /* like Run: a Shell with an input of its own, all of it is the Shell's to close */
    if (d->dp_Arg2) fn |= FN_KEEPIN;
    if (d->dp_Type != RUN_EXECUTE) fn |= FN_SYSTEM;
    if (d->dp_Type == RUN_SYSTEM_ASYNCH) fn = FN_ASYNCH | FN_SYSTEM | FN_CLOSEOUT;
    return fn | FN_VALID;
}

/* dp_Arg1 a lock on the directory, 2 the BPTR of two BSTRs: the window and the file with the first commands, 4 the CLI of the caller, 5 its file system */
LONG o_CliInitNewcli(struct DosPacket *d, struct DosLibrary *DOSBase)
{
    struct Process *me = self(); struct CommandLineInterface *c = BADDR(me->pr_CLI), *pc = BADDR(d->dp_Arg4); BSTR *name = BADDR(d->dp_Arg2); UBYTE b[256], *s; struct FileHandle *f; BPTR in, out, from = 0; LONG e, n; ULONG a[1];
    me->pr_WindowPtr = 0;
    if (!c || !name || !(s = BADDR(name[0]))) return failed(d, ERROR_OBJECT_WRONG_TYPE, DOSBase);
    n = *s; CopyMem(s + 1, b, n); b[n] = 0;
    if (!(in = Open(b, MODE_NEWFILE))) return failed(d, me->pr_Result2, DOSBase);
    f = BADDR(in);
    if (!f->fh_Port) { Close(in); return failed(d, ERROR_BAD_STREAM_NAME, DOSBase); }        /* not a window */
    me->pr_ConsoleTask = f->fh_Type;
    if (!(out = Open("*", MODE_NEWFILE))) { e = me->pr_Result2; Close(in); return failed(d, e, DOSBase); }
    if ((s = BADDR(name[1]))) {
        if ((n = *s)) { CopyMem(s + 1, b, n); b[n] = 0; if (!(from = Open(b, MODE_OLDFILE))) { a[0] = (ULONG)b; VFPrintf(out, (STRPTR)systext(-128, DOSBase), a); } }
    } else { me->pr_WindowPtr = (APTR)-1; from = Open("S:Shell-Startup", MODE_OLDFILE); me->pr_WindowPtr = 0; }
    a[0] = me->pr_TaskNum; VFPrintf(out, (STRPTR)systext(-129, DOSBase), a); Flush(out);
    if (pc) c->cli_DefaultStack = pc->cli_DefaultStack;
    if (d->dp_Arg5) me->pr_FileSystemTask = (APTR)d->dp_Arg5;
    me->pr_CIS = c->cli_StandardInput = in; me->pr_COS = c->cli_StandardOutput = c->cli_CurrentOutput = out; c->cli_CurrentInput = from ? from : in;
    c->cli_Background = FALSE;
    dirname(c, d->dp_Arg1, DOSBase); CurrentDir(d->dp_Arg1);
    taken(me, c); seterr((LONG)d);
    return FN_LATER;
}
