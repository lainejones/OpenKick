/* SPDX-License-Identifier: MPL-2.0 */
/* dosproc GROUP... - how processes, commands and Shells are started and end. Prints no addresses, only what they point to, so that 3.1's answers can be compared
 * with ours (tests/dostest.py runs it). Groups: kid kidcli kidend kidbad crproc runcmd sysraw sysinit newcli runpkt sysreal pspeed */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
extern struct ExecBase *SysBase;
#define ERRNAME (fnerr == (LONG)pp ? "the packet" : L(fnerr))
static ULONG *volatile zero;
static struct Process *me; static struct CommandLineInterface *mycli;
static BPTR in, out, dir1, dir2;
#define SAY(...) do { printf(__VA_ARGS__); fflush(stdout); } while (0)
#define T(a, b) (t->ti_Tag = (a), t++->ti_Data = (ULONG)(b))
typedef struct FileHandle FH;

/* ---- the child: keeps its registers, its stack and its struct Process; waits until we have looked ---- */
ULONG kr[16], ks[6], kidrc, kidgo; struct Process pcopy; struct Task *parent, *kidtask;
extern void kid(void), prog(void), ender(void);
__asm("_kid: movem.l d0-d7/a0-a7,_kr\n move.l (sp),_ks\n move.l 4(sp),_ks+4\n move.l 8(sp),_ks+8\n move.l 12(sp),_ks+12\n movem.l d2-d7/a2-a6,-(sp)\n move.l 4.w,a6\n move.l 276(a6),a0\n move.l a0,_kidtask\n lea _pcopy,a1\n moveq #56,d0\n1: move.l (a0)+,(a1)+\n dbf d0,1b\n"
      " move.l _parent,a1\n move.l #0x4000,d0\n jsr -324(a6)\n move.l #0x8000,d0\n jsr -318(a6)\n movem.l (sp)+,d2-d7/a2-a6\n move.l _kidrc,d0\n rts\n"
      "_prog: movem.l d0-d7/a0-a7,_kr\n move.l (sp),_ks\n move.l 4(sp),_ks+4\n move.l 8(sp),_ks+8\n move.l 12(sp),_ks+12\n move.l 4.w,a6\n move.l 276(a6),a0\n lea _pcopy,a1\n moveq #56,d0\n1: move.l (a0)+,(a1)+\n dbf d0,1b\n"
      " movem.l d2-d7/a2-a6,-(sp)\n jsr _inside\n movem.l (sp)+,d2-d7/a2-a6\n move.l _kidrc,d0\n moveq #11,d2\n moveq #12,d3\n moveq #17,d7\n move.l d2,a2\n move.l d3,a5\n rts\n"
      "_ender: movem.l d0-d7/a0-a7,_kr\n move.l (sp),_ks\n movem.l d2-d7/a2-a6,-(sp)\n move.l 4.w,a6\n move.l 276(a6),a0\n lea _pcopy,a1\n moveq #56,d0\n1: move.l (a0)+,(a1)+\n dbf d0,1b\n move.l _parent,a1\n move.l #0x4000,d0\n jsr -324(a6)\n move.l #0x8000,d0\n jsr -318(a6)\n movem.l (sp)+,d2-d7/a2-a6\n moveq #99,d0\n rts\n");
static void (*insidef)(void);
void inside(void) { if (insidef) insidef(); }
#define look() Wait(SIGBREAKF_CTRL_E)
#define leave() (Signal(kidtask, SIGBREAKF_CTRL_F), Delay(3))

/* ---- names for what a long may be ---- */
static struct DosPacket pk; static struct Process *thecaller; static struct { char *n; ULONG v; } known[40]; static int nknown;
static void K(char *n, ULONG v) { if (v && nknown < 40) { known[nknown].n = n; known[nknown++].v = v; } }
static char *L(ULONG v)
{
    static char b[6][60]; static int n; char *s = b[n++ % 6]; int i;
    if (v < 0x8000 || v > 0xffff8000) { sprintf(s, "%ld", v); return s; }
    for (i = nknown - 1; i >= 0; i--) if (known[i].v == v) return known[i].n; else if (known[i].v == v * 4 && v < 0x40000000) { sprintf(s, "bptr %s", known[i].n); return s; } else if (known[i].v * 4 == v && known[i].v < 0x40000000) { sprintf(s, "adr %s", known[i].n); return s; }
    if (thecaller && v >= (ULONG)thecaller && v < (ULONG)thecaller + sizeof(struct Process)) { sprintf(s, "caller+%ld", v - (ULONG)thecaller); return s; }
    if (v >= (ULONG)kidtask && v < (ULONG)kidtask + sizeof(struct Process)) { sprintf(s, "kid+%ld", v - (ULONG)kidtask); return s; }
    if (kidtask && v >= (ULONG)kidtask->tc_SPLower && v <= (ULONG)kidtask->tc_SPUpper) { sprintf(s, "stack"); return s; }
    return TypeOfMem((APTR)v) ? "ptr" : v < 0x40000000 && TypeOfMem((APTR)(v * 4)) ? "bptr" : v >= 0xf80000 && v < 0x1000000 ? "rom" : v < 0x40000000 && v * 4 >= 0xf80000 && v * 4 < 0x1000000 ? "brom" : "?";
}
static char *fh(BPTR h) { static char b[4][40]; static int n; char *s = b[n++ % 4]; FH *f = BADDR(h); if (!h || h == in || h == out || h == me->pr_CIS || h == me->pr_COS) return L(h); if (h < 0 || h > 0x3fffffff || !TypeOfMem(f) || (f->fh_Type && !TypeOfMem(f->fh_Type))) return L(h); { char *q = L(h); if (h == pk.dp_Arg1 && h == pk.dp_Arg4) return "arg1=4"; if (h == pk.dp_Arg1) return "arg1"; if (strcmp(q, "bptr")) return q; } sprintf(s, !f->fh_Type ? "NIL" : f->fh_Type == ((FH *)BADDR(out))->fh_Type ? "file" : "other"); if (f->fh_Port) strcat(s, "(int)"); return s; }
static char *lock(BPTR l) { static char b[4][300]; static int n; char *s = b[n++ % 4]; if (!l || l == dir1 || l == dir2 || l == me->pr_CurrentDir || l == me->pr_HomeDir) return L(l); if (!NameFromLock(l, s, 200)) return "bad"; return s; }
static void bs(char *n, BSTR b) { UBYTE *s = BADDR(b); int i; printf(" %s", n); if (!s) { printf("=none"); return; } printf("=\"%s", s[0] > 200 ? "???" : ""); if (s[0] <= 200) for (i = 1; i <= s[0]; i++) putchar(s[i] < 32 ? '.' : s[i]); printf("\""); }
static void showcli(struct CommandLineInterface *c, struct Process *p)
{
    BPTR *q;
    printf("  cli: res2 %ld rc %ld fail %ld int %ld back %ld stack %ld module %s\n  ", c->cli_Result2, c->cli_ReturnCode, c->cli_FailLevel, c->cli_Interactive, c->cli_Background, c->cli_DefaultStack, L(c->cli_Module)); bs("set", c->cli_SetName); bs("command", c->cli_CommandName); bs("prompt", c->cli_Prompt); bs("file", c->cli_CommandFile);
    printf("\n   std in %s cur in %s cur out %s std out %s, the same as the process: %d %d path", fh(c->cli_StandardInput), fh(c->cli_CurrentInput), fh(c->cli_CurrentOutput), fh(c->cli_StandardOutput), c->cli_StandardInput == p->pr_CIS, c->cli_StandardOutput == p->pr_COS);
    for (q = BADDR(c->cli_CommandDir); q; q = BADDR(q[0])) printf(" %s/%ld", lock(q[1]), q[-1]); printf("\n");
}
static void showproc(struct Process *p, struct Process *c)      /* c: the copy from the start */
{
    ULONG up = (ULONG)c->pr_Task.tc_SPUpper; struct Node *n; int i, k = 0; ULONG *s = BADDR(c->pr_SegList); struct Task *t = &c->pr_Task;
    printf("  \"%s\" pri %d type %d flags %x stack %ld, says %ld, base %ld, a7 %ld, return %ld\n", t->tc_Node.ln_Name, t->tc_Node.ln_Pri, t->tc_Node.ln_Type, t->tc_Flags & 0xf0, up - (ULONG)t->tc_SPLower, c->pr_StackSize, (ULONG)BADDR(c->pr_StackBase) - up, kr[15] - up, c->pr_ReturnAddr ? (ULONG)c->pr_ReturnAddr - up : 1);
    printf("  on the stack: %s %s; regs", ks[0] ? "code" : "0", L(ks[1])); for (i = 0; i < 15; i++) printf(" %c%d=%s", i < 8 ? 'd' : 'a', i & 7, L(kr[i])); printf("\n");
    printf("  segs"); if (s) for (i = 0; i <= (s[0] > 4 ? s[0] : 4) && i < 7; i++) printf(" %s", L(s[i])); printf(" gv %d num %ld res2 %ld dir %s home %s\n", c->pr_GlobVec == DOSBase->dl_GV, c->pr_TaskNum, c->pr_Result2, lock(c->pr_CurrentDir), lock(c->pr_HomeDir));
    printf("  in %s out %s err %s con %s fs %s win %s wait %s flags %lx exit %s %s private %lx cli %d\n", fh(c->pr_CIS), fh(c->pr_COS), fh(c->pr_CES), L((ULONG)c->pr_ConsoleTask), L((ULONG)c->pr_FileSystemTask), L((ULONG)c->pr_WindowPtr), L((ULONG)c->pr_PktWait), c->pr_Flags, L((ULONG)c->pr_ExitCode), L(c->pr_ExitData), c->pr_ShellPrivate, c->pr_CLI != 0);
    printf("  args %s", c->pr_Arguments ? "\"" : "none"); if (c->pr_Arguments) printf("%s\"%s", c->pr_Arguments, (ULONG)c->pr_Arguments == kr[8] ? " as in a0" : ""); printf(" vars"); if (p->pr_LocalVars.mlh_Head) for (n = (struct Node *)p->pr_LocalVars.mlh_Head; n->ln_Succ; n = n->ln_Succ) printf(" %s:%d", n->ln_Name, n->ln_Type);
    if (p != me) { for (n = t->tc_MemEntry.lh_Head; n && n != (struct Node *)&p->pr_Task.tc_MemEntry.lh_Tail && n->ln_Succ && k < 5; n = n->ln_Succ) k++; printf("; memory lists %d; trap %s exc %d user %s sig %lx port %d %d %s %s\n", k, L((ULONG)t->tc_TrapCode), t->tc_ExceptCode == SysBase->TaskExceptCode, L((ULONG)t->tc_UserData), t->tc_SigAlloc, c->pr_MsgPort.mp_Flags, c->pr_MsgPort.mp_SigBit, L((ULONG)c->pr_MsgPort.mp_SigTask), c->pr_MsgPort.mp_Node.ln_Name ? "named" : "no name"); } else { printf(" list %s at 0 %lx; lists of memory %s; trap %s\n", L((ULONG)t->tc_MemEntry.lh_Head), *zero, t->tc_MemEntry.lh_Head->ln_Succ ? "some" : "none", L((ULONG)t->tc_TrapCode)); }
    if (p != me && c->pr_CLI) showcli(BADDR(c->pr_CLI), c);
    fflush(stdout);
}
static LONG room(void) { return AvailMem(MEMF_ANY); }
static struct TagItem tags[20];
static int once;     /* or twice: the second one counts for the memory */
static void go(char *what)
{
    struct Process *p; LONG e, m; int r;
    for (r = once; r < 2; r++) {
        m = room(); kidtask = 0; SetIoErr(77); p = CreateNewProc(tags); e = IoErr();
        if (r) { printf("%s: %s err %ld\n", what, p ? "yes" : "no", e); }
        if (p) { look(); if (r) showproc(p, &pcopy); leave(); }
    }
    Delay(2); m -= room(); if (m) printf("  %ld bytes lost\n", m); fflush(stdout);
}
#define TAGS(x) do { struct TagItem *t = tags; T(NP_Entry, kid); x; t->ti_Tag = TAG_DONE; } while (0)
#define KID(w, x) do { TAGS(x); go(w); } while (0)
static ULONG segbuf[20]; static BPTR seg;
static BPTR mkseg(void *code) { ULONG *s = AllocVec(40, MEMF_PUBLIC | MEMF_CLEAR); s = (ULONG *)(((ULONG)s + 3) & ~3); s[0] = 24; s[1] = 0; s[2] = 0x4e714ef9; s[3] = (ULONG)code; CacheClearU(); return MKBADDR(s + 1); }
static void setup(void)
{
    BPTR l; if ((l = CreateDir("RAM:one"))) UnLock(l); if ((l = CreateDir("RAM:two"))) UnLock(l); in = Open("RAM:in", MODE_NEWFILE); Write(in, "first\nsecond\n", 13); Seek(in, 0, -1); out = Open("RAM:out", MODE_NEWFILE); dir1 = Lock("RAM:one", -2); dir2 = Lock("RAM:two", -2);
    seg = mkseg(kid); me->pr_WindowPtr = (APTR)-1;
    K("me", (ULONG)me); K("in", in); K("out", out); K("dir1", dir1); K("dir2", dir2); K("my dir", me->pr_CurrentDir); K("my home", me->pr_HomeDir); K("my in", me->pr_CIS); K("my out", me->pr_COS); K("my con", (ULONG)me->pr_ConsoleTask); K("my fs", (ULONG)me->pr_FileSystemTask); K("dos", (ULONG)DOSBase); K("sys", (ULONG)SysBase); K("gv", (ULONG)DOSBase->dl_GV);
    K("seg", seg); K("ender", (ULONG)ender); K("kid", (ULONG)kid); K("my cli", me->pr_CLI); K("my trap", (ULONG)me->pr_Task.tc_TrapCode); K("exec's trap", (ULONG)SysBase->TaskTrapCode); K("my port", (ULONG)&me->pr_MsgPort);
}
static void kids(void)
{
    static LONG st[] = { 0, 1, 100, 999, 1000, 1601, 3999, 4001, 5002, 20000 }; int i; static UBYTE none[1];
    KID("plain", ;); for (i = 0; i < 10; i++) { char b[30]; sprintf(b, "stack %ld", st[i]); if (st[i] < 400) { TAGS(T(NP_StackSize, st[i])); continue; } KID(b, T(NP_StackSize, st[i])); }
    KID("name, priority", T(NP_Name, "Child"); T(NP_Priority, 3)); KID("name 0", T(NP_Name, 0)); KID("empty name", T(NP_Name, none)); KID("priority too large", T(NP_Priority, 300)); SetTaskPri((struct Task *)me, 1); KID("my priority is 1", ;); SetTaskPri((struct Task *)me, 0);
    KID("in and out, not closed", T(NP_Input, in); T(NP_Output, out); T(NP_CloseInput, 0); T(NP_CloseOutput, 0)); KID("in and out 0", T(NP_Input, 0); T(NP_Output, 0)); KID("in and out 0, not closed", T(NP_Input, 0); T(NP_Output, 0); T(NP_CloseInput, 0); T(NP_CloseOutput, 0)); KID("not closed", T(NP_CloseInput, 0); T(NP_CloseOutput, 0)); { TAGS(;); }
    KID("error", T(NP_Error, out)); KID("directories 0", T(NP_CurrentDir, 0); T(NP_HomeDir, 0)); KID("home 0", T(NP_HomeDir, 0)); { BPTR a = me->pr_HomeDir, b = me->pr_CurrentDir; me->pr_HomeDir = dir2; me->pr_CurrentDir = dir1; KID("other directories", ;); me->pr_HomeDir = 0; me->pr_CurrentDir = 0; KID("mine are 0", ;); me->pr_HomeDir = a; me->pr_CurrentDir = b; }
    KID("window, console", T(NP_WindowPtr, 0); T(NP_ConsoleTask, 0)); me->pr_WindowPtr = 0; KID("window 0 of mine", ;); me->pr_WindowPtr = (APTR)me; KID("a window of mine", ;); me->pr_WindowPtr = (APTR)-1; { BPTR a = me->pr_CES; me->pr_CES = out; KID("error of mine", ;); me->pr_CES = a; }
    SetVar("vb", "two", -1, GVF_LOCAL_ONLY); SetVar("va", "one", -1, GVF_LOCAL_ONLY); SetVar("al", "alias", -1, GVF_LOCAL_ONLY | LV_ALIAS); { struct LocalVar *v = FindVar("va", LV_VAR); v->lv_Node.ln_Type |= 0x80; KID("variables", ;); v->lv_Node.ln_Type &= 0x7f; } KID("no variables", T(NP_CopyVars, 0)); DeleteVar("va", GVF_LOCAL_ONLY); DeleteVar("vb", GVF_LOCAL_ONLY); DeleteVar("al", GVF_LOCAL_ONLY | LV_ALIAS);
    KID("arguments", T(NP_Arguments, "a b\n")); KID("arguments with an input", T(NP_Arguments, "hello you\n"); T(NP_Input, in); T(NP_CloseInput, 0)); { FH *f = BADDR(in); printf("  the input has buf %d pos %ld end %ld\n", f->fh_Buf != 0, f->fh_Pos, f->fh_End); } KID("no arguments", T(NP_Arguments, none)); KID("arguments 0", T(NP_Arguments, 0));
    KID("notify, synchronous", T(NP_NotifyOnDeath, 1); T(NP_Synchronous, 0)); KID("path, no cli", T(NP_Path, 0)); KID("command name, no cli", T(NP_CommandName, "Fred"));
}
static void kidcli(void)
{
    KID("cli", T(NP_Cli, 1)); KID("command name", T(NP_Cli, 1); T(NP_CommandName, "Fred")); KID("stack", T(NP_Cli, 1); T(NP_StackSize, 9000)); KID("path 0", T(NP_Cli, 1); T(NP_Path, 0)); KID("handles", T(NP_Cli, 1); T(NP_Input, in); T(NP_Output, out); T(NP_CloseInput, 0); T(NP_CloseOutput, 0)); KID("lengths", T(NP_Cli, 1); T(ADO_DirLen, 200); T(ADO_CommNameLen, 20); T(ADO_CommFileLen, 30); T(ADO_PromptLen, 100)); KID("arguments", T(NP_Cli, 1); T(NP_Arguments, "x y\n")); once = 1; KID("a directory", T(NP_Cli, 1); T(NP_CurrentDir, DupLock(dir1))); once = 0; KID("directory 0", T(NP_Cli, 1); T(NP_CurrentDir, 0)); KID("a stack", T(NP_Cli, 1); T(NP_StackSize, 3202)); { struct TagItem *t = tags; T(NP_Seglist, seg); T(NP_Cli, 1); T(NP_FreeSeglist, 0); T(TAG_DONE, 0); go("a seglist"); }
    { ULONG a[2], b[2]; ULONG *x = (ULONG *)(((ULONG)a + 3) & ~3), *y = (ULONG *)(((ULONG)b + 3) & ~3); BPTR old = mycli->cli_CommandDir; x[0] = MKBADDR(y); x[1] = dir1; y[0] = 0; y[1] = dir2; mycli->cli_CommandDir = MKBADDR(x); KID("a path", T(NP_Cli, 1)); KID("a path, no cli", ;); mycli->cli_CommandDir = old; }
    { LONG f = mycli->cli_FailLevel, s = mycli->cli_DefaultStack; char b[100], d[100]; GetPrompt(b, 100); GetCurrentDirName(d, 100); mycli->cli_FailLevel = 33; mycli->cli_DefaultStack = 2222; SetPrompt("Hi> "); SetCurrentDirName("where"); SetProgramName("what"); KID("mine changed", T(NP_Cli, 1)); mycli->cli_FailLevel = f; mycli->cli_DefaultStack = s; SetPrompt(b); SetCurrentDirName(d); }
    { BPTR c = me->pr_CLI; me->pr_CLI = 0; KID("I have none", T(NP_Cli, 1)); me->pr_CLI = c; }
}
/* ---- the end ---- */
static void endwith(char *what)
{
    struct Process *p; LONG m; int r; BPTR a, b;
    for (r = 0; r < 2; r++) { Delay(2); m = room(); if (!(p = CreateNewProc(tags))) { printf("%s: no err %ld\n", what, IoErr()); return; } look(); Signal(kidtask, SIGBREAKF_CTRL_F); look(); a = 0;
        if (r) { printf("%s:\n  code: d0 %s d1 %s a7 %ld", what, L(kr[0]), L(kr[1]), kr[15] - (ULONG)pcopy.pr_Task.tc_SPUpper); { int i; for (i = 2; i < 15; i++) printf(" %s", L(kr[i])); } printf("\n  in %s out %s err %s dir %s home %s cli %d args %d vars %d flags %lx\n", fh(pcopy.pr_CIS), fh(pcopy.pr_COS), fh(pcopy.pr_CES), lock(pcopy.pr_CurrentDir), lock(pcopy.pr_HomeDir), pcopy.pr_CLI != 0, pcopy.pr_Arguments != 0, p->pr_LocalVars.mlh_Head != (struct MinNode *)&p->pr_LocalVars.mlh_Tail, pcopy.pr_Flags); } leave(); Delay(2); }
    m -= room(); if (m) printf("  %ld bytes lost\n", m); fflush(stdout); (void)b;
}
static void kidend(void)
{
    LONG m; struct Process *p; int i;
    kidrc = 42; TAGS(T(NP_ExitCode, ender); T(NP_ExitData, 1234)); endwith("exit code"); TAGS(T(NP_ExitCode, ender); T(NP_Cli, 1); T(NP_Arguments, "abc\n"); T(NP_Output, out); T(NP_CloseOutput, 0)); endwith("with a cli"); kidrc = 0;
    for (i = 0; i < 2; i++) { BPTR s = mkseg(kid); m = room(); kidtask = 0; { struct TagItem *t = tags; T(NP_Seglist, s); T(NP_FreeSeglist, i); T(TAG_DONE, 0); } SetIoErr(5); p = CreateNewProc(tags); printf("seglist, free %d: %d err %ld\n", i, p != 0, IoErr()); if (!p) break; look(); K("s", s); showproc(p, &pcopy); nknown--; leave(); printf("  freed %ld\n", room() - m); if (!i) UnLoadSeg(s); }
    for (i = 0; i < 2; i++) { FH *f; BPTR a = DupLock(dir1), b = DupLock(dir2), c = Open("NIL:", MODE_NEWFILE), d = Open("NIL:", MODE_NEWFILE), e = Open("NIL:", MODE_NEWFILE); m = room(); TAGS(T(NP_CurrentDir, a); T(NP_HomeDir, b); T(NP_Input, c); T(NP_Output, d); T(NP_Error, e); if (i) T(NP_CloseError, 1)); K("a", a); K("b", b); p = CreateNewProc(tags); look(); showproc(p, &pcopy); nknown -= 2; leave(); printf("  all of its own, error closed %d: freed %ld\n", i, room() - m); (void)f; if (!i) Close(e); }
    { FH *f; for (i = 0; i < 2; i++) { BPTR c = Open("NIL:", MODE_NEWFILE); m = room(); TAGS(T(NP_Input, c); T(NP_Output, c); T(NP_CloseOutput, 0)); p = CreateNewProc(tags); look(); leave(); } printf("both the same: %ld\n", m - room()); (void)f; }
    /* the child changes its directory, its input: which one is freed? */
}
static void kidbad(void)
{
    BPTR a, b, c, d, s; struct TagItem *t; LONG m; int k;
    m = room(); t = tags; T(TAG_DONE, 0); /* nothing to run, seglist 0, entry 0: 3.1 jumps to 0 */
    KID("both", T(NP_Seglist, seg)); { t = tags; T(NP_Seglist, seg); T(NP_Entry, kid); T(TAG_DONE, 0); go("both, the other order"); }
    a = DupLock(dir1); b = DupLock(dir2); c = Open("NIL:", MODE_NEWFILE); d = Open("NIL:", MODE_NEWFILE); s = mkseg(kid);
    for (k = 0; k < 5; k++) { m = room(); TAGS(T(NP_StackSize, 0x10000000); if (k == 1) { T(NP_CurrentDir, a); T(NP_HomeDir, b); } if (k == 2) { T(NP_Input, c); T(NP_Output, d); } if (k == 3) T(NP_Cli, 1); if (k == 4) { tags[0].ti_Tag = NP_Seglist; tags[0].ti_Data = s; T(NP_FreeSeglist, 1); }); SetIoErr(5); printf("no memory %d: %d", k, CreateNewProc(tags) != 0); printf(" err %ld, freed %ld\n", IoErr(), room() - m); }
}
/* ---- CreateProc() ---- */
static void crproc(void)
{
    static struct { char *n; LONG pri, st; } c[] = { { "One", 0, 4000 }, { "Two", 5, 4001 }, { "Three", -3, 700 }, { "Four", 2, 10000 }, { 0 } }; int i, r; LONG m, e; struct MsgPort *p;
    for (i = 0; c[i].n; i++) for (r = 0; r < 2; r++) { m = room(); SetIoErr(5); p = CreateProc(c[i].n, c[i].pri, seg, c[i].st); e = IoErr(); if (!p) { printf("no %ld\n", e); continue; } look(); if (r) { printf("CreateProc: %s err %ld\n", L((ULONG)p), e); showproc((struct Process *)((char *)p - sizeof(struct Task)), &pcopy); } leave(); if (r && (m -= room())) printf("  %ld bytes lost\n", m); }
    SetIoErr(5); printf("no memory: %d", CreateProc("Bad", 0, seg, 0x10000000) != 0); printf(" err %ld\n", IoErr());
}
/* ---- RunCommand() and Exit() ---- */
static BPTR pseg; static FH fcopy; static UBYTE fbuf[40]; static LONG exitwith; static LONG got[4]; static UBYTE line[80];
static void in_look(void) { FH *f = BADDR(Input()); fcopy = *f; if (f->fh_Buf) memcpy(fbuf, BADDR(f->fh_Buf), 40); }
static void in_read(void) { UBYTE *s; in_look(); s = FGets(Input(), line, 70); got[0] = s != 0; if (!s) line[0] = 0; }
static void in_past(void) { int i; UBYTE *s, l[80]; in_look(); line[0] = 0; for (i = 0; i < 2; i++) { s = FGets(Input(), l, 60); got[0] = s != 0; if (s) strcat(line, l); } }
static struct MemList *mine_; static void in_mem(void) { struct { struct Node n; UWORD c; struct MemEntry e[1]; } w; struct Task *t = FindTask(0); w.c = 1; w.e[0].me_Reqs = MEMF_CLEAR; w.e[0].me_Length = 30000; got[0] = 0; mine_ = AllocEntry((struct MemList *)&w); AddHead(&t->tc_MemEntry, &mine_->ml_Node); }
static void in_exit(void) { in_look(); Exit(exitwith); }
static void in_again(void) { insidef = in_exit; kidrc = 3; got[1] = RunCommand(pseg, 4000, "inner\n", 6); got[2] = IoErr(); kidrc = 8; }
static LONG preserved(BPTR s, LONG st, char *a, LONG n) { register LONG d1 __asm("d1") = s; register LONG d2 __asm("d2") = st; register char *d3 __asm("d3") = a; register LONG d4 __asm("d4") = n; register struct DosLibrary *a6 __asm("a6") = DOSBase; register LONG d0 __asm("d0"); __asm volatile("movem.l d2-d7/a2-a6,-(sp)\n jsr a6@(-504:W)\n movem.l (sp)+,d2-d7/a2-a6" : "=r"(d0), "+r"(d1) : "r"(d2), "r"(d3), "r"(d4), "r"(a6) : "a0", "a1", "cc", "memory"); return d0; }
static void rc(char *what, void (*f)(void), LONG st, char *a, LONG n)
{
    LONG r, e, m; int k; APTR lo = me->pr_Task.tc_SPLower, up = me->pr_Task.tc_SPUpper; APTR ret = me->pr_ReturnAddr; ULONG ss = me->pr_StackSize; APTR ar = me->pr_Arguments; BPTR sb = me->pr_StackBase; FH *f0;
    for (k = 0; k < 2; k++) { insidef = f; got[0] = got[1] = got[2] = -9; memset(&fcopy, 0, sizeof(fcopy)); memset(fbuf, 0, 40); memset(line, 0, 80); m = room(); SetIoErr(7); K("the arguments", (ULONG)a); r = preserved(pseg, st, a, n); e = IoErr(); nknown--; m -= room(); }
    printf("%s: %ld err %ld\n", what, r, e); K("the arguments", (ULONG)a); K("upper", (ULONG)pcopy.pr_Task.tc_SPUpper); showproc(me, &pcopy); nknown -= 2; printf("  its input: port %s buf %d pos %ld end %ld \"", L((ULONG)fcopy.fh_Port), fcopy.fh_Buf != 0, fcopy.fh_Pos, fcopy.fh_End); for (k = 0; k < 40 && k < fcopy.fh_End; k++) putchar(fbuf[k] < 32 ? '.' : fbuf[k]); printf("\" read %ld \"", got[0]); for (k = 0; line[k]; k++) putchar(line[k] < 32 ? '.' : line[k]); printf("\" inner %ld %ld\n", got[1], got[2]);
    f0 = BADDR(Input()); printf("  after: buf %d pos %ld end %ld; back as before: %d %d %d %d %d\n", f0->fh_Buf != 0, f0->fh_Pos, f0->fh_End, lo == me->pr_Task.tc_SPLower && up == me->pr_Task.tc_SPUpper, ret == me->pr_ReturnAddr, ss == me->pr_StackSize, ar == me->pr_Arguments, sb == me->pr_StackBase); if (m) printf("  %ld bytes lost\n", m); fflush(stdout);
}
static void runcmd(void)
{
    BPTR old, nil = Open("NIL:", MODE_NEWFILE), f = Open("RAM:in2", MODE_NEWFILE); LONG c; static UBYTE none[1], big[600]; int i;
    Write(f, "from the file\nmore\n", 19); Close(f); f = Open("RAM:in2", MODE_OLDFILE); pseg = mkseg(prog); K("pseg", pseg); old = SelectInput(nil); kidrc = 5;
    rc("plain", in_look, 4000, "hello\n", 6); rc("reads", in_read, 4000, "hello\n", 6); rc("reads nothing", in_read, 4000, "\n", 1); rc("no arguments", in_look, 4000, none, 0); rc("large stack", in_look, 20000, "x\n", 2); rc("small stack", in_look, 1000, "x\n", 2); rc("half of it", in_look, 4000, "hello\n", 3);
    exitwith = 21; rc("Exit()", in_exit, 4000, "bye\n", 4); exitwith = -1; rc("Exit(-1)", in_exit, 4000, "bye\n", 4); exitwith = 0; rc("one in the other", in_again, 6000, "outer\n", 6); kidrc = -7; rc("returns -7", 0, 4000, "x\n", 2); kidrc = 5;
    printf("no memory %ld", RunCommand(pseg, 0x10000000, "x\n", 2)); printf(" err %ld\n", IoErr()); 
    SelectInput(f); rc("from a file", in_look, 4000, "hello\n", 6); rc("reads", in_read, 4000, "hello\n", 6); Seek(f, 0, -1); c = FGetC(f); printf("read %ld\n", c); { LONG a = AvailMem(0), b; struct Node *n; int k = 0; RunCommand(mkseg(in_mem), 4000, "x\n", 2); b = AvailMem(0); for (n = me->pr_Task.tc_MemEntry.lh_Head; n->ln_Succ; n = n->ln_Succ) k++; printf("memory hung on the process by the command: %s, lists now %s, it is %s\n", a - b > 25000 ? "still there" : "freed", k ? "some" : "none", me->pr_Task.tc_MemEntry.lh_Head == &mine_->ml_Node ? "first" : "not first"); if (me->pr_Task.tc_MemEntry.lh_Head == &mine_->ml_Node) { Remove(&mine_->ml_Node); FreeEntry(mine_); } }
    rc("in the middle", in_look, 4000, "hello\n", 6); rc("reads past it, in the middle", in_past, 4000, "hello\n", 6); printf("then"); while ((c = FGetC(f)) >= 0) printf(" %ld", c); printf("\n"); 
    Close(f); { int z; f = Open("RAM:in2", MODE_NEWFILE); for (z = 0; z < 60; z++) { char b[20]; sprintf(b, "number %d\n", z); FPuts(f, b); } Close(f); f = Open("RAM:in2", MODE_OLDFILE); SelectInput(f); rc("reads past it", in_past, 4000, "hello\n", 6); FGets(f, line, 70); printf("then %s", line); rc("reads past it, in the middle of much", in_past, 4000, "hello\n", 6); FGets(f, line, 70); printf("then %s", line); for (z = 0; z < 30; z++) if (!FGets(f, line, 70)) { strcpy(line, "nothing\n"); break; } printf("30 later %s", line); } for (i = 0; i < 599; i++) big[i] = 'a' + i % 26; big[598] = '\n'; rc("a long line", in_look, 4000, big, 599); SelectInput(0); insidef = 0; printf("without input: %ld\n", RunCommand(pseg, 4000, "x\n", 2)); SelectInput(old); Close(f); Close(nil);
}
/* ---- System() and Execute(), Shells of our own that look at what they get ---- */
static volatile int mode; static struct DosPacket *pp; static LONG fn, fnerr, res1, res2; static struct Process after; static struct CommandLineInterface aftercli; static UBYTE linebuf[100]; static volatile int linelen;
#define CLIINIT(off) register struct DosPacket *a0 __asm("a0") = d; register struct DosLibrary *a6 __asm("a6") = DOSBase; register LONG d0 __asm("d0"); __asm volatile("jsr a6@(-" off ":W)" : "=r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory"); return d0
static LONG initnew(struct DosPacket *d) { CLIINIT("930"); }
static LONG initrun(struct DosPacket *d) { CLIINIT("936"); }
static char *what[14]; static void pkprint(struct DosPacket *p, struct Process *k)
{
    printf("  packet: type %ld res %ld %ld port %s link %d name %d reply %s args %s", p->dp_Type, p->dp_Res1, p->dp_Res2, L((ULONG)p->dp_Port), p->dp_Link != 0, p->dp_Link->mn_Node.ln_Name == (char *)pp, L((ULONG)p->dp_Link->mn_ReplyPort), p->dp_Type < 0 ? fh(p->dp_Arg1) : lock(p->dp_Arg1)); printf(" %s", fh(p->dp_Arg2)); printf(" %s", fh(p->dp_Arg3)); { FH *f = BADDR(p->dp_Arg1); UBYTE *b = f && p->dp_Type < 0 && TypeOfMem(f) ? BADDR(f->fh_Buf) : 0; int i; if (b && f->fh_End > 0) { printf(" [%ld-%ld", f->fh_Pos, f->fh_End); for (i = 0; i < f->fh_End && i < 40; i++) printf("%c", b[i] < 32 ? '.' : b[i]); printf("]"); } } printf(" %s %s %s %s\n", L(p->dp_Arg4), p->dp_Type < 0 ? lock(p->dp_Arg5) : L(p->dp_Arg5), L(p->dp_Arg6), L(p->dp_Arg7)); { ULONG *q[3]; int i, j; q[0] = BADDR(p->dp_Arg4); q[1] = (ULONG *)p->dp_Arg7; q[2] = BADDR(p->dp_Arg1); if (p->dp_Type < 0) for (j = 0; j < 3; j++) if (TypeOfMem(q[j])) { printf("    arg%d:", j == 2 ? 1 : j ? 7 : 4); for (i = -1; i < 11; i++) printf(" %lx/%s", q[j][i], L(q[j][i])); printf("\n"); } } (void)k;
}
static FH inwas, innow, *inat; static struct DosPacket pafter; static UBYTE cmdtext[64]; static LONG cmdpos;
void shellc(void)
{
    struct Process *k = (struct Process *)FindTask(0); struct DosPacket *p = WaitPkt(); struct CommandLineInterface *c; int i = 0; kidtask = (struct Task *)k; pcopy = *k; pp = p; pk = *p; { ULONG *f = BADDR(p->dp_Arg4), *b; cmdtext[0] = 0; if (p->dp_Type < 0 && f && f[2] == 0 && (b = BADDR(f[3])) && f[5] < 60) { memcpy(cmdtext, b, f[5]); cmdtext[f[5]] = 0; cmdpos = f[4]; } }
    if (mode == 0) { Signal(parent, SIGBREAKF_CTRL_E); Wait(SIGBREAKF_CTRL_F); ReplyPkt(p, res1, res2); return; }
    { FH *f = BADDR(p->dp_Arg4); if (f && mode == 1) inwas = *f; if (f) inat = f; } SetIoErr(66); fn = mode == 2 ? initnew(p) : initrun(p); fnerr = IoErr(); after = *k; if (inat && mode == 1) innow = *inat; pafter = *p; c = BADDR(k->pr_CLI); aftercli = *c; linelen = -1;
    Signal(parent, SIGBREAKF_CTRL_E); Wait(SIGBREAKF_CTRL_F);
    if (fnerr == (LONG)k) return;
    if (fn >= 0) { if (mode == 2) ReplyPkt(p, p->dp_Res1, p->dp_Res2); } else if (fn & 8) ReplyPkt(p, p->dp_Res1, p->dp_Res2);
    SelectInput(c->cli_CurrentInput); SelectOutput(c->cli_StandardOutput); while (i < 99 && !((FH *)BADDR(c->cli_CurrentInput))->fh_Port) { LONG x = FGetC(Input()); if (x < 0) break; linebuf[i++] = x; } linebuf[i] = 0; linelen = i; c->cli_ReturnCode = res1; c->cli_Result2 = res2;
    if (fn >= 0) { Flush(Output()); if (c->cli_CurrentInput != c->cli_StandardInput) Close(c->cli_CurrentInput); Close(c->cli_StandardOutput); Close(c->cli_StandardInput); if (mode != 2) ReplyPkt(p, p->dp_Res1, p->dp_Res2); }
    else { if (c->cli_CurrentInput != c->cli_StandardInput) Close(c->cli_CurrentInput); if (!(fn & 2)) Close(c->cli_StandardInput); if (fn & 1) Close(c->cli_StandardOutput); }
    SelectInput(0); SelectOutput(0); UnLock(CurrentDir(0)); if (fn < 0 && !(fn & 8)) ReplyPkt(p, c->cli_ReturnCode, c->cli_Result2);
}
extern void fakeshell(void); __asm("_fakeshell: movem.l d0-d7/a0-a7,_kr\n move.l (sp),_ks\n move.l 4(sp),_ks+4\n movem.l d2-d7/a2-a6,-(sp)\n jsr _shellc\n movem.l (sp)+,d2-d7/a2-a6\n moveq #0,d0\n rts\n");
/* the caller must not be the one that looks: it waits for its answer. So a helper calls */
static LONG (*callf)(void); static LONG callr, calle; static volatile int called;
static void caller(void) { SetIoErr(77); callr = callf(); calle = IoErr(); called = 1; Signal(parent, SIGBREAKF_CTRL_E); }
static struct TagItem *st; static char *scmd; static BPTR sin_, sout; static BPTR shsegm;
static LONG csys(void) { return SystemTagList(scmd, st); }
static LONG csysnull(void) { BPTR f, i; struct TagItem x[4], *t = x; f = Open("RAM:in3", MODE_NEWFILE); Write(f, "one\ntwo\n", 8); Close(f); i = Open("RAM:in3", MODE_OLDFILE); T(SYS_Input, i); T(SYS_Output, f = Open("RAM:nullout", MODE_NEWFILE)); K("its output", f); T(TAG_DONE, 0); SetIoErr(77); return SystemTagList(0, x); }
static LONG cnull(void) { BPTR i, o; LONG r; o = Open("RAM:in4", MODE_NEWFILE); Write(o, "three\n", 6); Close(o); i = Open("RAM:in4", MODE_OLDFILE); o = Open("RAM:nullout2", MODE_NEWFILE); K("its output", o); SetIoErr(77); r = Execute(scmd, i, o); return r; }
static LONG cexe(void) { return Execute(scmd, sin_, sout); }
static BPTR swapseg(char *n, BPTR s) { struct Segment *g; BPTR old = 0; Forbid(); if ((g = FindSegment(n, 0, 1))) { old = g->seg_Seg; g->seg_Seg = s; } Permit(); return old; }
static void call(char *w, LONG (*f)(void))
{
    struct Process *p; LONG m, n = 0; struct TagItem x[8], *t; int r;
    for (r = 0; r < 2; r++) {
        Delay(3); m = room(); callf = f; called = 0; kidtask = 0; t = x; T(NP_Entry, caller); T(NP_Name, "Caller"); T(NP_StackSize, 8000); T(NP_Cli, 1); T(NP_Input, 0); T(NP_Output, 0); T(TAG_DONE, 0); SetSignal(0, SIGBREAKF_CTRL_E); thecaller = p = CreateNewProc(x); K("caller", (ULONG)p); K("caller port", (ULONG)&p->pr_MsgPort);
        look(); if (r) printf("%s:\n", w); if (called && !kidtask) { if (r) printf("  no Shell: %ld err %ld\n", callr, calle); }
        else {
            if (r) { showproc((struct Process *)kidtask, &pcopy); pkprint(&pk, 0); if (mode) { printf("  init: %ld err %s, now:\n", fn, ERRNAME); { struct Process s = pcopy; pcopy = after; showproc((struct Process *)kidtask, &after); pcopy = s; } printf("  called back already: %d; the packet changed:", called); { ULONG *x = (ULONG *)&pk, *y = (ULONG *)&pafter; int i; for (i = 0; i < sizeof(pk) / 4; i++) if (x[i] != y[i]) printf(" %d:%s>%s", i, L(x[i]), L(y[i])); } printf(" text "); { int i; for (i = 0; cmdtext[i]; i++) putchar(cmdtext[i] < 32 ? '.' : cmdtext[i]); } printf(" from %ld\n", cmdpos); } }
            Signal(kidtask, SIGBREAKF_CTRL_F); Delay(5); n = called; if (!called) look(); if (r) { if (mode) { int i; printf("  its input %d \"", linelen); if (linelen > 0) for (i = 0; linebuf[i]; i++) putchar(linebuf[i] < 32 ? '.' : linebuf[i]); printf("\"\n"); } printf("  answer: %ld err %ld%s\n", callr, calle, n ? "" : " (late)"); }
        }
        nknown -= f == cnull || f == csysnull ? 3 : 2; { BPTR q = Open("RAM:nullout", MODE_NEWFILE); if (f == csysnull && r) printf("  its output was%s closed\n", q ? "" : " not"); if (q) Close(q); q = Open("RAM:nullout2", MODE_NEWFILE); if (f == cnull && r) printf("  its output was%s closed\n", q ? "" : " not"); if (q) Close(q); } Delay(3);
    }
    m -= room(); if (m) printf("  %ld bytes lost\n", m); fflush(stdout);
}
#define ST(x) do { struct TagItem *t = tags; x; t->ti_Tag = TAG_DONE; st = tags; } while (0)
static void sysall(void)
{
    BPTR a = swapseg("shell", shsegm), b = swapseg("BootShell", shsegm); res1 = 6; res2 = 7; scmd = "do it";
    st = 0; call("System, no tags", csys); ST(;); call("System, empty tags", csys); ST(T(SYS_Input, in); T(SYS_Output, out)); call("System in out", csys); ST(T(SYS_Input, 0); T(SYS_Output, 0)); call("System in out 0", csys); ST(T(SYS_Input, in); T(SYS_Output, 0)); call("System in, out 0", csys); ST(T(SYS_UserShell, 1)); call("System user shell", csys);
    ST(T(SYS_Asynch, 1); T(SYS_Input, Open("NIL:", MODE_NEWFILE)); T(SYS_Output, Open("NIL:", MODE_NEWFILE))); { LONG m = mode; if (m) { struct TagItem *k = tags; (void)k; } }
    ST(T(NP_StackSize, 9000); T(NP_Priority, 2); T(NP_Name, "Mine"); T(NP_CurrentDir, 0)); call("System with others", csys); ST(T(SYS_CustomShell, "mysh")); call("System custom", csys); ST(T(SYS_CustomShell, "mysh2")); call("System custom, a system one", csys); ST(T(SYS_CustomShell, "nosuch")); call("System custom, not there", csys);
    ST(;); scmd = ""; call("System, empty", csys); scmd = "one\ntwo\n"; call("System, two lines", csys); scmd = "do it\n"; call("System, a line end", csys);
    scmd = "do it"; sin_ = 0; sout = 0; call("Execute 0 0", cexe); sin_ = in; call("Execute in 0", cexe); sin_ = 0; sout = out; call("Execute 0 out", cexe); sin_ = in; Seek(in, 0, -1); call("Execute in out", cexe); scmd = ""; Seek(in, 0, -1); call("Execute, only in", cexe); scmd = 0; if (mode) { call("Execute 0 in", cnull); call("System 0", csysnull); } sin_ = 0;
    res1 = 0; res2 = 0; scmd = "do it"; call("Execute, answer 0", cexe); ST(;); call("System, answer 0", csys); res1 = 20; res2 = 5; call("System, answer 20", csys); res1 = -1; res2 = 205; call("System, answer -1", csys); 
    swapseg("BootShell", b); swapseg("shell", a);
}
static int acase; static LONG casync(void)
{
    struct TagItem x[6], *t = x; BPTR i = Open("NIL:", MODE_NEWFILE), o = acase == 1 ? 0 : acase == 2 ? Open("RAM:sysout", MODE_NEWFILE) : Open("NIL:", MODE_NEWFILE); LONG r;
    T(SYS_Asynch, 1); if (acase != 3) T(SYS_Input, i); T(SYS_Output, o); T(TAG_DONE, 0); SetIoErr(77); r = SystemTagList(acase == 4 ? "" : "later", x); if (acase == 3) Close(i); return r;
}
static void sysasync(void)
{
    BPTR a = swapseg("shell", shsegm), b = swapseg("BootShell", shsegm); int m = mode; res1 = 6; res2 = 7; for (acase = 0; acase < 5; acase++) { char w[20]; sprintf(w, "async %d", acase); mode = m; call(w, casync); }
    swapseg("shell", a); swapseg("BootShell", b);
}
/* System() without a command: all kinds of outputs and inputs, for the boot Shell and the user's */
static int ncase; static LONG csysn(void)
{
    BPTR f, i, o = 0; struct TagItem x[7], *t = x; f = Open("RAM:in3", MODE_NEWFILE); if (f) { Write(f, "one\ntwo\n", 8); Close(f); } i = ncase & 64 ? 0 : Open(ncase & 128 ? "CON:0/90/300/60/z" : ncase & 32 ? "NIL:" : "RAM:in3", MODE_OLDFILE); 
    if (ncase & 3) { static int n; char b[20]; sprintf(b, "RAM:no%d", n++); o = Open((ncase & 3) == 1 ? "NIL:" : (ncase & 3) == 2 ? b : ncase & 128 ? "CON:0/20/300/60/y" : "*", MODE_NEWFILE); } K("its output", o); K("its input", i);
    if (!(ncase & 64)) T(SYS_Input, i); if (ncase & 3) T(SYS_Output, o); if (ncase & 4) T(SYS_UserShell, 1); if (ncase & 8) T(SYS_Asynch, 1); T(TAG_DONE, 0); SetIoErr(77); { LONG r = SystemTagList(0, x), e = IoErr(); if (o) Close(o); SetIoErr(e); return r; }
}
static void sysnull(void)
{
    BPTR a = swapseg("shell", shsegm), b = swapseg("BootShell", shsegm); int i, k; LONG m; static int c[] = { 0, 1, 2, 3, 4, 5, 6, 7, 9, 13, 14, 15, 33, 34, 35, 37, 38, 39, 65, 66, 67, 69, 70, 71, 77, 79, 128, 129, 131, 135 }; mode = 1; res1 = 6; res2 = 7;
    for (i = 0; i < sizeof(c) / sizeof(*c); i++) for (k = 0; k < 2; k++) {
        struct TagItem *t = tags; struct Process *p; ncase = c[i]; callf = csysn; called = 0; kidtask = 0; Delay(3); m = room(); T(NP_Entry, caller); T(NP_Name, "Caller"); T(NP_StackSize, 8000); T(NP_Cli, 1); T(NP_Input, 0); T(NP_Output, 0); T(TAG_DONE, 0); SetSignal(0, SIGBREAKF_CTRL_E); p = CreateNewProc(tags); K("caller", (ULONG)p); K("caller port", (ULONG)&p->pr_MsgPort); K("my console", (ULONG)me->pr_ConsoleTask); look();
        if (k) printf("%s %s%sin %s out %s: ", c[i] & 4 ? "user" : "boot", c[i] & 8 ? "async " : "", "", c[i] & 128 ? "window" : c[i] & 64 ? "none" : c[i] & 32 ? "NIL" : "file", (c[i] & 3) == 0 ? "none" : (c[i] & 3) == 1 ? "NIL" : (c[i] & 3) == 2 ? "file" : "console");
        if (called && !kidtask) { if (k) printf("no Shell %ld err %ld\n", callr, calle); }
        else { if (k) { printf("type %ld args %s", pk.dp_Type, fh(pk.dp_Arg2)); printf(" %s", fh(pk.dp_Arg3)); printf(" %s", fh(pk.dp_Arg4)); printf(" con %s>%s win %ld std in %s", L((ULONG)pcopy.pr_ConsoleTask), L((ULONG)after.pr_ConsoleTask), (LONG)after.pr_WindowPtr, fh(aftercli.cli_StandardInput)); printf(" cur in %s", fh(aftercli.cli_CurrentInput)); printf(" out %s", fh(aftercli.cli_StandardOutput)); }
            Signal(kidtask, SIGBREAKF_CTRL_F); Delay(6); if (k) printf(" answer %ld err %ld num %ld", callr, calle, after.pr_TaskNum); }
        nknown -= 5; Delay(3); m -= room(); if (k) { printf(" lost %ld\n", m); fflush(stdout); }
    }
    swapseg("shell", a); swapseg("BootShell", b);
    for (i = 0; i < sizeof(c) / sizeof(*c); i++) if (c[i] < 128) { struct TagItem *t = tags; struct Process *p; ncase = c[i]; callf = csysn; called = 0; T(NP_Entry, caller); T(NP_StackSize, 8000); T(NP_Cli, 1); T(NP_Input, 0); T(NP_Output, 0); T(TAG_DONE, 0); p = CreateNewProc(tags); Delay(12); printf("real Shell, case %d: %d answer %ld err %ld\n", ncase, called, callr, calle); fflush(stdout); }
}
static void sysraw(void) { mode = 0; sysall(); }
static void asyraw(void) { mode = 0; sysasync(); }
static void sysinit(void) { mode = 1; sysall(); }
static void asyinit(void) { mode = 1; sysasync(); }
/* ---- CliInitNewcli() ---- */
static BPTR mkb(char *s) { UBYTE *t; if (!s) return 0; t = AllocVec(strlen(s) + 2, MEMF_PUBLIC); t[0] = strlen(s); strcpy(t + 1, s); return MKBADDR(t); }
static void newcli(void)
{
    static struct { char *w, *win, *from; } c[] = { { "NIL:, no file", "NIL:", 0 }, { "NIL: and a file", "NIL:", "RAM:in" }, { "NIL:, file missing", "NIL:", "RAM:nosuch" }, { "a real window", "CON:0/20/300/60/x", 0 }, { "a real window and a file", "CON:0/20/300/60/x", "RAM:from" }, { "a real window, file missing", "CON:0/20/300/60/x", "RAM:nosuch" }, { "a real window, empty file name", "CON:0/20/300/60/x", "" }, { "no window", 0, 0 }, { "empty file name", "NIL:", "" }, { 0 } }; int i, r; { BPTR q = Open("RAM:from", MODE_NEWFILE); Write(q, "line one\n", 9); Close(q); } mode = 2;
    for (i = 0; c[i].w; i++) for (r = 0; r < 2; r++) {
        struct { BPTR names[2]; struct StandardPacket sp; } *m = AllocVec(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR); struct DosPacket *d = &m->sp.sp_Pkt; struct Process *p; struct MsgPort *port = CreateMsgPort(); LONG a; struct TagItem *t = tags; int k; 
        Delay(5); a = room(); T(NP_Seglist, shsegm); T(NP_FreeSeglist, 0); T(NP_Name, "Shell Process"); T(NP_Cli, 1); T(NP_CommandName, "NewShell"); T(NP_StackSize, 3200); T(NP_CurrentDir, 0); T(NP_Input, 0); T(NP_Output, 0); T(NP_CloseInput, 0); T(NP_CloseOutput, 0); T(NP_WindowPtr, -1); T(NP_HomeDir, 0); T(TAG_DONE, 0);
        p = CreateNewProc(tags); m->names[0] = mkb(c[i].win); m->names[1] = mkb(c[i].from); m->sp.sp_Msg.mn_Node.ln_Name = (char *)d; d->dp_Link = &m->sp.sp_Msg; d->dp_Port = port; d->dp_Type = 1; d->dp_Res1 = 1; d->dp_Arg1 = DupLock(dir1); d->dp_Arg2 = MKBADDR(m->names); d->dp_Arg4 = me->pr_CLI; d->dp_Arg5 = (LONG)me->pr_FileSystemTask; K("its dir", d->dp_Arg1); K("port", (ULONG)port); K("names", (ULONG)m->names);
        SetSignal(0, SIGBREAKF_CTRL_E); PutMsg(&p->pr_MsgPort, &m->sp.sp_Msg); look(); if (r) { printf("%s:\n", c[i].w); pkprint(&pk, 0); printf("  init: %ld err %s res now %ld %ld:\n", fn, ERRNAME, d->dp_Res1, d->dp_Res2); pcopy = after; showproc((struct Process *)kidtask, &after); }
        nknown -= 3; res1 = res2 = 0; { FH *f = BADDR(aftercli.cli_StandardInput); if (f && f->fh_Port && r) printf("  a window\n"); } Signal(kidtask, SIGBREAKF_CTRL_F); Delay(5); { struct Message *g = GetMsg(port); if (r) { printf("  answered %d: %ld %ld; its input %d \"", g != 0, d->dp_Res1, d->dp_Res2, linelen); if (linelen > 0) for (k = 0; linebuf[k]; k++) putchar(linebuf[k] < 32 ? '.' : linebuf[k]); printf("\"\n"); } if (g && !d->dp_Res1) UnLock(d->dp_Arg1); } 
        Delay(5); FreeVec(BADDR(m->names[0])); FreeVec(BADDR(m->names[1])); FreeVec(m); DeleteMsgPort(port); a -= room() - 0; if (r) { printf("  lost %ld\n", a); fflush(stdout); }
    }
}
/* what C:Run and C:NewShell send */
static char *runc; static void runer(void) { BPTR o = Open("NIL:", MODE_NEWFILE); Execute(runc, 0, o); Close(o); Signal(parent, SIGBREAKF_CTRL_D); }
static void runpkt(void)
{
    static char *c[] = { "Run Echo hi", "Run >NIL: Echo hi", "Run >NIL: <NIL: Echo hi", "Run >RAM:o3 Echo hi", 0 }; int i, k; BPTR a = swapseg("shell", 0), b = swapseg("BootShell", 0); swapseg("shell", a); swapseg("BootShell", b); 
    for (k = 0; k < 4; k++) for (i = 0; c[i]; i++) { struct TagItem *t = tags; BPTR n = Open("NIL:", MODE_NEWFILE), o = Open("NIL:", MODE_NEWFILE); T(SYS_Asynch, 1); T(SYS_Input, n); T(SYS_Output, o); T(TAG_DONE, 0); mode = k & 1; SetSignal(0, SIGBREAKF_CTRL_E); swapseg("shell", shsegm); if (k > 1) { Close(n); Close(o); runc = c[i]; t = tags; T(NP_Entry, runer); T(NP_StackSize, 8000); T(NP_Cli, 1); T(TAG_DONE, 0); CreateNewProc(tags); printf("with the console, "); } else { struct TagItem *q = tags; System(c[i], q); } look(); swapseg("shell", a); printf("%s:\n", c[i]); showproc((struct Process *)kidtask, &pcopy); pkprint(&pk, 0); if (k & 1) { ULONG *x = (ULONG *)&inwas, *y = (ULONG *)&innow; int j; printf("  the input:"); for (j = 0; j < sizeof(inwas) / 4; j++) if (x[j] != y[j]) printf(" %d:%s>%s", j, L(x[j]), L(y[j])); printf("\n  init: %ld err %s, now:\n", fn, ERRNAME); pcopy = after; showproc((struct Process *)kidtask, &after); { ULONG *x = (ULONG *)&pk, *y = (ULONG *)&pafter; int i; printf("  changed:"); for (i = 0; i < sizeof(pk) / 4; i++) if (x[i] != y[i]) printf(" %d:%s>%s", i, L(x[i]), L(y[i])); printf("; cli %lx %lx %lx %lx, packet %lx %lx %lx\n", aftercli.cli_StandardInput, aftercli.cli_CurrentInput, aftercli.cli_StandardOutput, aftercli.cli_CurrentOutput, pk.dp_Arg2, pk.dp_Arg3, pk.dp_Arg4); } } res1 = 0; res2 = 0; fflush(stdout); Signal(kidtask, SIGBREAKF_CTRL_F); Delay(10); if (k & 1) { printf("  its input %d \"", linelen); { int j; if (linelen > 0) for (j = 0; linebuf[j]; j++) putchar(linebuf[j] < 32 ? '.' : linebuf[j]); } printf("\"\n"); } fflush(stdout); }
}
/* real commands in 3.1's Shell */
static void sysreal(void)
{
    static char *c[] = { "Echo one", "Echo one\nEcho two", "", "nosuch", "Cd RAM:", "Cd", "FailAt 5", "Echo >RAM:x hi", "Type RAM:x", "Type RAM:nosuch", "Echo `Echo in the middle`", "Why", "Prompt", "Run Echo later", "Run >NIL: Echo later", "Run >NIL: <NIL: Echo later", "Run >NIL: Echo later +\nEcho more", "Execute RAM:scr one", "Quit 7 5", 0 }; int i, k; BPTR f = Open("RAM:scr", MODE_NEWFILE); FPuts(f, ".key a\nEcho script <a>\nQuit 3\n"); Close(f);
    for (i = 0; c[i]; i++) for (k = 0; k < 4; k++) {
        struct TagItem x[6], *t = x; BPTR o = Open("RAM:o", MODE_NEWFILE), n = Open("NIL:", MODE_NEWFILE); LONG r, m, e; UBYTE b[200]; r = 0;
        printf("%s, %d: ", c[i], k); fflush(stdout); Delay(3); m = room(); SetIoErr(77);
        if (k == 0) r = Execute(c[i], 0, o); else if (k == 1) r = Execute(c[i], n, o); else if (k == 2) { T(SYS_Output, o); T(TAG_DONE, 0); r = SystemTagList(c[i], x); } else { T(SYS_Output, o); T(SYS_Input, n); T(SYS_UserShell, 1); T(TAG_DONE, 0); r = SystemTagList(c[i], x); }
        e = IoErr(); Delay(strncmp(c[i], "Run", 3) ? 4 : 25); m -= room(); Close(o); Close(n); f = Open("RAM:o", MODE_OLDFILE); r = r; { LONG l = Read(f, b, 199); if (l < 0) l = 0; b[l] = 0; Close(f); } printf("%ld err %ld lost %ld \"%s\"\n", r, e, m, b); fflush(stdout);
    }
}
static struct FileInfoBlock fib0; static volatile int zcase; static volatile LONG zres, zerr;
static void zkid(void) { static UBYTE b[80]; LONG r = -99; strcpy(b, "ab"); SetIoErr(55); switch (zcase) { case 0: r = Write(0, b, 2); break; case 1: r = Read(0, b, 2); break; case 2: r = Seek(0, 0, 0); break; case 3: r = FPutC(0, 65); break; case 4: r = FGetC(0); break; case 5: r = UnGetC(0, 65); break; case 6: r = FWrite(0, b, 1, 2); break; case 7: r = FRead(0, b, 1, 2); break; case 8: r = FPuts(0, b); break; case 9: r = (LONG)FGets(0, b, 5); break; case 10: r = Flush(0); break; case 13: r = WaitForChar(0, 1); break; case 14: r = SetVBuf(0, 0, 0, 200); break; case 15: r = VFPrintf(0, b, 0); break; case 16: r = ExamineFH(0, &fib0); break; case 17: r = NameFromFH(0, b, 20); break; case 18: r = DupLockFromFH(0); break; case 19: r = ParentOfFH(0); break; case 20: r = SetFileSize(0, 0, -1); break; case 21: r = Close(0); break; case 22: r = OpenFromLock(0); break;  } zres = r; zerr = IoErr(); Signal(parent, SIGBREAKF_CTRL_E); }
static void zero0(void)
{
    static char *n[] = { "Write", "Read", "Seek", "FPutC", "FGetC", "UnGetC", "FWrite", "FRead", "FPuts", "FGets", "Flush", "IsInteractive", "SetMode", "WaitForChar", "SetVBuf", "VFPrintf", "ExamineFH", "NameFromFH", "DupLockFromFH", "ParentOfFH", "SetFileSize", "Close", "OpenFromLock" }; int i, k; for (i = 0; i < 23; i++) if (i < 11 || i == 14 || i == 15 || i == 21) { struct TagItem *t = tags; zcase = i; zres = -77; zerr = 0; SetSignal(0, SIGBREAKF_CTRL_E); T(NP_Entry, zkid); T(NP_StackSize, 8000); T(TAG_DONE, 0); CreateNewProc(tags); for (k = 0; k < 20 && !(SetSignal(0, 0) & SIGBREAKF_CTRL_E); k++) Delay(2); if (k < 20) printf("%s of 0: %ld err %ld\n", n[i], zres, zerr); else printf("%s of 0: waits for ever\n", n[i]); fflush(stdout); }
}
/* programs that crash, for the eye: "crash" an illegal instruction, "crash2" an odd address, "crash3" a divide, "crash4" in RunCommand() */
extern void bad1(void), bad2(void), bad3(void); __asm(".text\n_bad1: illegal\n rts\n_bad2: moveq #1,d0\n move.l d0,a0\n jmp (a0)\n_bad3: moveq #0,d0\n moveq #1,d1\n divu d0,d1\n rts\n");
static void crash(void (*f)(void))
{
    struct TagItem *t = tags; T(NP_Entry, f); T(NP_Name, "The crasher"); T(TAG_DONE, 0); struct Process *p = CreateNewProc(tags); int i; printf("start %d\n", p != 0); fflush(stdout); Delay(100); printf("state %d waits %lx got %lx nest %d stack %lx-%lx at", p->pr_Task.tc_State, p->pr_Task.tc_SigWait, p->pr_Task.tc_SigRecvd, p->pr_Task.tc_TDNestCnt, (ULONG)p->pr_Task.tc_SPLower, (ULONG)p->pr_Task.tc_SPUpper); for (i = 0; i < 40; i++) printf(" %lx", ((ULONG *)p->pr_Task.tc_SPReg)[i]); printf("\nwe go on\n"); fflush(stdout); Delay(1500); }
static void crash1(void) { crash(bad1); } static void crash2(void) { crash(bad2); } static void crash3(void) { crash(bad3); }
static void crash4(void) { printf("start\n"); fflush(stdout); RunCommand(mkseg(bad1), 4000, "x\n", 2); printf("back\n"); }
/* ReadArgs() with a question mark, in a command */
static LONG ov[3]; static UBYTE oline[200]; static void in_opts(void) { struct RDArgs *r; ov[0] = ov[1] = 0; oline[0] = 0; r = ReadArgs("A/M,K/K", ov, 0); if (r) { char **m = (char **)ov[0]; while (m && *m) { strcat(oline, *m++); strcat(oline, "|"); } if (ov[1]) { strcat(oline, " key "); strcat(oline, (char *)ov[1]); } FreeArgs(r); } else strcpy(oline, "bad"); }
static void in_gets(void) { UBYTE b[60]; int i; oline[0] = 0; Flush(Output()); for (i = 0; i < 4; i++) { if (!FGets(Input(), b, 59)) strcat(oline, "(none) "); else { strcat(oline, b); } } }
static void opts(void)
{
    static char *a[] = { "ask ?\n", "?\n", "ask ? x\n", "a b K=c\n", 0 }; int i, w; BPTR s = SelectInput(0), f;
    for (w = 0; w < 4; w++) for (i = 0; a[i]; i++) { f = Open("RAM:q", MODE_NEWFILE); FPuts(f, "typed\na \"b c\" K=d\nmore\nlast\n"); Close(f); f = Open("RAM:q", MODE_OLDFILE); if (w & 1) { UBYTE b[20]; FGets(f, b, 19); } SelectInput(f); oline[0] = 0; RunCommand(mkseg(w & 2 ? in_gets : in_opts), 6000, a[i], strlen(a[i])); { UBYTE *q; for (q = oline; *q; q++) if (*q == '\n') *q = '.'; } printf("\n%d %d: %s", w, i, oline); oline[0] = 0; FGets(f, oline, 60); { UBYTE *q; for (q = oline; *q; q++) if (*q == '\n') *q = '.'; } printf(", then %s\n", oline); fflush(stdout); SelectInput(0); Close(f); }
    SelectInput(s);
}
/* fh_End set to 0 by a program (EndCLI does), and what a ReadArgs() that fails leaves of the line */
static void show1(char *w, FH *h, LONG r) { printf(" %s %ld (%ld,%ld)", w, r, h->fh_Pos, h->fh_End); }
static void endzero(void)
{
    int w, i, k; static char *n[] = { "FGetC", "FGets", "FRead", "UnGetC", "FPutC", "Flush", "Seek", "Read" };
    for (w = 0; w < 4; w++) for (i = 0; i < 8; i++) {
        BPTR f = Open("RAM:z", MODE_NEWFILE); FH *h; UBYTE b[40]; Write(f, "one\ntwo\nthree\nfour\n", 19); Close(f); f = Open("RAM:z", MODE_READWRITE); h = BADDR(f);
        if (w == 1) FGetC(f); if (w == 2) { while (FGetC(f) != -1) ; } if (w == 3) { FGetC(f); FGetC(f); UnGetC(f, -1); } printf("%d %s (%ld,%ld):", w, n[i], h->fh_Pos, h->fh_End); h->fh_End = 0;
        for (k = 0; k < 3; k++) { SetIoErr(77); show1("", h, i == 0 ? FGetC(f) : i == 1 ? (FGets(f, b, 39) ? strlen(b) : -9) : i == 2 ? FRead(f, b, 1, 3) : i == 3 ? UnGetC(f, -1) : i == 4 ? FPutC(f, 'x') : i == 5 ? Flush(f) : i == 6 ? Seek(f, 0, OFFSET_CURRENT) : Read(f, b, 2)); printf(" err %ld", IoErr()); }
        show1("then", h, FGetC(f)); printf("\n"); fflush(stdout); Close(f); }
}
static void argerr(void)
{
    static char *t[] = { "A/A,B/K,N/N,S/S", "Y=YES/S,N=NO/S", 0 }, *l[] = { "a b c d", "maybe", "y x", "maybe more", "a B", "a N x y", "a \"b c", "a N", "", "y ; z w", "maybe ; z", "\"q\" r s", "x=1 2 3", 0 }; int i, j; BPTR s = SelectInput(0);
    for (i = 0; t[i]; i++) for (j = 0; l[j]; j++) { LONG v[5] = { 0, 0, 0, 0, 0 }; struct RDArgs *r; UBYTE b[60], *q; BPTR f = Open("RAM:q", MODE_NEWFILE); FPuts(f, l[j]); FPuts(f, "\nnext\n"); Close(f); f = Open("RAM:q", MODE_OLDFILE); SelectInput(f); SetIoErr(0); r = ReadArgs(t[i], v, 0); printf("%s <- %s: %s %ld", t[i], l[j], r ? "ok" : "bad", IoErr()); if (r) FreeArgs(r); b[0] = 0; FGets(f, b, 59); for (q = b; *q; q++) if (*q == '\n') *q = '.'; printf(" left '%s'\n", b); SelectInput(0); Close(f); }
    SelectInput(s);
}
/* where ReadArgs(), ReadItem() and FGets() leave the handle at the end of the file */
static void argeof(void)
{
    static char *l[] = { "", "a", "a b c d e", "\n", "a\n", 0 }; int i, j, k; BPTR s = SelectInput(0);
    for (i = 0; i < 4; i++) for (j = 0; l[j]; j++) { LONG v[5] = { 0, 0, 0, 0, 0 }; struct RDArgs *r; UBYTE b[60]; FH *h; BPTR f = Open("RAM:q", MODE_NEWFILE); Write(f, l[j], strlen(l[j])); Close(f); f = Open("RAM:q", MODE_OLDFILE); h = BADDR(f); SelectInput(f);
        for (k = 0; k < 3; k++) { LONG q; SetIoErr(0); if (i < 2) { if ((r = ReadArgs(i ? "Y/S" : "A,B", v, 0))) FreeArgs(r); q = r != 0; } else if (i == 2) q = ReadItem(b, 50, 0); else q = FGets(f, b, 50) != 0; printf("%s%d %d: %ld (%ld,%ld)", k ? "; " : "", i, j, q, h->fh_Pos, h->fh_End); }
        printf(" then %ld", FGetC(f)); printf(" (%ld,%ld)\n", h->fh_Pos, h->fh_End); SelectInput(0); Close(f); }
    SelectInput(s);
}
/* which number does a new CLI get when lower ones are free? */
static volatile int nnum, nstay[8]; static volatile LONG nums[8];
static void nkid(void) { struct Process *k = (struct Process *)FindTask(0); int i = nnum; nums[i] = k->pr_TaskNum; Signal(parent, SIGBREAKF_CTRL_E); for (;;) { ULONG s = Wait(SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D); if (s & SIGBREAKF_CTRL_C) return; { struct TagItem x[4], *t = x; T(NP_Entry, nkid); T(NP_StackSize, 6000); T(NP_Cli, 1); T(TAG_DONE, 0); CreateNewProc(x); } } }
static void numbers(void)
{
    static struct Process *k[8]; int i, j; static char *plan[] = { "n", "0", "1", "2", "-0", "2", "-1", "3", "0 again", "n", "n", "-2", "1", 0 }; printf("I am %ld\n", me->pr_TaskNum);
    for (nnum = 0, i = 0; plan[i]; i++) { char *q = plan[i]; SetSignal(0, SIGBREAKF_CTRL_E); if (*q == '-') { j = q[1] - '0'; if (k[j]) Signal((struct Task *)k[j], SIGBREAKF_CTRL_C); k[j] = 0; Delay(4); printf("number %ld ends\n", nums[j]); continue; }
        if (nnum > 7 || *q != 'n' && !k[*q - '0']) continue; 
        if (*q == 'n') { struct TagItem *t = tags; T(NP_Entry, nkid); T(NP_StackSize, 6000); T(NP_Cli, 1); T(TAG_DONE, 0); CreateNewProc(tags); } else Signal((struct Task *)k[*q - '0'], SIGBREAKF_CTRL_D);
        Wait(SIGBREAKF_CTRL_E); k[nnum] = FindCliProc(nums[nnum]) ? (struct Process *)((UBYTE *)FindCliProc(nums[nnum])) : 0; printf("%ld makes number %ld\n", *q == 'n' ? me->pr_TaskNum : nums[*q - '0'], nums[nnum]); fflush(stdout); nnum++; }
    for (i = 0; i < 8; i++) if (k[i]) Signal((struct Task *)k[i], SIGBREAKF_CTRL_C); Delay(10);
}
/* what do the commands inside the Shell do to its files? */
static BPTR ein, estd, eout; static struct { struct CommandLineInterface c; FH f, s; } ea, eb; static char *ename; static LONG erc;
static void ekid(void)
{
    struct Process *k = (struct Process *)FindTask(0); struct CommandLineInterface *c = BADDR(k->pr_CLI); struct Segment *g; UBYTE b[20]; strcpy(b, "\n");
    c->cli_CurrentInput = ein; c->cli_StandardInput = estd; c->cli_StandardOutput = c->cli_CurrentOutput = eout; SelectInput(ein); SelectOutput(eout); FGets(ein, b, 19); strcpy(b, "\n"); Forbid(); g = FindSegment(ename, 0, 1); if (!g) g = FindSegment(ename, 0, 0); Permit();
    ea.c = *c; ea.f = *(FH *)BADDR(ein); ea.s = *(FH *)BADDR(estd); erc = g ? RunCommand(g->seg_Seg, 4000, b, 1) : -99; eb.c = *c; eb.f = *(FH *)BADDR(ein); eb.s = *(FH *)BADDR(estd); c->cli_CurrentInput = c->cli_StandardInput = 0; SelectInput(0); SelectOutput(0); Signal(parent, SIGBREAKF_CTRL_E);
}
static void builtin(void)
{
    static char *n[] = { "EndCLI", "EndShell", "Quit", "EndSkip", "Else", 0 }; int i, j, w;
    for (w = 0; w < 3; w++) for (i = 0; n[i]; i++) { struct TagItem *t = tags; ename = n[i]; ein = Open("RAM:e1", MODE_NEWFILE); Write(ein, "one\ntwo\nthree\n", 14); Close(ein); ein = Open("RAM:e1", MODE_OLDFILE); estd = w == 1 ? Open("CON:0/20/300/60/e", MODE_OLDFILE) : w == 2 ? ein : Open("NIL:", MODE_OLDFILE); eout = Open("NIL:", MODE_NEWFILE); T(NP_Entry, ekid); T(NP_StackSize, 8000); T(NP_Cli, 1); T(NP_Input, 0); T(NP_Output, 0); T(TAG_DONE, 0); SetSignal(0, SIGBREAKF_CTRL_E); CreateNewProc(tags); Wait(SIGBREAKF_CTRL_E);
        printf("%s, %s: %ld;", n[i], w == 1 ? "standard input a window" : w ? "one input" : "NIL", erc); { ULONG *x = (ULONG *)&ea, *y = (ULONG *)&eb; for (j = 0; j < sizeof(ea) / 4; j++) if (x[j] != y[j]) printf(" %s %d: %s>%s", j < 16 ? "cli" : j < 27 ? "input" : "standard", j < 16 ? j : j < 27 ? j - 16 : j - 27, x[j] == ein ? "in" : x[j] == estd ? "std" : L(x[j]), y[j] == ein ? "in" : y[j] == estd ? "std" : L(y[j])); } printf("\n"); fflush(stdout); }
}
/* Execute() and System() with a window as the input */
static void syscon(void)
{
    int i, k; BPTR a = swapseg("shell", shsegm), b = swapseg("BootShell", shsegm); mode = 1; res1 = 6; res2 = 7; scmd = "do it";
    for (i = 0; i < 8; i++) { BPTR w = Open("CON:0/20/300/60/w", MODE_OLDFILE), o = i & 1 ? Open("CON:0/90/300/60/o", MODE_NEWFILE) : 0; struct TagItem *t = tags; struct TagItem x[5]; K("window in", w); K("window out", o); t = x; T(SYS_Input, w); T(SYS_Output, o); if (i & 4) T(SYS_Asynch, 1); T(TAG_DONE, 0); st = x; sin_ = w; sout = o; callf = i & 6 ? csys : cexe; if (i == 6 || i == 7) scmd = "";
        t = tags; T(NP_Entry, caller); T(NP_Name, "Caller"); T(NP_StackSize, 8000); T(NP_Cli, 1); T(NP_Input, 0); T(NP_Output, 0); T(TAG_DONE, 0); called = 0; K("my console", (ULONG)me->pr_ConsoleTask); SetSignal(0, SIGBREAKF_CTRL_E); CreateNewProc(tags); look();
        printf("%s, output %d: init %ld con %s cli:", i & 4 ? "async" : i & 2 ? "System" : "Execute", i & 1, fn, L((ULONG)after.pr_ConsoleTask)); for (k = 0; k < 16; k++) if (k != 1 && k != 3 && k != 4 && k != 6 && k != 14) printf(" %s", L(((ULONG *)&aftercli)[k])); printf("\n"); fflush(stdout); Signal(kidtask, SIGBREAKF_CTRL_F); Delay(10); nknown -= 3; if (!(i & 4)) { Close(w); if (o) Close(o); } }
    swapseg("shell", a); swapseg("BootShell", b);
}
static void runmsg(void)
{
    int i; fflush(stdout); for (i = 0; i < 6; i++) { BPTR s = Open("RAM:msg", MODE_NEWFILE), old = SelectOutput(s); LONG r, e; UBYTE b[80]; struct TagItem x[6], *t = x; BPTR n, o; { BPTR f = Open("RAM:in5", MODE_NEWFILE); FPuts(f, "Wait 1\n"); Close(f); } n = Open("RAM:in5", MODE_OLDFILE); o = Open("NIL:", MODE_NEWFILE); T(SYS_Input, n); T(SYS_Output, o); if (i & 1) T(SYS_UserShell, 1); if (i & 2) T(SYS_Asynch, 1); if (i & 4) T(NP_Name, "x"); T(TAG_DONE, 0);
        SetIoErr(55); r = i & 4 ? Execute(0, n, o) : SystemTagList(0, x); e = IoErr(); SelectOutput(old); Flush(s); Close(s); s = Open("RAM:msg", MODE_OLDFILE); b[0] = 0; { LONG l = Read(s, b, 79); b[l < 0 ? 0 : l] = 0; } Close(s); printf("user %d async %d: %ld err %ld, said \"%s\"\n", i & 1, (i & 2) / 2, r, e, b); fflush(stdout); Delay(60); }
}
/* what the Shell does with the address that the two inits give back: here it gets one of ours */
APTR oldrun, oldnew, realfn; struct DosPacket *fnpkt; ULONG fnregs[16], fnstack[4], fncalls, fninits; LONG fnres;
extern void myrun(void), mynew(void);
__asm(".text\n_myrun: move.l _oldrun,-(sp)\n bra.s 1f\n_mynew: move.l _oldnew,-(sp)\n1: move.l a0,_fnpkt\n addq.l #1,_fninits\n lea 2f(pc),a1\n move.l (sp)+,d0\n move.l a1,-(sp)\n move.l d0,-(sp)\n rts\n2: tst.l d0\n bmi.s 3f\n move.l d0,_realfn\n move.l #_probe,d0\n3: rts\n_probe: movem.l d0-d7/a0-a7,_fnregs\n move.l (sp),_fnstack\n move.l 4(sp),_fnstack+4\n move.l 8(sp),_fnstack+8\n addq.l #1,_fncalls\n move.l _realfn,-(sp)\n rts\n");
static void initfn(void)
{
    static char *c[] = { "Run >NIL: Echo hi", "Run >NIL: nosuch", "NewShell NIL:", "NewShell CON:0/20/300/60/x", 0 }; int i, k; BPTR f = Open("RAM:s", MODE_NEWFILE); FPuts(f, "EndCLI\n"); Close(f);
    oldrun = SetFunction((struct Library *)DOSBase, -936, (APTR)myrun); oldnew = SetFunction((struct Library *)DOSBase, -930, (APTR)mynew);
    for (i = 0; c[i]; i++) { fncalls = fninits = 0; { BPTR n = Open("NIL:", MODE_NEWFILE); LONG r = Execute(c[i], 0, n); Close(n); Delay(50); printf("%s: %ld, inits %ld, called %ld", c[i], r, fninits, fncalls); }
        K("the packet", (ULONG)fnpkt); K("the function", (ULONG)myrun + 1); if (fncalls) { static char *n[] = { "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7" }; for (k = 0; k < 15; k++) printf(" %s=%s/%lx", n[k], fnregs[k] == (ULONG)fnpkt ? "PACKET" : fnregs[k] == (ULONG)MKBADDR(fnpkt) ? "PACKETB" : L(fnregs[k]), fnregs[k]); printf(" ret %lx stack %lx %lx sp %lx", fnstack[0], fnstack[1], fnstack[2], fnregs[15]); } nknown -= 2; printf("\n"); fflush(stdout); }
    SetFunction((struct Library *)DOSBase, -936, oldrun); SetFunction((struct Library *)DOSBase, -930, oldnew);
}
static void pspeed(void)
{
    static char *n[] = { "CreateNewProc", "RunCommand", "System", "Execute" }; int i; BPTR nil = Open("NIL:", MODE_NEWFILE); static void (*zero)(void); extern void nothing(void); __asm("bra.s 1f\n_nothing: moveq #0,d0\n rts\n1:"); (void)zero; pseg = mkseg(nothing); SelectInput(nil);
    for (i = 0; i < 4; i++) { struct DateStamp a, b; LONG c = 0; DateStamp(&a); do DateStamp(&b); while (b.ds_Tick == a.ds_Tick); a = b; do { int j; for (j = 0; j < 2; j++) if (i == 0) { struct TagItem *t = tags; T(NP_Entry, nothing); T(NP_Priority, 1); T(TAG_DONE, 0); CreateNewProc(tags); } else if (i == 1) RunCommand(pseg, 4000, "x\n", 2); else if (i == 2) SystemTagList("Cd >NIL:", 0); else Execute("Cd >NIL:", 0, 0); c += 2; DateStamp(&b); } while ((b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick < 150); printf("%-14s %ld a second\n", n[i], c / 3); }
}
int main(int c, char **v)
{
    static struct { char *n; void (*f)(void); } g[] = { { "kid", kids }, { "kidcli", kidcli }, { "kidend", kidend }, { "kidbad", kidbad }, { "crproc", crproc }, { "runcmd", runcmd }, { "sysraw", sysraw }, { "sysinit", sysinit }, { "asyraw", asyraw }, { "asyinit", asyinit }, { "newcli", newcli }, { "runpkt", runpkt }, { "sysnull", sysnull }, { "sysreal", sysreal }, { "initfn", initfn }, { "runmsg", runmsg }, { "zero", zero0 }, { "numbers", numbers }, { "builtin", builtin }, { "syscon", syscon }, { "opts", opts }, { "endzero", endzero }, { "argerr", argerr }, { "argeof", argeof }, { "crash1", crash1 }, { "crash2", crash2 }, { "crash3", crash3 }, { "crash4", crash4 }, { "pspeed", pspeed }, { 0 } }; int i, k;
    me = (struct Process *)FindTask(0); parent = (struct Task *)me; mycli = BADDR(me->pr_CLI); setvbuf(stdout, 0, _IOLBF, 400);
    printf("dos.library %d.%d\n", DOSBase->dl_lib.lib_Version, DOSBase->dl_lib.lib_Revision); setup(); if (c > 1 && !strcmp(v[1], "kidcli")) ; shsegm = mkseg(fakeshell); K("fake shell", shsegm); AddSegment("mysh", shsegm, 1); AddSegment("mysh2", shsegm, CMD_SYSTEM); (void)segbuf;
    for (k = 1; k < c; k++) for (i = 0; g[i].n; i++) if (!strcmp(v[k], g[i].n)) { printf("== %s\n", g[i].n); g[i].f(); }
    printf("ended\n"); fflush(stdout); if (c > 1 && (!strcmp(v[1], "runpkt") || !strcmp(v[1], "newcli"))) Wait(0); return 0;
}
