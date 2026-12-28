/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: CliInit(), private. The first Shell after a reset calls it, and dos begins with it: the lists, the devices, the file system the machine started from, the
 * assigns, the first window and S:Startup-Sequence. Written from the NDK headers and from what 3.1's leaves behind (tests/clinit.py), see docs/dos.md.
 * Everything goes through the library's own calls */
#include "dos.h"
#include <dos/filehandler.h>
#include <exec/resident.h>
#include <exec/alerts.h>
#include <libraries/expansionbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <intuition/intuition.h>
#define SysBase (*(struct ExecBase **)4)

/* a segment for a handler in the ROM, whose resident tag tells where its code starts: a jump there */
static BPTR jump(const char *name, struct DosLibrary *DOSBase)
{
    struct Resident *r = FindResident((STRPTR)name); ULONG *w, a;
    if (!r || !(w = AllocVec(12, MEMF_PUBLIC))) return 0;
    a = (ULONG)r->rt_Init; w[0] = 0; w[1] = 0x4ef90000 | a >> 16; w[2] = a << 16;
    CacheClearU(); AddSegment((STRPTR)name, MKBADDR(w), CMD_SYSTEM);
    return MKBADDR(w);
}

/* the devices dos.library brings along. Not if somebody has already mounted something under the name */
static const struct dev { char name[4]; UBYTE code, pri, startup; UWORD stack; } devs[] = {
    { "PRT", 0, 0, 2, 1000 }, { "PAR", 0, 0, 1, 800 }, { "SER", 0, 0, 0, 800 }, { "RAW", 2, 5, 1, 6000 }, { "CON", 2, 5, 0, 6000 }, { "RAM", 1, 10, 0, 4096 },
};
static const char porthandler[] = "\016L:port-handler";

static void mount(struct DosLibrary *DOSBase, struct DeviceNode *d)
{
    struct DosInfo *di = BADDR(DOSBase->dl_Root->rn_Info);
    if (!d->dn_SegList && !d->dn_Handler && d->dn_Startup) d->dn_SegList = DOSBase->dl_Root->rn_FileHandlerSegment;
    d->dn_Next = di->di_DevInfo; di->di_DevInfo = MKBADDR(d);           /* two of one name stay: only the first is found */
}

static struct MsgPort *start(struct DosLibrary *DOSBase, struct DeviceNode *d)
{
    UBYTE name[260], *b = BADDR(d->dn_Name); LONG n = *b;
    if (!d->dn_SegList && !d->dn_Handler && !d->dn_Task) return 0;          /* nothing to start: not a word about it */
    CopyMem(b + 1, name, n); name[n] = ':'; name[n + 1] = 0;
    return DeviceProc(name);
}

LONG o_CliInit(struct DosPacket *none, struct DosLibrary *DOSBase)
{
    static const char dirs[] = "L\0FONTS\0DEVS\0LIBS\0S\0C\0"; const char *s;
    struct Process *me = (struct Process *)SysBase->ThisTask; struct RootNode *r = DOSBase->dl_Root; struct CommandLineInterface *cli = BADDR(me->pr_CLI); struct ExpansionBase *ex;
    struct DeviceNode *boot = (struct DeviceNode *)r->rn_FileHandlerSegment, *d; struct CliProcList *c; struct DosInfo *di; struct Resident *t; struct Node *n; BPTR code[3], l, f; LONG i, err; UBYTE path[8], *q;
    UBYTE flags;

    /* the tables */
    if (!(c = AllocVec(sizeof(*c) + 21 * 4, MEMF_PUBLIC | MEMF_CLEAR)) || !(di = AllocVec(sizeof(*di), MEMF_PUBLIC | MEMF_CLEAR))) { Alert(AG_NoMemory | AO_DOSLib); return 0; }
    c->cpl_Array = (struct MsgPort **)(c + 1); c->cpl_Array[0] = (struct MsgPort *)20; c->cpl_Array[1] = &me->pr_MsgPort; c->cpl_First = 1;
    r->rn_CliList.mlh_Head = (struct MinNode *)&r->rn_CliList.mlh_Tail; r->rn_CliList.mlh_Tail = 0; r->rn_CliList.mlh_TailPred = (struct MinNode *)&r->rn_CliList.mlh_Head;
    AddTail((struct List *)&r->rn_CliList, (struct Node *)c); r->rn_TaskArray = MKBADDR(c->cpl_Array); me->pr_TaskNum = 1;
    InitSemaphore(&di->di_DevLock); InitSemaphore(&di->di_EntryLock); InitSemaphore(&di->di_DeleteLock); r->rn_Info = MKBADDR(di);
    DateStamp(&r->rn_Time); r->rn_RestartSeg = 0;
    if (!DOSBase->dl_IntuitionBase) DOSBase->dl_IntuitionBase = OpenLibrary("intuition.library", 0);

    /* what the ROM has for us */
    r->rn_ConsoleSegment = r->rn_ShellSegment = r->rn_FileHandlerSegment = 0; code[0] = 0;
    if ((t = FindResident("shell"))) {
        BPTR *z = t->rt_Init;                                   /* two segments: that of a CLI, and that of a process */
        r->rn_ConsoleSegment = MKBADDR(z[0]); r->rn_ShellSegment = MKBADDR(z[1]);
        AddSegment("CLI", r->rn_ConsoleSegment, CMD_SYSTEM); AddSegment("BootShell", r->rn_ShellSegment, CMD_SYSTEM); AddSegment("shell", r->rn_ShellSegment, CMD_SYSTEM);
    }
    if ((t = FindResident("filesystem"))) AddSegment("FileHandler", r->rn_FileHandlerSegment = MKBADDR(t->rt_Init), CMD_SYSTEM);
    code[2] = jump("con-handler", DOSBase); code[1] = jump("ram-handler", DOSBase);

    /* the devices: last in, first in the list */
    if ((ex = (struct ExpansionBase *)OpenLibrary("expansion.library", 0))) {
        for (n = ex->MountList.lh_TailPred; n->ln_Pred; n = n->ln_Pred) mount(DOSBase, ((struct BootNode *)n)->bn_DeviceNode);
        flags = ex->Flags;
    } else flags = EBF_SILENTSTART;
    if (boot) mount(DOSBase, boot);
    for (i = 0; i < 6; i++) {
        const struct dev *v = devs + i;
        if (!(d = (struct DeviceNode *)MakeDosEntry((STRPTR)v->name, DLT_DEVICE))) continue;
        d->dn_StackSize = v->stack; d->dn_Priority = v->pri; d->dn_Startup = v->startup; d->dn_SegList = code[v->code]; d->dn_GlobalVec = v->code ? -1 : MKBADDR(DOSBase->dl_GV);
        if (!v->code && (q = AllocVec(sizeof(porthandler), MEMF_PUBLIC))) { CopyMem((APTR)porthandler, q, sizeof(porthandler)); d->dn_Handler = MKBADDR(q); }
        if (!AddDosEntry((struct DosList *)d)) { if (d->dn_Handler) FreeVec(BADDR(d->dn_Handler)); FreeDosEntry((struct DosList *)d); }
    }

    /* the file system we started from, and the assigns */
    if (boot && (r->rn_BootProc = start(DOSBase, boot))) {
        SetFileSysTask(r->rn_BootProc); path[0] = ':'; path[1] = 0;
        if ((l = Lock(path, ACCESS_READ))) {
            for (s = dirs; *s; s += len((STRPTR)s) + 1) {
                for (i = 0; (path[i + 1] = s[i]); i++) ;
                if ((f = Lock(path, ACCESS_READ)) || (f = DupLock(l))) if (!AssignLock((STRPTR)s, f)) UnLock(f);
            }
            if ((f = DupLock(l)) && !AssignLock("SYS", f)) UnLock(f);
            AssignLate("ENVARC", "sys:prefs/env-archive");
            if (flags & EBF_SILENTSTART) CurrentDir(l); else UnLock(l);         /* the start blocks of 1.x do not set the flag: none for them, as it was then */
        }
    }
    if ((f = Open("DEVS:system-configuration", MODE_OLDFILE))) {        /* Preferences of 1.x: the font of the first window, the mouse, the printer */
        struct Preferences *p = AllocMem(sizeof(*p), MEMF_PUBLIC); struct Library *IntuitionBase = DOSBase->dl_IntuitionBase;
        if (p) { if (IntuitionBase && Read(f, p, sizeof(*p)) == sizeof(*p)) SetPrefs(p, sizeof(*p), FALSE); FreeMem(p, sizeof(*p)); }
        Close(f);
    }
    InitCode(RTF_AFTERDOS, 0);                                  /* ramlib: libraries and devices from disk */
    if (ex) for (n = ex->MountList.lh_Head; n->ln_Succ; n = n->ln_Succ) start(DOSBase, ((struct BootNode *)n)->bn_DeviceNode);

    /* the window, which opens with the first letter, and the script */
    err = 0;
    if ((f = Open("CON:0/0/-1/-1/AmigaDOS/AUTO/SMART/NOCLOSE", MODE_OLDFILE))) {
        SetConsoleTask(((struct FileHandle *)BADDR(f))->fh_Type); cli->cli_StandardInput = f; me->pr_CIS = f;
        if ((f = Open("*", MODE_OLDFILE))) { cli->cli_StandardOutput = f; me->pr_COS = f; }
    }
    cli->cli_CurrentInput = cli->cli_StandardInput; cli->cli_DefaultStack = 1024; cli->cli_FailLevel = 10; SetPrompt("%N> ");
    if (!(flags & EBF_DOSFLAG)) { if ((f = Open(":S/Startup-Sequence", MODE_OLDFILE))) cli->cli_CurrentInput = f; else err = IoErr(); }
    if ((!(flags & EBF_SILENTSTART) || cli->cli_CurrentInput == cli->cli_StandardInput) && me->pr_COS) { FPuts(me->pr_COS, "OpenKick, a free Kickstart for the Amiga\n"); Flush(me->pr_COS); }
    if (ex) CloseLibrary((struct Library *)ex);
    SetIoErr(err);
    return 0;
}
