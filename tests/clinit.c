/* SPDX-License-Identifier: MPL-2.0 */
/* clinit.c - what CliInit() makes of a freshly started system. tests/clinit.py builds the Shell with this in it, instead of its call of CliInit(), and puts it into a ROM.
 * Writes down the system before and after the call, to Test:out.txt. With OURS it calls our own, from src/dos/cliinit.c. For emulators only. */
#include <dos/filehandler.h>
#include <libraries/expansionbase.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#define P(f, ...) do { ULONG a_[] = { 0, ##__VA_ARGS__ }; o = pr_(b, o, f, a_ + 1); } while (0)
static void putch_(void) { __asm volatile("move.b d0,(a3)+"); }
static char *pr_(struct Base *b, char *o, const char *f, ULONG *a) { RawDoFmt((STRPTR)f, a, (void (*)())putch_, o); while (*o) o++; return o; }
#ifndef POKE
#define POKE 0             /* flags of expansion.library to set, and in the upper byte to clear */
#endif
#ifndef RAW
#define RAW 0
#endif
#define L(x) ((ULONG)(x))
static char *bs_(struct Base *b, char *o, BSTR s) { UBYTE *p = BADDR(s); int i, n; if (!s) { P("none"); return o; } n = *p; *o++ = '\''; for (i = 1; i <= n; i++) *o++ = p[i] < 32 ? '~' : p[i]; *o++ = '\''; *o = 0; return o; }
static char *lk_(struct Base *b, char *o, BPTR l) { char t[200]; if (!l) { P("0"); return o; } if (NameFromLock(l, t, 200)) P("'%s'", L(t)); else P("a lock without a name, %ld", IoErr()); return o; }
static char *own_(struct Base *b, char *o, struct MsgPort *p) { if (!p) P("no port"); else if (p == &b->me->pr_MsgPort) P("my port"); else if (p->mp_SigTask && !((ULONG)p->mp_SigTask & 1)) P("port of '%s'", L(((struct Node *)p->mp_SigTask)->ln_Name)); else P("port ?"); return o; }
static char *fh_(struct Base *b, char *o, const char *n, BPTR h)
{
    struct FileHandle *f = BADDR(h); LONG i; UBYTE *t; P("  %s: ", L(n)); if (!h) { P("0\n"); return o; }
    o = own_(b, o, f->fh_Type); P(" port %ld buf %ld pos %ld end %ld", f->fh_Port ? 1 : 0, f->fh_Buf ? 1 : 0, f->fh_Pos, f->fh_End);
    if (f->fh_Buf && f->fh_End > 0 && f->fh_End < 300) { t = BADDR(f->fh_Buf); P(" \""); for (i = 0; i < f->fh_End; i++) { *o++ = t[i] < 32 ? '~' : t[i]; } *o = 0; P("\""); }
    if (f->fh_Type) { BPTR d; char t2[200]; if (f->fh_Type != (struct MsgPort *)b->me->pr_ConsoleTask) { if (NameFromFH(h, t2, 200)) P(" file '%s'", L(t2)); else P(" no name %ld", IoErr()); } (void)d; } P("\n"); return o;
}
static char *st_(struct Base *b, char *o, struct DosList *d)
{
    ULONG v = d->dol_misc.dol_handler.dol_Startup, *q; LONG i, n; struct FileSysStartupMsg *m = BADDR(v);
    { struct Segment *s; for (s = BADDR(((struct DosInfo *)BADDR(DOSBase->dl_Root->rn_Info))->di_NetHand); s; s = BADDR(s->seg_Next)) if (s->seg_Seg == d->dol_misc.dol_handler.dol_SegList) P(" code of %s", L(s->seg_Name + 1)); }
    if (v < 256) { P(" startup %ld", v); return o; }
    P(" unit %ld ", m->fssm_Unit); o = bs_(b, o, m->fssm_Device); P(" open flags %lx env", m->fssm_Flags); if ((q = BADDR(m->fssm_Environ))) { n = q[0]; for (i = 0; i <= n && i < 21; i++) P(" %lx", q[i]); } return o;
}
static char *state_(struct Base *b, char *o)
{
    struct Process *me = b->me; struct CommandLineInterface *c = BADDR(me->pr_CLI); struct RootNode *r = DOSBase->dl_Root; struct DosInfo *di = BADDR(r->rn_Info); struct DosList *d; struct Segment *s; ULONG *t; LONG i, err = me->pr_Result2; BPTR l;
    P(" process '%s' pri %ld number %ld stack %ld flags %lx window %lx err %ld home %ld args %ld exit %ld seglist %ld name '%s'\n", L(me->pr_Task.tc_Node.ln_Name), me->pr_Task.tc_Node.ln_Pri, me->pr_TaskNum, me->pr_StackSize, me->pr_Flags, L(me->pr_WindowPtr), err < 5000 && err >= 0 ? err : -1, me->pr_HomeDir != 0, me->pr_Arguments != 0, me->pr_ExitCode != 0, me->pr_SegList != 0, L(me->pr_Task.tc_Node.ln_Name));
    P("  current directory "); o = lk_(b, o, me->pr_CurrentDir); P(", console "); o = own_(b, o, me->pr_ConsoleTask); P(", file system "); o = own_(b, o, me->pr_FileSystemTask); P(", signals %lx, trap %ld\n", me->pr_Task.tc_SigRecvd & 0xf000, me->pr_Task.tc_TrapCode != ((struct ExecBase *)SysBase)->TaskTrapCode);
    o = fh_(b, o, "CIS", me->pr_CIS); o = fh_(b, o, "COS", me->pr_COS); o = fh_(b, o, "CES", me->pr_CES);
    if (!c) P("  no CLI\n"); else {
        P("  cli result2 %ld return %ld fail %ld interactive %ld background %ld stack %ld module %ld\n  set name ", c->cli_Result2 < 5000 && c->cli_Result2 >= 0 ? c->cli_Result2 : -1, c->cli_ReturnCode, c->cli_FailLevel, c->cli_Interactive, c->cli_Background, c->cli_DefaultStack, c->cli_Module != 0);
        o = bs_(b, o, c->cli_SetName); P(", command name "); o = bs_(b, o, c->cli_CommandName); P(", prompt "); o = bs_(b, o, c->cli_Prompt); P(", command file "); o = bs_(b, o, c->cli_CommandFile); P("\n  path:");
        for (l = c->cli_CommandDir, i = 0; l && i < 20; l = *(BPTR *)BADDR(l), i++) { P(" "); o = lk_(b, o, ((BPTR *)BADDR(l))[1]); } P("\n");
        o = fh_(b, o, "standard input", c->cli_StandardInput); o = fh_(b, o, "current input", c->cli_CurrentInput); o = fh_(b, o, "current output", c->cli_CurrentOutput); o = fh_(b, o, "standard output", c->cli_StandardOutput);
        P("  same: in %ld %ld out %ld %ld\n", c->cli_StandardInput == c->cli_CurrentInput, c->cli_StandardInput == me->pr_CIS, c->cli_StandardOutput == c->cli_CurrentOutput, c->cli_StandardOutput == me->pr_COS);
    }
    if (!r->rn_TaskArray) P(" no tasks"); else { t = BADDR(r->rn_TaskArray); P(" root: tasks %ld:", t[0]); for (i = 1; i <= t[0]; i++) P(" %ld", t[i] ? t[i] == L(&me->pr_MsgPort) ? 2 : 1 : 0); }
    P(" console seg %ld restart %ld file handler %ld shell %ld boot ", r->rn_ConsoleSegment != 0, r->rn_RestartSeg != 0, r->rn_FileHandlerSegment != 0, r->rn_ShellSegment != 0); o = own_(b, o, r->rn_BootProc); P(" flags %lx\n", r->rn_Flags);
    P(" lists: cli"); { struct MinNode *n; for (n = r->rn_CliList.mlh_Head; n->mln_Succ; n = n->mln_Succ) P(" %ld-%ld", ((LONG *)n)[2], ((LONG **)n)[3][0]); } P("\n");
    P(" intuition %ld utility %ld;", DOSBase->dl_IntuitionBase != 0, DOSBase->dl_UtilityBase != 0); P(" time %ld info %ld\n", r->rn_Time.ds_Days | r->rn_Time.ds_Minute | r->rn_Time.ds_Tick, di != 0); if (!di) goto noinfo;
    { struct { char *n; LONG v; } z[] = { "McName", di->di_McName, "Devices", di->di_Devices, "Handlers", di->di_Handlers }; for (i = 0; i < 3; i++) P(" %s %ld", L(z[i].n), z[i].v != 0); } { struct { struct SignalSemaphore *s; char *n; } z[] = { &di->di_DevLock, "DevLock", &di->di_EntryLock, "EntryLock", &di->di_DeleteLock, "DeleteLock" }; for (i = 0; i < 3; i++) P(" %s %ld %ld", L(z[i].n), z[i].s->ss_NestCount, z[i].s->ss_QueueCount); } P(" console seg %ld file handler seg %ld of the list\n", 0, 0);
    { struct Segment *q = BADDR(di->di_NetHand); for (; q; q = BADDR(q->seg_Next)) { P(" segment "); o = bs_(b, o, MKBADDR(q->seg_Name)); P(" console %ld file %ld shell %ld\n", q->seg_Seg == r->rn_ConsoleSegment, q->seg_Seg == r->rn_FileHandlerSegment, q->seg_Seg == r->rn_ShellSegment); } }
    if (RAW) { struct Segment *q = BADDR(di->di_NetHand); for (; q; q = BADDR(q->seg_Next)) { ULONG *w = BADDR(q->seg_Seg); struct Resident *z = (struct Resident *)FindResident(q->seg_Name + 1); P("  %s seg %lx: %lx %lx %lx %lx %lx %lx resident %lx init %lx", L(q->seg_Name + 1), L(w), w[-1], w[0], w[1], w[2], w[3], w[4], L(z), z ? L(z->rt_Init) : 0); if (z) P(" there %lx %lx %lx", ((ULONG *)z->rt_Init)[-1], ((ULONG *)z->rt_Init)[0], ((ULONG *)z->rt_Init)[1]); P("\n"); } { struct Resident **r_ = (struct Resident **)((struct ExecBase *)SysBase)->ResModules; for (; *r_; r_++) { if ((LONG)*r_ < 0) { r_ = (struct Resident **)((ULONG)*r_ & 0x7fffffff); r_--; continue; } P(" %s", L((*r_)->rt_Name)); } P("\n"); } }
    P(" resident:"); Forbid(); for (s = BADDR(di->di_NetHand); s; s = BADDR(s->seg_Next)) { P(" %ld:", s->seg_UC); o = bs_(b, o, MKBADDR(s->seg_Name)); P("%s", L(s->seg_Seg ? "" : "(no code)")); } P("\n");
    for (d = BADDR(di->di_DevInfo); d; d = BADDR(d->dol_Next)) { struct AssignList *a; Permit();
        P(" %ld ", d->dol_Type); o = bs_(b, o, d->dol_Name); P(" "); o = own_(b, o, d->dol_Task); P(" lock "); o = d->dol_Type == DLT_DEVICE || d->dol_Type == DLT_VOLUME ? (char *)(o[0] = d->dol_Lock ? '1' : '0', o[1] = 0, o + 1) : lk_(b, o, d->dol_Lock);
        if (d->dol_Type == DLT_DEVICE) { P(" stack %ld pri %ld startup %ld seg %ld gv %ld", d->dol_misc.dol_handler.dol_StackSize, d->dol_misc.dol_handler.dol_Priority, d->dol_misc.dol_handler.dol_Startup != 0, d->dol_misc.dol_handler.dol_SegList != 0, d->dol_misc.dol_handler.dol_GlobVec); P(" handler "); o = bs_(b, o, d->dol_misc.dol_handler.dol_Handler); o = st_(b, o, d); }
        if (d->dol_Type == DLT_LATE || d->dol_Type == DLT_NONBINDING) P(" to '%s'", L(d->dol_misc.dol_assign.dol_AssignName)); if (d->dol_Type == DLT_DIRECTORY) for (a = d->dol_misc.dol_assign.dol_List; a; a = a->al_Next) { P(" and "); o = lk_(b, o, a->al_Lock); } P("\n"); Forbid(); }
    Permit(); P(" tasks:"); Disable(); { struct Node *n; int k; struct List *w[] = { &((struct ExecBase *)SysBase)->TaskReady, &((struct ExecBase *)SysBase)->TaskWait }; for (k = 0; k < 2; k++) for (n = w[k]->lh_Head; n->ln_Succ; n = n->ln_Succ) P(" '%s' %ld %ld %ld;", L(n->ln_Name), n->ln_Type == NT_PROCESS, n->ln_Pri, n->ln_Type == NT_PROCESS ? ((struct Process *)n)->pr_StackSize : 0); } Enable(); P("\n");
noinfo:
    { struct ExpansionBase *E = (struct ExpansionBase *)OpenLibrary("expansion.library", 0); struct BootNode *n; P(" expansion flags %lx mount list:", E->Flags); for (n = (struct BootNode *)E->MountList.lh_Head; n->bn_Node.ln_Succ; n = (struct BootNode *)n->bn_Node.ln_Succ) { P(" %ld %ld %lx ", n->bn_Node.ln_Type, n->bn_Node.ln_Pri, n->bn_Flags); o = bs_(b, o, ((struct DeviceNode *)n->bn_DeviceNode)->dn_Name); P(" handler %ld;", ((struct DeviceNode *)n->bn_DeviceNode)->dn_Task != 0); } P("\n"); }
    { struct IntuitionBase *I = (struct IntuitionBase *)OpenLibrary("intuition.library", 0); struct Screen *z; P(" screens:"); if (I) { Forbid(); for (z = I->FirstScreen; z; z = z->NextScreen) { struct Window *w; P(" '%s'", L(z->Title ? (char *)z->Title : "-")); for (w = z->FirstWindow; w; w = w->NextWindow) P(" window '%s' %ld %ld %ld %ld flags %lx", L(w->Title ? (char *)w->Title : "-"), w->LeftEdge, w->TopEdge, w->Width, w->Height, w->Flags); } Permit(); } P("\n"); }
    me->pr_Result2 = err; return o;
}
LONG o_CliInit(struct DosPacket *d, struct DosLibrary *dos);
static LONG clinit(struct Base *b)
{
    char *m = AllocVec(60000, MEMF_ANY | MEMF_CLEAR), *o = m; LONG r, e; BPTR f; APTR w = b->me->pr_WindowPtr; struct CommandLineInterface *c = BADDR(b->me->pr_CLI); BPTR in, cur, out; (void)in;
    char *raw_; if (RAW) { ULONG *q; LONG i; P("root %lx:", L(DOSBase->dl_Root)); for (q = (ULONG *)DOSBase->dl_Root, i = 0; i < 16; i++) P(" %lx", q[i]); P("\ndosbase %lx size %ld:", L(DOSBase), ((struct Library *)DOSBase)->lib_PosSize); for (q = (ULONG *)((char *)DOSBase + 34), i = 0; i < 14; i++) P(" %lx", q[i]); P("\nprocess %lx:", L(b->me)); for (q = (ULONG *)b->me, i = 0; i < 57; i++) P(" %lx", q[i]); P("\nprocess user %lx\n", L(b->me->pr_Task.tc_UserData)); raw_ = o; o += 2000; }
    P("dos.library %ld.%ld\nbefore\n", ((struct Library *)DOSBase)->lib_Version, ((struct Library *)DOSBase)->lib_Revision); o = state_(b, o); { struct ExpansionBase *E = (struct ExpansionBase *)OpenLibrary("expansion.library", 0); E->Flags = (E->Flags | (POKE & 255)) & ~(POKE >> 8); } if (POKE >> 16) { struct ExpansionBase *E = (struct ExpansionBase *)OpenLibrary("expansion.library", 0); struct BootNode *n; for (n = (struct BootNode *)E->MountList.lh_Head; n->bn_Node.ln_Succ; n = (struct BootNode *)n->bn_Node.ln_Succ) { struct DeviceNode *v = n->bn_DeviceNode; UBYTE *s = BADDR(v->dn_Name);
        if (POKE & 0x10000 && s[0] == 7) s[7] = '0'; if (POKE & 0x20000) n->bn_Flags = 0; if (POKE & 0x40000 && s[0] == 3) { s[1] = 'R'; s[2] = 'A'; s[3] = 'M'; } if (POKE & 0x80000 && s[0] == 7) v->dn_SegList = 0, v->dn_Handler = 0; if (POKE & 0x100000) v->dn_Startup = 0; } }     /* the same name twice, no STARTPROC, DF0 called RAM, no handler, no startup message */
    SetIoErr(77);
#ifdef OURS
    r = o_CliInit(NULL, DOSBase); e = IoErr();
#else
    r = CliInit(NULL); e = IoErr();
#endif
    if (RAW) { struct DosList *d; o = raw_; for (d = BADDR(((struct DosInfo *)BADDR(DOSBase->dl_Root->rn_Info))->di_DevInfo); d; d = BADDR(d->dol_Next)) { P("node %lx bptr %lx ", L(d), MKBADDR(d)); o = bs_(b, o, d->dol_Name); P("\n"); } }
    P("returns %lx err %ld%s\nafter\n", r, e < 5000 && e >= 0 ? e : -1, L(e == L(b->me) ? " (my process)" : "")); o = state_(b, o); (void)cur; (void)out; (void)c;
    b->me->pr_WindowPtr = (APTR)-1; if (!(f = Open("Test:out.txt", MODE_NEWFILE))) f = Open(":out.txt", MODE_NEWFILE); if (f) { if (b->me->pr_COS) { Write(b->me->pr_COS, "x", 1); P("written to the console\n"); o = state_(b, o); } P("\nended\n"); if (RAW) Write(f, m, 4000), Seek(f, 0, OFFSET_END); Write(f, m, o - m); Close(f); } b->me->pr_WindowPtr = w; FreeVec(m); SetIoErr(e); return r;
}
