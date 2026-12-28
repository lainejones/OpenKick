/* SPDX-License-Identifier: MPL-2.0 */
/* ldcmp [scene ...]: libraries and devices from disk (ramlib): what comes back, and every call of dos.library that is made for it, for tests/ldtest.py */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#define EB (*(struct ExecBase **)4)
struct ent { UBYTE what; BYTE pri; char task[20], text[60], cd[60]; LONG res, win, err; }; static struct ent *lg; static volatile int n, on; static struct Task *me;
static APTR oLoad, oNew, oUn, oLock, oOpen, oCd; static int nest;
static LONG call1(APTR f, LONG d1, LONG d2) { register LONG r __asm("d0"); register LONG a __asm("d1") = d1; register LONG b __asm("d2") = d2; register APTR x __asm("a6") = DOSBase; register APTR g __asm("a0") = f; __asm volatile("jsr (a0)" : "=r"(r), "+r"(a), "+r"(b), "+r"(g) : "r"(x) : "a1", "cc", "memory"); return r; }
static void put(UBYTE what, const char *t, LONG res) { struct Process *p = (struct Process *)FindTask(NULL); struct ent *e; LONG err = p->pr_Result2; if (!on || n >= 60) return; Forbid(); e = &lg[n++]; Permit(); e->what = what; e->pri = p->pr_Task.tc_Node.ln_Pri; strncpy(e->task, (struct Task *)p == me ? "caller" : p->pr_Task.tc_Node.ln_Name, 19); strncpy(e->text, t ? t : "", 59); e->res = res != 0; e->win = (LONG)p->pr_WindowPtr; e->err = err; e->cd[0] = 0; nest = 1; if (p->pr_CurrentDir) NameFromLock(p->pr_CurrentDir, e->cd, 60); else strcpy(e->cd, "-"); nest = 0; p->pr_Result2 = err; }
static LONG pLoad(register LONG a __asm("d1")) { LONG r = call1(oLoad, a, 0); put('L', (char *)a, r); return r; }
static LONG pNew(register LONG a __asm("d1"), register LONG b __asm("d2")) { LONG r = call1(oNew, a, b); put('N', (char *)a, r); return r; }
static LONG pUn(register LONG a __asm("d1")) { LONG r = call1(oUn, a, 0); put('U', NULL, 1); return r; }
static LONG pLock(register LONG a __asm("d1"), register LONG b __asm("d2")) { LONG r = call1(oLock, a, b); if (!nest) put('K', (char *)a, r); return r; }
static LONG pOpen(register LONG a __asm("d1"), register LONG b __asm("d2")) { LONG r = call1(oOpen, a, b); if (!nest) put('O', (char *)a, r); return r; }
static APTR oAdd, oInit;
static ULONG call2(APTR f, APTR a1, ULONG d1) { register ULONG r __asm("d0"); register APTR a __asm("a1") = a1; register ULONG b __asm("d1") = d1; register struct ExecBase *x __asm("a6") = EB; register APTR g __asm("a0") = f; __asm volatile("jsr (a0)" : "=r"(r), "+r"(a), "+r"(b), "+r"(g) : "r"(x) : "cc", "memory"); return r; }
static BOOL noted(void) { struct Task *t = FindTask(NULL); return t->tc_Node.ln_Type == NT_PROCESS; }
static void pAdd(register struct Library *l __asm("a1")) { call2(oAdd, l, 0); if (noted()) put('A', l->lib_Node.ln_Name, 1); }
static ULONG pInit(register struct Resident *m __asm("a1"), register ULONG seg __asm("d1")) { ULONG r = call2(oInit, m, seg); if (noted()) put('I', m->rt_Name, r); return r; }
static void patch(BOOL yes) { Forbid(); if (yes) { oAdd = SetFunction((struct Library *)EB, -396, (APTR)pAdd); oInit = SetFunction((struct Library *)EB, -102, (APTR)pInit); oLoad = SetFunction((struct Library *)DOSBase, -150, (APTR)pLoad); oNew = SetFunction((struct Library *)DOSBase, -768, (APTR)pNew); oUn = SetFunction((struct Library *)DOSBase, -156, (APTR)pUn); oLock = SetFunction((struct Library *)DOSBase, -84, (APTR)pLock); oOpen = SetFunction((struct Library *)DOSBase, -30, (APTR)pOpen); } else { SetFunction((struct Library *)EB, -396, oAdd); SetFunction((struct Library *)EB, -102, oInit); SetFunction((struct Library *)DOSBase, -150, oLoad); SetFunction((struct Library *)DOSBase, -768, oNew); SetFunction((struct Library *)DOSBase, -156, oUn); SetFunction((struct Library *)DOSBase, -84, oLock); SetFunction((struct Library *)DOSBase, -30, oOpen); } CacheClearU(); Permit(); }
static void begin(void) { memset(lg, 0, 60 * sizeof(*lg)); n = 0; on = 1; }
static void show(void) { int i; on = 0; for (i = 0; i < n; i++) printf("    %c %-8s '%s' in %s: %ld window %ld error %ld pri %d\n", lg[i].what, lg[i].task, lg[i].text, lg[i].cd, lg[i].res, lg[i].win, lg[i].res ? 0 : lg[i].err, lg[i].pri); fflush(stdout); }
static struct Library *has(const char *name) { struct Library *l; Forbid(); l = (struct Library *)FindName(&EB->LibList, name); if (!l) l = (struct Library *)FindName(&EB->DeviceList, name); Permit(); return l; }
static void look(const char *name) { struct Library *l = has(name); if (l) printf("  in memory: %s v%d.%d open %d flags %x started by %s, opened %d closed %d expunge %d other %d\n", l->lib_Node.ln_Name, l->lib_Version, l->lib_Revision, l->lib_OpenCnt, l->lib_Flags, !strcmp((char *)l + 40, me->tc_Node.ln_Name) ? "caller" : (char *)l + 40, ((UWORD *)l)[30], ((UWORD *)l)[31], ((UWORD *)l)[32], ((ULONG *)l)[17] != 0); else printf("  in memory: no\n"); }
static struct Library *lib(const char *name, ULONG ver) { struct Library *l; LONG e; SetIoErr(77); begin(); l = OpenLibrary(name, ver); e = IoErr(); printf(" library '%s' %ld: %s", name, ver, l ? "yes" : "no"); if (l) printf(" %s v%d open %d", l->lib_Node.ln_Name, l->lib_Version, l->lib_OpenCnt); printf(" IoErr %ld\n", l ? 0 : e); show(); return l; }
static void shut(struct Library *l) { if (!l) return; begin(); CloseLibrary(l); printf(" closed\n"); show(); }
static ULONG rl(struct Library *l) { register ULONG r __asm("d0"); register struct Library *a __asm("a1") = l; register struct ExecBase *x __asm("a6") = EB; __asm volatile("jsr -402(a6)" : "=r"(r), "+r"(a) : "r"(x) : "d1", "a0", "cc", "memory"); return r; }
static void rem(const char *name) { struct Library *l = has(name); ULONG r = 0; if (!l) return; begin(); if (l->lib_Node.ln_Type == NT_DEVICE) RemDevice((struct Device *)l); else r = rl(l); printf(" removed, answer %d\n", r != 0); show(); look(name); }
static void once(const char *name, ULONG ver) { struct Library *l = lib(name, ver); if (l) CloseLibrary(l); rem(FilePart(name)); }
static void dev(const char *name) { struct MsgPort *p = CreateMsgPort(); struct IORequest *io = CreateIORequest(p, 48); BYTE r; io->io_Device = (APTR)0x1234; SetIoErr(77); begin(); r = OpenDevice(name, 3, io, 5); printf(" device '%s': %d io_Error %d device %s\n", name, r, io->io_Error, !io->io_Device ? "0" : io->io_Device == (APTR)0x1234 ? "left" : io->io_Device == (APTR)-1 ? "-1" : "set"); show(); if (!r) { begin(); CloseDevice(io); printf(" closed, device %s\n", !io->io_Device ? "0" : io->io_Device == (APTR)-1 ? "-1" : "left"); show(); } DeleteIORequest(io); DeleteMsgPort(p); rem(FilePart(name)); }
static void state(void)
{
    static const WORD v[] = { -552, -408, -414, -444, -450, -402, -438, -420, -396, -432, -684, -198, -534, -810 }; int i; struct Node *k; struct Process *p; struct MsgPort *q; ULONG lo = 0xf80000;
    for (i = 0; i < 14; i++) { ULONG a = *(ULONG *)((UBYTE *)EB + v[i] + 2); struct Resident *r = FindResident("ramlib"); printf("vector %d: %s\n", v[i], r && a >= (ULONG)r && a < (ULONG)r->rt_EndSkip ? "ramlib" : a >= lo ? "ROM" : "RAM"); }
    Forbid(); for (k = (struct Node *)EB->ex_MemHandlers.mlh_Head; k->ln_Succ; k = k->ln_Succ) printf("memory handler pri %d name %s\n", k->ln_Pri, k->ln_Name ? k->ln_Name : "-"); Permit();
    p = (struct Process *)FindTask("ramlib"); if (p) printf("process pri %d type %d state %d stack %ld cli %ld window %ld dir %d home %d console %d fs %d wait %lx\n", p->pr_Task.tc_Node.ln_Pri, p->pr_Task.tc_Node.ln_Type, p->pr_Task.tc_State, p->pr_StackSize, p->pr_CLI, (LONG)p->pr_WindowPtr, p->pr_CurrentDir != 0, p->pr_HomeDir != 0, p->pr_ConsoleTask != 0, p->pr_FileSystemTask != 0, p->pr_Task.tc_SigWait); else printf("no process\n");
    q = FindPort("ramlib"); printf("port %d\n", q != NULL);
}
static void s_order(void)
{
    lib("nowhere.library", 0); lib("nowhere.library", 9); once("libs.library", 0); once("cur.library", 0); once("curlibs.library", 0); once("prog.library", 0); once("proglibs.library", 0); once("both.library", 0); once("both.library", 3); once("both.library", 5); once("both.library", 9);
}
static void s_path(void) { lib("nowhere/a.library", 0); lib("LIBS:nowhere.library", 0); once("LIBS:libs.library", 0); once("libs/curlibs.library", 0); once("Test:cur/cur.library", 0); once("sub/deep.library", 0); once("LIBS:sub/deep.library", 0); lib("", 0); lib("LIBS:", 0); lib("sub/", 0); lib("sub", 0); once("LIBS.library", 0); once(":cur/cur.library", 0); once("/cur/cur.library", 0); }
static void s_bad(void) { struct Library *l; lib("notag.library", 0); lib("fail.library", 0); lib("text.library", 0); once("asdev.library", 0); look("asdev.library"); l = lib("other.library", 0); look("other.library"); look("quite.library"); shut(l); rem("quite.library"); once("bare.library", 0); lib("empty.library", 0); once("two.library", 0); }
static void s_again(void)
{
    struct Library *a, *b; a = lib("libs.library", 0); b = lib("libs.library", 4); shut(b); b = lib("libs.library", 9); shut(a); look("libs.library"); b = lib("libs.library", 9); look("libs.library"); b = lib("LIBS:libs.library", 0); shut(b); b = lib("LIBS.LIBRARY", 0); look("LIBS.LIBRARY"); shut(b); rem("libs.library"); rem("LIBS.LIBRARY");
    printf("newer on disk\n"); SystemTagList("Copy Test:libs/libs.library Test:libs/new.library", NULL); a = lib("ver.library", 0); shut(a); Rename("Test:libs/ver.library", "Test:libs/ver.old"); Rename("Test:libs/ver.new", "Test:libs/ver.library"); b = lib("ver.library", 9); look("ver.library"); shut(b); a = lib("ver.library", 0); b = lib("ver.library", 9); shut(b); shut(a); rem("ver.library");
}
static void s_quick(void) { struct Library *a = lib("quick.library", 0), *b = lib("quick.library", 0); shut(a); shut(b); look("quick.library"); a = lib("stay.library", 0); shut(a); rem("stay.library"); look("stay.library"); a = lib("libs.library", 0); rem("libs.library"); shut(a); look("libs.library"); }
static void s_device(void) { dev("one.device"); dev("nowhere.device"); dev("DEVS:one.device"); dev("DEVS:sub/deep.device"); dev("sub/deep.device"); dev("cur.device"); dev("prog.device"); dev("fail.device"); dev("notag.device"); dev("libs.library"); dev(""); lib("one.device", 0); rem("one.device"); }
static void s_window(void) { APTR w = me->tc_Node.ln_Type == NT_PROCESS ? ((struct Process *)me)->pr_WindowPtr : NULL; ((struct Process *)me)->pr_WindowPtr = (APTR)-1; lib("NOVOL:a.library", 0); dev("NOVOL:a.device"); once("libs.library", 0); ((struct Process *)me)->pr_WindowPtr = w; }
static struct Task *mum; static BYTE sigb; static struct Library *got[3]; static volatile int left; static const char *want; static void kid(void) { int i; struct ExecBase *SysBase = EB; struct Library *l; (void)SysBase; Forbid(); i = --left; Permit(); l = OpenLibrary(want, 0); got[i] = l; Forbid(); Signal(mum, 1L << sigb); Permit(); }
static void kidwait(void) { struct Task *t = FindTask(NULL); kid(); (void)t; Wait(0); }
static void s_task(void)
{
    struct Task *t; UBYTE *st; int i; mum = me; sigb = AllocSignal(-1); t = AllocMem(sizeof(*t), MEMF_PUBLIC | MEMF_CLEAR); st = AllocMem(8192, MEMF_PUBLIC | MEMF_CLEAR); t->tc_SPLower = st; t->tc_SPUpper = st + 8192; t->tc_SPReg = st + 8190; t->tc_Node.ln_Type = NT_TASK; t->tc_Node.ln_Name = "plain"; want = "libs.library"; left = 1; begin(); AddTask(t, (APTR)kidwait, NULL); Wait(1L << sigb); printf(" from a task: %s\n", got[0] ? "yes" : "no"); show(); look("libs.library"); Delay(5); RemTask(t); if (got[0]) CloseLibrary(got[0]); rem("libs.library");
    left = 3; begin(); for (i = 0; i < 3; i++) CreateNewProcTags(NP_Entry, (ULONG)kid, NP_Name, (ULONG)"kid", NP_StackSize, 6000, TAG_END); while (!(got[0] && got[1] && got[2]) && i < 300) { Delay(2); i++; } on = 0; printf(" three at once: %d %d %d, one library %d, loaded %d times\n", got[0] != 0, got[1] != 0, got[2] != 0, got[0] == got[1] && got[1] == got[2], n); look("libs.library"); for (i = 0; i < 3; i++) if (got[i]) CloseLibrary(got[i]); rem("libs.library"); FreeSignal(sigb);
}
static void s_memory(void)
{
    struct Library *a = lib("libs.library", 0), *b = lib("stay.library", 0), *c = lib("ver.library", 0); APTR p; shut(a); shut(b); begin(); p = AllocMem(0x7ffffff0, MEMF_PUBLIC); printf(" all the memory: %d\n", p != NULL); Delay(10); show(); look("libs.library"); look("stay.library"); look("ver.library"); shut(c); begin(); p = AllocVec(0x7ffffff0, MEMF_CHIP); printf(" again: %d\n", p != NULL); Delay(10); show(); look("ver.library"); rem("stay.library");
    { struct MsgPort *q = CreateMsgPort(); struct IORequest *io = CreateIORequest(q, 48); if (!OpenDevice("one.device", 0, io, 0)) CloseDevice(io); DeleteIORequest(io); DeleteMsgPort(q); look("one.device"); begin(); AllocMem(0x7ffffff0, MEMF_FAST); Delay(10); printf(" devices\n"); show(); look("one.device"); }
    a = lib("libs.library", 0); shut(a); begin(); Forbid(); p = AllocMem(0x7ffffff0, MEMF_PUBLIC); Permit(); printf(" under Forbid\n"); show(); look("libs.library"); Delay(10); look("libs.library"); a = lib("libs.library", 0); shut(a); p = AllocMem(0x7ffffff0, MEMF_PUBLIC | 0x80000000UL); look("libs.library");
}
static void s_old(void)
{
    struct Library *a = lib("ver.library", 0), *b; look("ver.library"); b = lib("ver.library", 9); look("ver.library"); (void)b; shut(a); look("ver.library"); a = lib("ver.library", 0); shut(a); look("ver.library"); lib("ver.library", 9); look("ver.library"); lib("ver.library", 9); look("ver.library"); a = lib("ver.library", 0); look("ver.library"); shut(a); look("ver.library"); rem("ver.library");
    a = lib("stay.library", 0); lib("stay.library", 9); look("stay.library"); shut(a); look("stay.library"); a = lib("stay.library", 3); shut(a); look("stay.library"); a = lib("libs.library", 0); b = lib("LIBS:libs.library", 0); shut(b); b = lib("Test:libs/libs.library", 0); shut(b); b = lib("nowhere/libs.library", 0); shut(b); b = lib("LIBS:libs.library", 9); shut(b); look("libs.library"); shut(a); rem("libs.library");
}
static void res(const char *n) { fflush(stdout);  struct Resident *r = FindResident(n); struct Library *l = has(n); printf("%s: resident %d flags %x pri %d, in memory %d\n", n, r != 0, r ? r->rt_Flags : 0, r ? r->rt_Pri : 0, l != 0); }
static void s_rom(void)
{
    static const char *n[] = { "gadtools.library", "mathffp.library", "mathieeesingbas.library", "keymap.library", "icon.library", "workbench.library", "ramdrive.device", "carddisk.device", "audio.device" }; int i; struct Library *a; for (i = 0; i < 9; i++) { res(n[i]); if (i < 6) { a = lib(n[i], 0); shut(a); } else dev(n[i]); res(n[i]); }
    lib("gadtools.library", 60); lib("LIBS:gadtools.library", 0); lib("mathffp.library", 60); lib("layers.library", 0); lib("LIBS:layers.library", 0); res("dos.library"); lib("GadTools.library", 0); lib("sub/gadtools.library", 0);
}
static void s_romver(void) { struct Library *a; res("mathffp.library"); a = lib("mathffp.library", 60); look("mathffp.library"); shut(a); rem("mathffp.library"); res("gadtools.library"); a = lib("gadtools.library", 60); shut(a); res("gadtools.library"); a = lib("LIBS:mathffp.library", 0); shut(a); a = lib("mathffp.library", 40); shut(a); a = lib("mathffp.library", 60); shut(a); res("mathffp.library"); }
static void s_nest(void)
{
    static char big[300]; struct Library *a; int i; BYTE p; a = lib("needs.library", 0); look("needs.library"); look("libs.library"); shut(a); rem("needs.library"); rem("libs.library"); a = lib("needsno.library", 0); look("needsno.library"); shut(a); rem("needsno.library");
    for (i = 0; i < 280; i++) big[i] = 'a' + i % 26; strcpy(big + 20, ".library"); lib(big, 0); big[28] = 'x'; strcpy(big + 200, ".library"); lib(big, 0); big[208] = 'x'; big[280] = 0; lib(big, 0);
    p = SetTaskPri(me, 3); once("libs.library", 0); SetTaskPri(me, -5); once("libs.library", 0); SetTaskPri(me, p); lib("sub/../libs.library", 0); lib("libs.library ", 0); lib("sub:libs.library", 0); lib("NIL:", 0);
}
static void s_flush(void)
{
    struct Library *a = lib("libs.library", 0), *b = lib("stay.library", 0), *c = lib("ver.library", 0), *d = lib("both.library", 0), *e = lib("quick.library", 0); APTR p; ULONG f = AvailMem(MEMF_LARGEST); int i; shut(a); shut(b); shut(d); printf("just enough\n"); p = AllocMem(f + 8, MEMF_PUBLIC); printf(" %d\n", p != 0); if (p) FreeMem(p, f + 8); look("libs.library"); look("stay.library"); look("ver.library"); look("both.library"); look("quick.library");
    for (i = 0; i < 3; i++) { AllocMem(0x7ffffff0, MEMF_PUBLIC); look("stay.library"); look("ver.library"); } b = lib("stay.library", 0); look("stay.library"); shut(b); look("stay.library"); AllocMem(0x7ffffff0, MEMF_PUBLIC); look("stay.library"); shut(c); shut(e); look("ver.library"); AllocMem(0x7ffffff0, MEMF_CHIP); look("ver.library"); look("stay.library");
}
static void s_tag(void) { static const char *n[] = { "tagname.library", "othertag.library", "tagver.library", "libver.library", "tagtype.library", "libtype.library" }; int i; for (i = 0; i < 6; i++) { struct Library *l = lib(n[i], i == 2 || i == 3 ? 5 : 0); look(n[i]); look("real.library"); shut(l); rem(n[i]); rem("real.library"); } }
static void s_prio(void) { static const BYTE p[] = { 3, -5, 12 }; int i; for (i = 0; i < 3; i++) { BYTE o = SetTaskPri(me, p[i]); once("libs.library", 0); SetTaskPri(me, o); } }
static void s_long(void) { static char b[300]; int i, k; for (k = 180; k < 280; k++) { for (i = 0; i < k; i++) b[i] = 'a'; b[k] = 0; begin(); { struct Library *l = OpenLibrary(b, 0); on = 0; if (n != 2) { printf("length %d: %d calls, %d\n", k, n, l != 0); break; } } } }
static void s_little(void)
{
    static const char *nm[] = { "big1.library", "big2.library", "big3.library" }; static struct { APTR p; ULONG n; } b[200]; struct Library *l; int i, k, c = 0; ULONG f; char is[4][3]; APTR p[4]; for (i = 0; i < 3; i++) { l = lib(nm[i], 0); shut(l); }
    Forbid(); while (c < 200 && (f = AvailMem(MEMF_PUBLIC | MEMF_LARGEST)) >= 30000) { if (!(b[c].p = AllocMem(f, MEMF_PUBLIC))) break; b[c++].n = f; } for (k = 0; k < 4; k++) { p[k] = AllocMem(60000, MEMF_PUBLIC); for (i = 0; i < 3; i++) is[k][i] = FindName(&EB->LibList, nm[i]) != 0; } for (k = 0; k < 4; k++) if (p[k]) FreeMem(p[k], 60000); while (c--) FreeMem(b[c].p, b[c].n); Permit();
    for (k = 0; k < 4; k++) printf("60000 bytes: %d, in memory %d %d %d\n", p[k] != 0, is[k][0], is[k][1], is[k][2]);
}
static void s_leak(void)
{
    static const char *nm[] = { "libs.library", "nowhere.library", "fail.library", "notag.library", "tagname.library", "libver.library", "cur.library", "text.library", "needsno.library" }; int i, k; ULONG f; struct Library *l; LONG d[9]; struct MsgPort *q = CreateMsgPort(); struct IORequest *io = CreateIORequest(q, 48);
    l = OpenLibrary("libs.library", 0); printf("opened by %s\n", ((struct Task **)l)[18] == me ? "the caller" : "ramlib"); CloseLibrary(l); OpenDevice("one.device", 0, io, 0); printf("device opened by %s\n", ((struct Task **)io->io_Device)[18] == me ? "the caller" : "ramlib"); CloseDevice(io); on = 0; fflush(stdout);
    for (i = 0; i < 9; i++) { for (k = 0; k < 12; k++) { if (k == 2) { AllocMem(0x7ffffff0, MEMF_PUBLIC); f = AvailMem(0); } if ((l = OpenLibrary(nm[i], i == 5 ? 5 : 0))) CloseLibrary(l); if (!OpenDevice(k & 1 ? "one.device" : "nowhere.device", 0, io, 0)) CloseDevice(io); AllocMem(0x7ffffff0, MEMF_PUBLIC); } d[i] = f - AvailMem(0); }
    for (i = 0; i < 9; i++) printf("%s: %ld bytes missing after 10 times\n", nm[i], d[i]); DeleteIORequest(io); DeleteMsgPort(q);
}
static const struct { const char *n; void (*f)(void); } scenes[] = { { "state", state }, { "order", s_order }, { "path", s_path }, { "bad", s_bad }, { "again", s_again }, { "quick", s_quick }, { "device", s_device }, { "window", s_window }, { "task", s_task }, { "memory", s_memory }, { "old", s_old }, { "rom", s_rom }, { "romver", s_romver }, { "nest", s_nest }, { "flush", s_flush }, { "tag", s_tag }, { "prio", s_prio }, { "long", s_long }, { "little", s_little }, { "leak", s_leak } };
int main(int c, char **v)
{
    int i, k; BPTR l, o; me = FindTask(NULL); lg = AllocMem(60 * sizeof(*lg), MEMF_PUBLIC | MEMF_CLEAR); if (!(l = Lock("Test:cur", SHARED_LOCK))) return 20; o = CurrentDir(l); patch(TRUE);
    for (k = 0; k < 20; k++) for (i = 1; i < c || c == 1 && i == 1; i++) if (c == 1 || !strcmp(v[i], scenes[k].n)) { printf("== %s\n", scenes[k].n); fflush(stdout); scenes[k].f(); fflush(stdout); }
    patch(FALSE); CurrentDir(o); UnLock(l); FreeMem(lg, 60 * sizeof(*lg)); printf("ended\n"); return 0;
}
