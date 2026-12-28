/* SPDX-License-Identifier: MPL-2.0 */
/* dos.library: how it starts, what a new file handle looks like, and what programs in BCPL want. The start blocks of all disks jump to rt_Init. Written from the NDK
 * headers, "The AmigaDOS Manual" (registers and global vector of BCPL) and from what 3.1's leaves (tests/doslib.c), see docs/dos.md */
#include "dos.h"
#include <dos/filehandler.h>
#include <exec/resident.h>
#include <exec/alerts.h>
#include <devices/timer.h>
#include <libraries/expansionbase.h>
#include <proto/exec.h>
#define SysBase (*(struct ExecBase **)4)

extern APTR vectors[];
extern const char libname[], libid[];
void bcplstop(LONG code);
void filefunc(void), bufin(void), bufout(void), bcpljsr(void), bcplrts(void);
struct Process *o_bcplproc(STRPTR name, LONG pri, BPTR seg, LONG stack, BOOL packet, struct DosLibrary *DOSBase);

#ifndef PATCH                                   /* tests/dospatch.c has its own */
/* ---- file handles ---- */

const struct bufset bufset = { (LONG)filefunc, (LONG)filefunc, (LONG)bufin, (LONG)bufout, 1 };
#define BUFFER 1024

void newhandle(struct FileHandle *f, struct DosLibrary *dos)
{
    f->fh_Link = (struct Message *)1; f->fh_Pos = f->fh_End = -1; f->fh_Func1 = f->fh_Func2 = f->fh_Func3 = (LONG)filefunc; ((LONG *)(f + 1))[0] = BUFFER; ((LONG *)(f + 1))[1] = 0;
}

#endif
/* ---- BCPL ---- */

#define GLOBALS 150                             /* as many as 3.1's vector has */

/* A function of the kernel that we do not have. A handler: error 236 for whoever is waiting, and the end. A command: fails with 20, the reason in IoErr() */
LONG o_noglobal(struct DosLibrary *DOSBase)
{
    struct Process *me = (struct Process *)SysBase->ThisTask; ULONG *l = (ULONG *)(me + 1); struct DosPacket *p;
    me->pr_Result2 = ERROR_NOT_IMPLEMENTED;
    if (me->pr_CLI) bcplstop(20);
    if ((p = (struct DosPacket *)l[SEGS_PACKET]) && p->dp_Port == (struct MsgPort *)l[SEGS_PACKET + 1]) { struct MsgPort *to = p->dp_Port; p->dp_Res1 = 0; p->dp_Res2 = ERROR_NOT_IMPLEMENTED; p->dp_Port = &me->pr_MsgPort; PutMsg(to, p->dp_Link); }
    RemTask(0); return 0;
}

/* Each part of a program begins with its length in long words. At its end stand the highest global it uses and, going back, pairs of offset and number, up to a 0.
 * Gives the address of global 1, the start */
APTR o_bcpl(ULONG *regs, struct DosLibrary *dos)
{
    struct Process *me = (struct Process *)SysBase->ThisTask; ULONG *l = BADDR(me->pr_SegList), *gv, *base, *s, n = GLOBALS, size; BPTR b; struct MemList *m; struct Message *msg;
    for (b = l[SEGS_SEG]; b; b = *(BPTR *)BADDR(b)) { s = (ULONG *)BADDR(b) + 1; if (s[s[0] - 1] > n && s[s[0] - 1] < 4096) n = s[s[0] - 1]; }
    size = (n + 1 + KERNEL_LOW) * 4; base = AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR); m = AllocMem(sizeof(*m), MEMF_PUBLIC);            /* goes with the process */
    if (!base || !m) { Alert(AG_NoMemory | AO_DOSLib); RemTask(0); }
    m->ml_NumEntries = 1; m->ml_ME[0].me_Addr = base; m->ml_ME[0].me_Length = size; AddTail(&me->pr_Task.tc_MemEntry, &m->ml_Node);
    gv = base + KERNEL_LOW; gv[0] = n; bcplfill(gv, dos); bcplglobals(l[SEGS_SEG], gv, n, dos);
    me->pr_GlobVec = gv;
    regs[0] = 0;
    if (!l[SEGS_PACKET]) { l[0] = 4; me->pr_GlobVec = dos->dl_GV; }         /* the first Shell: 3.1 says so there, and programs that it starts see it */
    if (l[SEGS_PACKET]) {
        while (!(msg = GetMsg(&me->pr_MsgPort))) WaitPort(&me->pr_MsgPort);
        regs[0] = MKBADDR(msg->mn_Node.ln_Name); l[SEGS_PACKET] = (ULONG)msg->mn_Node.ln_Name; l[SEGS_PACKET + 1] = (ULONG)((struct DosPacket *)msg->mn_Node.ln_Name)->dp_Port;
    }
    regs[1] = ((ULONG)me->pr_Task.tc_SPLower + 19) & ~3; regs[2] = (ULONG)gv;           /* its own stack grows upwards */
    return (APTR)gv[1];
}

#ifndef PATCH
/* ---- the library ---- */

struct base { struct DosLibrary dos; UWORD even; struct RootNode root;      /* programs in BCPL want a BPTR to it */
    struct timerequest time; struct ErrorString none; LONG zero; ULONG low[KERNEL_LOW], gv[GLOBALS + 1]; };

/* does not come back: the task that started the machine ends here */
void o_start(void)
{
    struct base *b = (struct base *)MakeLibrary(vectors, 0, 0, sizeof(struct base), 0); struct Resident *t; struct ExpansionBase *ex; struct BootNode *n;
    if (!b) Alert(AT_DeadEnd | AG_NoMemory | AO_DOSLib);
    b->dos.dl_lib.lib_Node.ln_Type = NT_LIBRARY; b->dos.dl_lib.lib_Node.ln_Name = (char *)libname; b->dos.dl_lib.lib_IdString = (APTR)libid;
    b->dos.dl_lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED; b->dos.dl_lib.lib_Version = 40; b->dos.dl_lib.lib_Revision = 100; b->dos.dl_lib.lib_OpenCnt = 1;
    b->dos.dl_Root = &b->root; b->gv[0] = GLOBALS;
    b->dos.dl_GV = b->gv; b->dos.dl_A2 = (LONG)b->gv; b->dos.dl_A5 = (LONG)bcpljsr; b->dos.dl_A6 = (LONG)bcplrts;
    bcplfill(b->gv, &b->dos); b->none.estr_Nums = &b->zero; b->none.estr_Strings = (STRPTR)&b->zero; b->dos.dl_Errors = &b->none;
    b->root.rn_CliList.mlh_Head = (struct MinNode *)&b->root.rn_CliList.mlh_Tail; b->root.rn_CliList.mlh_TailPred = (struct MinNode *)&b->root.rn_CliList.mlh_Head;
    b->dos.dl_UtilityBase = OpenLibrary("utility.library", 0); b->dos.dl_TimeReq = &b->time;
    if (OpenDevice("timer.device", UNIT_VBLANK, &b->time.tr_node, 0)) Alert(AT_DeadEnd | AG_OpenDev | AO_DOSLib | AO_TimerDev);
    if ((ex = (struct ExpansionBase *)OpenLibrary("expansion.library", 0))) {
        Forbid();
        if ((n = (struct BootNode *)RemHead(&ex->MountList))) b->root.rn_FileHandlerSegment = (BPTR)n->bn_DeviceNode;          /* CliInit() takes it from there */
        Permit(); CloseLibrary((struct Library *)ex);
    }
    AddLibrary(&b->dos.dl_lib);
    if (!(t = FindResident("shell")) || !o_bcplproc("Initial CLI", 0, MKBADDR(*(ULONG *)t->rt_Init), 3200, 0, &b->dos)) Alert(AT_DeadEnd | AG_ProcCreate | AO_DOSLib);
    RemTask(0);
}
#endif
