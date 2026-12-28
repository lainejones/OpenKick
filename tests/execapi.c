/* SPDX-License-Identifier: MPL-2.0 */
/* execapi - goes through exec.library's calls and prints what comes out, without addresses, so that the output of two ROMs can be compared (tests/execcmp.py) */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/semaphores.h>
#include <exec/devices.h>
#include <exec/io.h>
#include <exec/interrupts.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>

static void __attribute__((noinline, noclone)) p(const char *f, ...) { va_list a; va_start(a, f); VPrintf((STRPTR)f, (APTR)a); va_end(a); Flush(Output()); }
static int lim = 99;
#define SP(t) if (atoi(t) > lim) return;
static ULONG spwas;

#define E SysBase

/* ---- memory: the shape of the free list of a header of our own */
static ULONG buf[1024];
static void shape(const char *t, struct MemHeader *h)
{
	struct MemChunk *c;
	p("%s: free %ld:", (ULONG)t, h->mh_Free);
	for (c = h->mh_First; c; c = c->mc_Next) p(" %ld+%ld", (ULONG)c - (ULONG)h->mh_Lower, c->mc_Bytes);
	p("\n");
}
static void memory(void)
{
	struct MemHeader h; APTR a[20]; ULONG i, r = 12345; static struct { struct Node n; UWORD num; struct MemEntry e[3]; } ml; struct MemList *m; ULONG base = ((ULONG)buf + 7) & ~7;
	memset(&h, 0, sizeof h); h.mh_Lower = h.mh_First = (APTR)base; h.mh_Upper = (APTR)(base + 4000); h.mh_Free = 4000; h.mh_First->mc_Next = 0; h.mh_First->mc_Bytes = 4000;
	for (i = 0; i < 20; i++) { r = r * 1103515245 + 12345; a[i] = Allocate(&h, (r >> 16) % 300); p("%ld ", a[i] ? (ULONG)a[i] - base : -1); }
	p("\n"); shape("filled", &h);
	r = 12345;
	for (i = 0; i < 20; i++) { r = r * 1103515245 + 12345; if (i % 3 && a[i]) { Deallocate(&h, a[i], (r >> 16) % 300); shape("free", &h); } }
	p("exact %ld, too much %ld, 0 %ld\n", Allocate(&h, 8) != 0, Allocate(&h, 4000) != 0, Allocate(&h, 0) != 0); shape("end", &h);
	{ static const ULONG z[] = { 1, 7, 8, 9, 65528, 65529, 65535, 65536, 65537, 65543, 65544, 131071, 131072, 131073, 262144, 393216, 0xFFFFFFF8, 0xFFFFFFF9, 0xFFFFFFFF }; static const ULONG q[] = { 0, MEMF_CHIP, MEMF_CLEAR, MEMF_REVERSE }; int u, v;	/* the lower half 0 after rounding */
		for (v = 0; v < 4; v++) { p("sizes, flags %lx:", q[v]); for (u = 0; u < 19; u++) { ULONG f0 = AvailMem(0), t = 0, w; UBYTE *x = AllocMem(z[u], q[v]); if (x && v == 2) for (w = 0; w < z[u]; w++) t |= x[w]; p(" %lx %ld %ld %lx", z[u], (ULONG)!!x, f0 - AvailMem(0), t); if (x) FreeMem(x, z[u]); } p("\n"); } }
	{ UBYTE *x = AllocMem(4096, MEMF_PUBLIC | MEMF_CLEAR), *y; ULONG s = 0;
	  for (i = 0; i < 4096; i++) s += x[i]; p("clear %ld\n", s);
	  FreeMem(x, 4096); y = AllocAbs(100, x + 5); p("abs %ld", (ULONG)y - (ULONG)x); if (y) { p(" again %ld", AllocAbs(8, x) != 0); FreeMem(y, 100); } p(" nowhere %ld\n", AllocAbs(16, (APTR)0xF80000) != 0); }
	p("type rom %lx stack %lx chip %lx 0 %lx\n", TypeOfMem((APTR)0xF80000), TypeOfMem(FindTask(0)) != 0, TypeOfMem((APTR)0x10000), TypeOfMem(0));
	p("alloc 0: %ld, huge %ld, fast+chip %ld, vec 0: %ld\n", AllocMem(0, 0) != 0, AllocMem(0x7FFFFFF0, 0) != 0, AllocMem(100, MEMF_CHIP | MEMF_FAST) != 0, AllocVec(0, 0) != 0);
	{ ULONG f = AvailMem(MEMF_CHIP); APTR x = AllocMem(1, MEMF_CHIP), y = AllocMem(1000, MEMF_CHIP | MEMF_REVERSE); p("fast total %ld ", AvailMem(MEMF_FAST | MEMF_TOTAL)); p("chip total %ld, 1 byte %ld, reverse above %ld", AvailMem(MEMF_CHIP | MEMF_TOTAL), f - AvailMem(MEMF_CHIP) - 1000, (ULONG)y > (ULONG)x);
	  FreeMem(x, 1); FreeMem(y, 1000); p(" back %ld, largest<=all %ld\n", f - AvailMem(MEMF_CHIP), AvailMem(MEMF_CHIP | MEMF_LARGEST) <= f); }
	ml.num = 3; ml.e[0].me_Reqs = MEMF_CHIP; ml.e[0].me_Length = 100; ml.e[1].me_Reqs = MEMF_PUBLIC | MEMF_CLEAR; ml.e[1].me_Length = 0; ml.e[2].me_Reqs = MEMF_PUBLIC; ml.e[2].me_Length = 50;
	m = AllocEntry((struct MemList *)&ml); p("entry %ld n %ld len %ld %ld %ld type %ld", (LONG)m > 0, m->ml_NumEntries, m->ml_ME[0].me_Length, m->ml_ME[1].me_Length, m->ml_ME[2].me_Length, TypeOfMem(m->ml_ME[0].me_Addr) & MEMF_CHIP); FreeEntry(m);
	ml.e[1].me_Length = 0x7FFFFFF0; m = AllocEntry((struct MemList *)&ml); p(" fails %lx\n", (ULONG)m);
	{ APTR q = CreatePool(MEMF_PUBLIC | MEMF_CLEAR, 1000, 500), x[30]; ULONG bad = 0; p("pool %ld, wrong one %ld\n", q != 0, CreatePool(0, 100, 200) != 0);
	  for (i = 0; i < 30; i++) { x[i] = AllocPooled(q, 40 * i + 1); if (!x[i]) bad++; else memset(x[i], 0x55, 40 * i + 1); }
	  for (i = 0; i < 30; i += 2) FreePooled(q, x[i], 40 * i + 1);
	  p("pool bad %ld\n", bad); DeletePool(q); }
	{ APTR q = CreatePool(MEMF_PUBLIC, 1000, 500), x[4]; ULONG f0 = AvailMem(MEMF_PUBLIC), f1, f2; x[0] = AllocPooled(q, 40); f1 = AvailMem(MEMF_PUBLIC); FreePooled(q, x[0], 40); f2 = AvailMem(MEMF_PUBLIC); p("empty puddle: took %ld, stays %ld\n", f0 - f1, f0 - f2);
	  x[0] = AllocPooled(q, 500); x[1] = AllocPooled(q, 500); x[2] = AllocPooled(q, 480); f1 = AvailMem(MEMF_PUBLIC); FreePooled(q, x[0], 500); FreePooled(q, x[1], 500); f2 = AvailMem(MEMF_PUBLIC); p("three: took %ld, two back stays %ld", f0 - f1, f0 - f2); FreePooled(q, x[2], 480); p(" all back %ld", f0 - AvailMem(MEMF_PUBLIC)); x[0] = AllocPooled(q, 600); p(" large %ld", f0 - AvailMem(MEMF_PUBLIC)); FreePooled(q, x[0], 600); p(" back %ld\n", f0 - AvailMem(MEMF_PUBLIC)); DeletePool(q); }
}

/* ---- lists */
static void names(const char *t, struct List *l) { struct Node *n; p("%s:", (ULONG)t); for (n = l->lh_Head; n->ln_Succ; n = n->ln_Succ) p(" %s%ld", (ULONG)n->ln_Name, n->ln_Pri); p(" |"); for (n = l->lh_TailPred; n->ln_Pred; n = n->ln_Pred) p(" %s", (ULONG)n->ln_Name); p("\n"); }
static void lists(void)
{
	static struct Node n[8]; struct List l; int i; static char *nm[] = { "a", "b", "c", "a", "e", "ab", "", "b" }; static BYTE pr[] = { 0, 5, -5, 0, 127, -128, 5, 0 };
	l.lh_Head = (APTR)&l.lh_Tail; l.lh_Tail = 0; l.lh_TailPred = (APTR)&l.lh_Head;
	p("empty %ld %ld %ld\n", RemHead(&l) != 0, RemTail(&l) != 0, FindName(&l, "a") != 0);
	for (i = 0; i < 8; i++) { n[i].ln_Name = nm[i]; n[i].ln_Pri = pr[i]; Enqueue(&l, &n[i]); }
	names("queue", &l); p("find %ld %ld %ld %ld\n", FindName(&l, "a") == &n[0], FindName((struct List *)&n[0], "a") == &n[3], FindName(&l, "A") != 0, FindName(&l, "") == &n[6]);
	Remove(&n[1]); names("removed", &l); Insert(&l, &n[1], &n[0]); names("insert", &l); Remove(&n[1]); Insert(&l, &n[1], 0); names("first", &l); Remove(&n[1]); Insert(&l, &n[1], l.lh_TailPred); names("last", &l);
	p("head %s tail %s\n", (ULONG)RemHead(&l)->ln_Name, (ULONG)RemTail(&l)->ln_Name); names("rest", &l); AddHead(&l, &n[1]); AddTail(&l, &n[4]); names("added", &l);
}

/* ---- RawDoFmt */
static void put(void) { __asm volatile("move.b d0,(a3)+"); }
static void one(const char *f, APTR d, ULONG len) { char b[200]; ULONG e; memset(b, 0x7E, sizeof b); e = (ULONG)RawDoFmt((STRPTR)f, d, (VOID (*)())put, b); b[199] = 0; p("[%s] {%s} next %ld want %ld\n", (ULONG)f, (ULONG)b, e - (ULONG)d, len); }
static void format(void)
{
	static struct { WORD w; LONG l; char *s; UWORD u, x; ULONG lx; UWORD c; } d = { -123, -2147483647, "text", 65535, 0xBEEF, 0xDEADBEEF, 'Q' }; static LONG z[4]; static UBYTE bs[] __attribute__((aligned(4))) = "\5hello"; static UBYTE b0[] __attribute__((aligned(4))) = "\6hello"; ULONG q[4]; static WORD w[] = { 0, 7, -7, 100, -100, 32767, -32768 }; int i;
	static const char *num[] = { "%d", "%5d", "%-5d|", "%05d", "%-05d|", "%.2d", "%5.2d", "%u", "%x", "%X", "%04x", "%c", "%D", "%U", "%08x", "%1d", "%.0d", "%i", "%o", "%%d", "%", "a%", "%5", "%l", "%ld", "%lu", "%lx", "%lX", "%08lx", "%12ld", "%-12ld|", "%012ld", "%ld %ld", "%lc", "%5c", "%-5c|", "%05c", "%*d", "%+d", "% d", "%#x", "%hd", "%lld", "%-0ld|", "%0-5d", "%10.3ld" };
	one("%d %ld %s %u %x %lx %c", &d, sizeof d);
	for (i = 0; i < sizeof num / sizeof *num; i++) { int k; for (k = 0; k < 7; k++) { z[0] = ((LONG)w[k] << 16) | (UWORD)w[6 - k]; z[1] = 0x41424344; one(num[i], z, 4); } }
	{ static const char *sf[] = { "%s", "%10s|", "%-10s|", "%.2s", "%10.2s|", "%-10.2s|", "%010s", "%.0s|", "%ls", "%3s" }; for (i = 0; i < 10; i++) { q[0] = (ULONG)"abcdef"; one(sf[i], q, 4); q[0] = (ULONG)""; one(sf[i], q, 4); q[0] = 0; one(sf[i], q, 4); } }
	{ static const char *bf[] = { "%b", "%10b|", "%-10b|", "%.2b", "%10.2b|", "%lb" }; for (i = 0; i < 6; i++) { q[0] = (ULONG)bs >> 2; one(bf[i], q, 4); q[0] = (ULONG)b0 >> 2; one(bf[i], q, 4); q[0] = 0; one(bf[i], q, 4); } }
}

/* ---- libraries, residents */
static volatile ULONG v[8];
static LONG order[16], *op;
static ULONG lopen(void) { register struct Library *l __asm("a6"); __asm volatile("" : "=a"(l)); l->lib_OpenCnt++; return (ULONG)l; }
static ULONG lclose(void) { register struct Library *l __asm("a6"); __asm volatile("" : "=a"(l)); l->lib_OpenCnt--; return 0; }
static ULONG lexp(void) { v[6]++; return 0; }
static ULONG lnull(void) { return 0; }
static ULONG l1(void) { return 1; }
static ULONG l2(void) { return 2; }
static APTR lf[] = { lopen, lclose, lexp, lnull, l1, (APTR)-1 };
static APTR linit(void) { register struct Library *l __asm("d0"); register ULONG seg __asm("a0"); register struct ExecBase *e __asm("a6"); struct Library *q; __asm volatile("" : "=d"(l), "=a"(seg), "=a"(e)); q = l; p("init: seg %lx exec %ld name %ld flags %lx neg %ld pos %ld v %ld\n", seg, (ULONG)e == *(ULONG *)4, q->lib_Node.ln_Name != 0, q->lib_Flags, q->lib_NegSize, q->lib_PosSize, q->lib_Version); return q; }
static void node(const char *t, struct Library *l) { p("%s: type %ld pri %ld '%s' flags %lx ver %ld.%ld id %s open %ld\n", (ULONG)t, l->lib_Node.ln_Type, l->lib_Node.ln_Pri, l->lib_Node.ln_Name ? (ULONG)l->lib_Node.ln_Name : (ULONG)"-", l->lib_Flags, l->lib_Version, l->lib_Revision, l->lib_IdString ? (ULONG)l->lib_IdString : (ULONG)"-", l->lib_OpenCnt); }
static UWORD istab[] = { 0xA008, 0x0900, 0x9014, 0x0007, 0x800A, 0, 0, 0xE000, 40, 0x4100, 0xD000, 42, 0x1234, 0xC000, 44, 0x5678, 0x9ABC, 0x2303, 0x0405, 0x0600, 0x4202, 0xAABB, 0xCCDD, 0x5101, 0x1122, 0x6177, 0 };
static struct Resident rt; static APTR at[4];
static void libraries(void)
{
	struct Library *l, *o; ULONG i; static UBYTE m[96]; APTR old; ULONG (*f)(void);
	*(APTR *)&istab[5] = "api.library";
	memset(m, 0xAA, sizeof m); InitStruct(istab, m, 90); p("initstruct:"); for (i = 0; i < 96; i++) if (i < 10 || i > 13) p(" %02lx", m[i]); p("\n");
	l = MakeLibrary(lf, istab, (ULONG (*)())linit, 70, 0x1234); node("made", l); p("entry1 %lx\n", *(UWORD *)((UBYTE *)l - 30));
	l->lib_Node.ln_Type = 0; l->lib_Flags = LIBF_SUMUSED; AddLibrary(l); node("added", l); o = OpenLibrary("api.library", 7); p("open %ld", o == l); p(" newer %ld", OpenLibrary("api.library", 8) != 0); p(" old %ld cnt %ld\n", OldOpenLibrary("api.library") == l, l->lib_OpenCnt);
	f = (APTR)((UBYTE *)l - 30); p("call %ld", f()); old = SetFunction(l, -30, (ULONG (*)())l2); p(" was %ld now %ld flags %lx sum %ld", old == (APTR)l1, f(), l->lib_Flags, l->lib_Sum != 0);
	{ UWORD s = 0, *w = (UWORD *)l; for (i = l->lib_NegSize / 2; i; i--) s += *--w; p(" sum right %ld %lx %lx\n", s == l->lib_Sum, (ULONG)(UWORD)(s - l->lib_Sum), 0); }
	{ register ULONG d0 __asm("d0"); CloseLibrary(o); __asm volatile("" : "=d"(d0)); i = d0; } p("closed cnt %ld\n", l->lib_OpenCnt); CloseLibrary(l); CloseLibrary(0);
	Remove(&l->lib_Node); FreeMem((UBYTE *)l - l->lib_NegSize, l->lib_NegSize + l->lib_PosSize);
	for (i = 0; i < 3; i++) {
		rt.rt_MatchWord = RTC_MATCHWORD; rt.rt_MatchTag = &rt; rt.rt_Flags = RTF_AUTOINIT; rt.rt_Version = 9; rt.rt_Pri = 3; rt.rt_Type = i == 0 ? NT_LIBRARY : i == 1 ? NT_DEVICE : NT_RESOURCE; rt.rt_Name = "auto.thing"; rt.rt_IdString = "auto id"; rt.rt_Init = at; at[0] = (APTR)40; at[1] = lf; at[2] = 0; at[3] = i == 2 ? 0 : linit;
		l = InitResident(&rt, i ? 0 : 0x4321); node("auto", l); p("in list %ld %ld %ld\n", FindName(&E->LibList, "auto.thing") != 0, FindName(&E->DeviceList, "auto.thing") != 0, OpenResource("auto.thing") != 0);
		Remove(&l->lib_Node); FreeMem((UBYTE *)l - l->lib_NegSize, l->lib_NegSize + l->lib_PosSize);
	}
	{ static struct Node rs; rs.ln_Name = "api.res"; AddResource(&rs); p("resource type %ld", rs.ln_Type); RemResource(&rs); p(" gone %ld\n", OpenResource("api.res") == 0); }
	rt.rt_MatchWord = 1; p("no tag %ld, find %ld %ld\n", InitResident(&rt, 0) != 0, FindResident("dos.library") != 0, FindResident("DOS.library") != 0);
	{ register ULONG d0 __asm("d0"); register APTR a6 __asm("a6"); static const UBYTE tl[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }; for (i = 1; i < 11; i++) { struct Library *x; d0 = tl[i]; a6 = E; __asm volatile("jsr -810(a6)" : "+d"(d0) : "a"(a6) : "d1", "a0", "a1", "cc", "memory"); x = (struct Library *)d0; p("tagged %ld %s\n", i, x ? (ULONG)x->lib_Node.ln_Name : (ULONG)"-"); if (x) CloseLibrary(x); } }
	{ register ULONG d0 __asm("d0"); register APTR a6 __asm("a6") = E; __asm volatile("jsr -816(a6)" : "=d"(d0) : "a"(a6) : "d1", "a0", "a1", "cc", "memory"); i = d0; p("gayle %lx\n", i); }
}

/* ---- messages, tasks, signals */
static struct Task *me; static struct Interrupt si; static struct SignalSemaphore sem;
static ULONG regs[16]; static volatile UWORD log_[64]; static volatile UWORD ln;
#define LOG(x) (log_[ln++] = (x))
static struct Task *start(void (*f)(void), BYTE pri, const char *name)
{
	struct Task *t = AllocMem(sizeof *t + 2000, MEMF_PUBLIC | MEMF_CLEAR);
	t->tc_Node.ln_Type = NT_TASK; t->tc_Node.ln_Pri = pri; t->tc_Node.ln_Name = (char *)name; t->tc_SPLower = t + 1; t->tc_SPUpper = t->tc_SPReg = (UBYTE *)(t + 1) + 2000; t->tc_MemEntry.lh_Head = (APTR)&t->tc_MemEntry.lh_Tail; t->tc_MemEntry.lh_TailPred = (APTR)&t->tc_MemEntry.lh_Head;
	return AddTask(t, (APTR)f, 0);
}
static void done(void) { Signal(me, SIGBREAKF_CTRL_F); }
static void finish(void) { Wait(SIGBREAKF_CTRL_F); Delay(3); }
static void t1(void) { LOG(1); done(); LOG(2); }
static void t2(void) { __asm volatile("movem.l d0-d7/a0-a7,_eregs"); v[0] = *(ULONG *)4; done(); }
ULONG eregs[16];
static void t3(void) { ULONG s; LOG(10); s = Wait(SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D); LOG(11); LOG(s >> 12); LOG(E->ThisTask->tc_SigRecvd >> 12); Signal(me, SIGBREAKF_CTRL_E); Wait(SIGBREAKF_CTRL_E); LOG(12); done(); }
static void tf(void) { LOG(20); ObtainSemaphore(&sem); LOG(21); ReleaseSemaphore(&sem); done(); }
static void ts(void) { LOG(30); ObtainSemaphoreShared(&sem); LOG(31); Signal(me, SIGBREAKF_CTRL_E); Wait(SIGBREAKF_CTRL_D); ReleaseSemaphore(&sem); LOG(32); done(); }
static ULONG excode(void) { register ULONG s __asm("d0"); register APTR d __asm("a1"); ULONG a; APTR b; __asm volatile("" : "=d"(s), "=a"(d)); a = s; b = d; LOG(40); LOG(a >> 12); LOG((ULONG)b); return a; }
static void tx(void) { struct Task *t = FindTask(0); t->tc_ExceptCode = (APTR)excode; t->tc_ExceptData = (APTR)0x77; LOG(SetExcept(SIGBREAKF_CTRL_D, SIGBREAKF_CTRL_D)); Signal(me, SIGBREAKF_CTRL_E); LOG(Wait(SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_E) >> 12); Signal(t, SIGBREAKF_CTRL_D); LOG(41); LOG(t->tc_SigExcept >> 12); LOG(t->tc_SigRecvd >> 12); LOG(t->tc_IDNestCnt); done(); }
static void showlog(const char *t) { UWORD i; p("%s:", (ULONG)t); for (i = 0; i < ln; i++) p(" %ld", log_[i]); p("\n"); ln = 0; }
static ULONG sint(void) { register APTR d __asm("a1"), c __asm("a5"), e __asm("a6"); APTR x, y, z; __asm volatile("" : "=a"(d), "=a"(c), "=a"(e)); x = d; y = c; z = e; v[1]++; v[2] = (ULONG)x; v[3] = y == (APTR)si.is_Code; v[4] = z == *(APTR *)4; return 0; }
static void sprior(void) { register struct Interrupt *d __asm("a1"); UWORD k; __asm volatile("" : "=a"(d)); k = (UWORD)(ULONG)d; LOG(k); }
static void tasks(void)
{
	struct Task *t; ULONG i; static struct Interrupt q[5]; static BYTE pri[] = { 0, 32, -32, 16, -16 };
	p("me type %ld, sigs %lx, by name %ld, no such %ld\n", me->tc_Node.ln_Type, me->tc_SigAlloc & 0xFFFF, FindTask(me->tc_Node.ln_Name) != 0, FindTask("no such task") != 0);
	t = start(t1, 5, "higher"); LOG(3); finish(); showlog("higher"); p("AddTask gives %ld\n", t != 0);
	t = start(t1, -5, "lower"); LOG(3); finish(); showlog("lower");
	start(t2, 5, "regs"); finish(); p("registers of a new task:"); for (i = 0; i < 15; i++) p(" %ld", eregs[i] != 0); p("\n");
	t = start(t3, 1, "sig"); p("state %ld wait %lx sigalloc %lx trap %lx flags %lx idn %ld tdn %ld\n", t->tc_State, t->tc_SigWait, t->tc_SigAlloc, t->tc_TrapAlloc, t->tc_Flags, t->tc_IDNestCnt, t->tc_TDNestCnt);
	Signal(t, SIGBREAKF_CTRL_E); p("still %ld recvd %lx\n", t->tc_State, t->tc_SigRecvd); Signal(t, SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_E); Wait(SIGBREAKF_CTRL_E); finish(); showlog("signal");
	p("pri %ld", SetTaskPri(me, 3)); p(" %ld", SetTaskPri(me, -2)); p(" %ld\n", SetTaskPri(me, 0));
	p("setsignal %lx", SetSignal(0x3000, 0x3000) & 0xF000); p(" %lx", SetSignal(0, 0x1000) & 0xF000); p(" %lx\n", SetSignal(0, 0xF000) & 0xF000);
	{ LONG a = AllocSignal(-1), b = AllocSignal(-1), c = AllocSignal(20), d = AllocSignal(20), f = AllocSignal(3); p("sigs %ld %ld %ld %ld %ld", a - b, c, d, f, a > 15); FreeSignal(a); FreeSignal(b); FreeSignal(c); FreeSignal(-1); p(" alloc %lx\n", me->tc_SigAlloc & 0x100000); }
	{ LONG a = AllocTrap(-1), b = AllocTrap(3), c = AllocTrap(3); p("traps %ld %ld %ld alloc %lx", a, b, c, me->tc_TrapAlloc); FreeTrap(a); FreeTrap(b); p(" %lx\n", me->tc_TrapAlloc); }
	t = start(tx, 1, "exc"); Wait(SIGBREAKF_CTRL_E); Signal(t, SIGBREAKF_CTRL_D); Signal(t, SIGBREAKF_CTRL_C); finish(); showlog("exceptions");
	/* semaphores */
	memset(&sem, 0xAA, sizeof sem); memset(&sem, 0, 14); InitSemaphore(&sem); p("sem type %ld nest %ld queue %ld owner %lx\n", sem.ss_Link.ln_Type, sem.ss_NestCount, sem.ss_QueueCount, (ULONG)sem.ss_Owner);
	ObtainSemaphore(&sem); ObtainSemaphore(&sem); p("nest %ld queue %ld owner %ld try %ld shared %ld", sem.ss_NestCount, sem.ss_QueueCount, sem.ss_Owner == me, AttemptSemaphore(&sem), AttemptSemaphoreShared(&sem)); p(" nest %ld\n", sem.ss_NestCount); ReleaseSemaphore(&sem); ReleaseSemaphore(&sem); ReleaseSemaphore(&sem);
	start(tf, 1, "sem"); LOG(5); p("queue %ld nest %ld\n", sem.ss_QueueCount, sem.ss_NestCount); ReleaseSemaphore(&sem); finish(); showlog("sem"); p("free: nest %ld queue %ld owner %lx\n", sem.ss_NestCount, sem.ss_QueueCount, (ULONG)sem.ss_Owner);
	ObtainSemaphoreShared(&sem); p("shared: nest %ld queue %ld owner %lx try %ld tryshared %ld\n", sem.ss_NestCount, sem.ss_QueueCount, (ULONG)sem.ss_Owner, AttemptSemaphore(&sem), AttemptSemaphoreShared(&sem)); ReleaseSemaphore(&sem);
	t = start(ts, 1, "share"); Wait(SIGBREAKF_CTRL_E); LOG(6); { struct Task *u = start(tf, 1, "wants"); p("queue %ld nest %ld shared now %ld\n", sem.ss_QueueCount, sem.ss_NestCount, AttemptSemaphoreShared(&sem)); if (sem.ss_NestCount == 3) ReleaseSemaphore(&sem); (void)u; } ReleaseSemaphore(&sem); Signal(t, SIGBREAKF_CTRL_D); finish(); showlog("shared");
	{ struct MsgPort *mp = CreateMsgPort(); static struct SemaphoreMessage sm[3]; int k, n; ULONG how;
	  for (how = 0; how < 8; how++) for (k = 0; k < 2; k++) {	/* three bids of one task, each shared or not; given back forwards and backwards */
		p("procure %ld%ld%ld:", how & 1, how >> 1 & 1, how >> 2);
		for (n = 0; n < 3; n++) { sm[n].ssm_Message.mn_ReplyPort = mp; sm[n].ssm_Message.mn_Node.ln_Name = (char *)(how >> n & 1); sm[n].ssm_Semaphore = (APTR)4; Procure(&sem, &sm[n]); p(" [nest %ld queue %ld owner %ld sem %ld type %ld msg %ld]", sem.ss_NestCount, sem.ss_QueueCount, sem.ss_Owner == me ? 1 : sem.ss_Owner ? 2 : 0, sm[n].ssm_Semaphore == &sem ? 1 : (APTR)sm[n].ssm_Semaphore == (APTR)me ? 2 : (ULONG)sm[n].ssm_Semaphore, sm[n].ssm_Message.mn_Node.ln_Type, GetMsg(mp) != 0); }
		p(" back:"); for (n = 0; n < 3; n++) { int q = k ? 2 - n : n, g = 0; Vacate(&sem, &sm[q]); while (GetMsg(mp)) g++; p(" [nest %ld queue %ld sem %ld msgs %ld]", sem.ss_NestCount, sem.ss_QueueCount, sm[q].ssm_Semaphore != 0, g); }
		p("\n"); InitSemaphore(&sem);
	  }
	  ObtainSemaphore(&sem); sm[0].ssm_Message.mn_Node.ln_Name = 0; Procure(&sem, &sm[0]); p("own: nest %ld queue %ld msg %ld", sem.ss_NestCount, sem.ss_QueueCount, GetMsg(mp) != 0); ReleaseSemaphore(&sem); p(" released: nest %ld queue %ld owner %lx msg %ld", sem.ss_NestCount, sem.ss_QueueCount, sem.ss_Owner == me, GetMsg(mp) != 0); p(" try %ld", AttemptSemaphore(&sem)); InitSemaphore(&sem); p("\n");
	  DeleteMsgPort(mp); }
	sem.ss_Link.ln_Name = "api.sem"; AddSemaphore(&sem); p("find sem %ld", FindSemaphore("api.sem") == &sem); RemSemaphore(&sem); p(" %ld\n", FindSemaphore("api.sem") != 0);
	/* software interrupts */
	si.is_Code = (APTR)sint; si.is_Data = (APTR)0x4242; Disable(); Cause(&si); p("type %ld ran %ld", si.is_Node.ln_Type, v[1]); Cause(&si); Enable(); p(" ran %ld data %lx code %ld exec %ld type %ld\n", v[1], v[2], v[3], v[4], si.is_Node.ln_Type);
	Disable(); for (i = 0; i < 5; i++) { q[i].is_Code = (APTR)sprior; q[i].is_Data = (APTR)i; q[i].is_Node.ln_Pri = pri[i]; Cause(&q[i]); } Enable(); showlog("softint order");
}

static void messages(void)
{
	struct MsgPort *a = CreateMsgPort(), *b = CreateMsgPort(); static struct Message m[3]; struct IORequest *io; int i; static struct MsgPort pub;
	si.is_Code = (APTR)sint; si.is_Data = (APTR)0x4242; si.is_Node.ln_Type = 0;
	p("port type %ld flags %ld task %ld msgs %ld\n", a->mp_Node.ln_Type, a->mp_Flags, a->mp_SigTask == me, a->mp_MsgList.lh_Head->ln_Succ != 0);
	for (i = 0; i < 3; i++) { m[i].mn_ReplyPort = b; m[i].mn_Length = 20; PutMsg(a, &m[i]); } p("types %ld wait %ld", m[0].mn_Node.ln_Type, WaitPort(a) == &m[0]); p(" get %ld", GetMsg(a) == &m[0]); ReplyMsg(&m[0]); p(" reply type %ld back %ld", m[0].mn_Node.ln_Type, GetMsg(b) == &m[0]); m[1].mn_ReplyPort = 0; GetMsg(a); ReplyMsg(&m[1]); p(" no port type %ld", m[1].mn_Node.ln_Type); GetMsg(a); p(" empty %ld\n", GetMsg(a) != 0);
	pub.mp_Node.ln_Name = "api.port"; pub.mp_Node.ln_Pri = 2; pub.mp_Flags = PA_IGNORE; AddPort(&pub); p("find %ld type %ld", FindPort("api.port") == &pub, pub.mp_Node.ln_Type); RemPort(&pub); p(" %ld\n", FindPort("api.port") != 0);
	a->mp_Flags = PA_SOFTINT; a->mp_SigTask = &si; v[1] = 0; PutMsg(a, &m[1]); Delay(1); p("softint port %ld", v[1]); GetMsg(a); a->mp_Flags = 3; a->mp_SigTask = (APTR)sint; v[2] = 0; PutMsg(a, &m[1]); p(" function port %ld, port %ld", v[1], v[2] == (ULONG)a); GetMsg(a); a->mp_Flags = PA_SIGNAL; a->mp_SigTask = 0; PutMsg(a, &m[1]); GetMsg(a); p(" no task ok\n");
	io = CreateIORequest(a, sizeof(struct IOStdReq)); p("io type %ld len %ld port %ld", io->io_Message.mn_Node.ln_Type, io->io_Message.mn_Length, io->io_Message.mn_ReplyPort == a); p(" none %ld\n", CreateIORequest(0, 48) != 0);
	io->io_Message.mn_ReplyPort = b; io->io_Device = (APTR)5; p("open %ld err %ld dev %lx", (LONG)(BYTE)OpenDevice("no.device", 0, io, 0), io->io_Error, (ULONG)io->io_Device);
	{ struct IOStdReq *s = (APTR)io; struct IORequest *t = (struct IORequest *)CreateIORequest(b, 40); LONG e = OpenDevice("timer.device", 0, t, 0); p(" timer %ld dev %ld", e, t->io_Device != 0); t->io_Command = 9; ((ULONG *)t)[8] = 0; ((ULONG *)t)[9] = 20000; SendIO(t); p(" check %ld type %ld flags %ld", CheckIO(t) != 0, t->io_Message.mn_Node.ln_Type, t->io_Flags); p(" wait %ld", WaitIO(t)); p(" check %ld type %ld", CheckIO(t) == t, t->io_Message.mn_Node.ln_Type); t->io_Command = 9; ((ULONG *)t)[8] = 5; ((ULONG *)t)[9] = 0; SendIO(t); AbortIO(t); p(" aborted %ld", WaitIO(t)); t->io_Command = 9; ((ULONG *)t)[8] = 0; ((ULONG *)t)[9] = 1000; p(" do %ld", DoIO(t)); t->io_Command = 99; p(" unknown %ld", DoIO(t)); CloseDevice(t); p(" closed %lx %lx\n", (ULONG)t->io_Device, (ULONG)t->io_Unit); DeleteIORequest(t); (void)s; }
	DeleteIORequest(io); a->mp_SigTask = me; DeleteMsgPort(a); DeleteMsgPort(b); DeleteMsgPort(0);
}

/* ---- odds and ends */
static ULONG super1(void) { v[5]++; __asm volatile("move.w (sp),d0\n\trte"); return 0; }
static ULONG __attribute__((noinline, noclone)) swaps(struct StackSwapStruct *ss, UBYTE *st) { ULONG in; StackSwap(ss); in = me->tc_SPLower == (APTR)st && me->tc_SPUpper == st + 4000; StackSwap(ss); return in; }	/* nothing else in it: gcc clears arguments from the stack late */
static UBYTE cs[600], cd[600];
static void rest(void)
{
	ULONG i, bad = 0, f, t, l; ULONG r = 1; register ULONG d0 __asm("d0");
	for (f = 0; f < 5; f++) for (t = 0; t < 5; t++) for (l = 0; l < 500; l += l < 110 ? 1 : 37) { ULONG k; for (k = 0; k < 600; k++) { cs[k] = r = r * 5 + 7; cd[k] = 0x99; } CopyMem(cs + f, cd + 8 + t, l); for (k = 0; k < 600; k++) if (cd[k] != (k >= 8 + t && k < 8 + t + l ? cs[k - 8 - t + f] : 0x99)) { bad++; break; } if (!(f & 3) && !(t & 3) && !(l & 3)) { memset(cd, 0x99, 600); CopyMemQuick(cs + f, cd + 8 + t, l); for (k = 0; k < 600; k++) if (cd[k] != (k >= 8 + t && k < 8 + t + l ? cs[k - 8 - t + f] : 0x99)) { bad++; break; } } }
	spwas = 0; SP("")
	p("copy bad %ld\n", bad);
	SP("4")
	{ UBYTE *x = AllocMem(150000, 0), *y = AllocMem(150000, 0); for (i = 0; i < 150000; i++) x[i] = i ^ (i >> 8); for (f = 0; f < 4; f++) { memset(y, 0, 150000); CopyMem(x + (f & 1), y + (f >> 1), 140001); bad = 0; for (i = 0; i < 140001; i++) if (y[i + (f >> 1)] != x[i + (f & 1)]) bad++; if (y[i + (f >> 1)]) bad++; p("long copy %ld\n", bad); } FreeMem(x, 150000); FreeMem(y, 150000); }
	SP("5")
	p("cc %lx", GetCC() & 0xFF00); p(" sr %lx", SetSR(0, 0)); { APTR s = SuperState(); APTR s2 = SuperState(); ULONG k = SetSR(0, 0); UserState(s); p(" super %ld again %ld sr %lx back %lx\n", s != 0, s2 != 0, k & 0x2000, SetSR(0, 0) & 0x2000); }
	SP("6")
	d0 = Supervisor((ULONG (*)())super1); i = d0; p("supervisor ran %ld\n", v[5]);
	SP("7")
	p("cache %lx", CacheControl(0, 0)); p(" off %lx", CacheControl(0, CACRF_EnableI)); p(" was %lx", CacheControl(CACRF_EnableI, CACRF_EnableI)); p(" now %lx\n", CacheControl(0, 0)); CacheClearU(); CacheClearE(cs, 600, CACRF_ClearI | CACRF_ClearD);
	SP("8")
	{ ULONG n = 600; APTR a = CachePreDMA(cs, &n, 0); p("dma %ld len %ld\n", a == cs, n); CachePostDMA(cs, &n, 0); }
	SP("9")
	{ struct StackSwapStruct s; UBYTE *st = AllocMem(4000, 0); ULONG lo = (ULONG)me->tc_SPLower; s.stk_Lower = st; s.stk_Upper = (ULONG)(st + 4000); s.stk_Pointer = st + 3900; p("stack "); { static struct StackSwapStruct ss; static ULONG in; ss = s; in = swaps(&ss, st); p("in %ld back %ld ptr %ld\n", in, (ULONG)me->tc_SPLower == lo, (UBYTE *)ss.stk_Pointer - st - 3900); } FreeMem(st, 4000); }
	SP("10")
	{ static struct { struct MemList m; struct MemEntry more; } k[2]; static ULONG tl[3], t2[2]; APTR om = E->KickMemPtr, ot = E->KickTagPtr; int q; static const char *what[] = { "nothing", "mem", "node fields", "count", "count 2", "chain", "tags", "tag chain" };
	  for (q = 0; q < 8; q++) {
		ULONG a = (ULONG)&k[1], b = (ULONG)t2 | 0x80000000; memset(k, 0, sizeof k); tl[0] = tl[1] = tl[2] = 0;
		if (q >= 1) { k[0].m.ml_ME[0].me_Addr = (APTR)0x10000; k[0].m.ml_ME[0].me_Length = 0x100; } if (q >= 2) { k[0].m.ml_Node.ln_Type = 3; k[0].m.ml_Node.ln_Pri = 7; k[0].m.ml_Node.ln_Name = (char *)0x7000000; k[0].m.ml_Node.ln_Pred = (APTR)0x500000; }
		if (q >= 3) k[0].m.ml_NumEntries = q >= 4 ? 2 : 1; if (q >= 4) { k[0].more.me_Addr = (APTR)0x20000000; k[0].more.me_Length = 0x2000; } if (q >= 5) { k[0].m.ml_Node.ln_Succ = (APTR)&k[1]; k[1].m.ml_NumEntries = 1; k[1].m.ml_ME[0].me_Addr = (APTR)0x40000000; } else a = 0;
		if (q >= 6) { tl[0] = 0x20000; tl[1] = 0x30000; } if (q >= 7) { tl[2] = b; t2[0] = 0x80000; t2[1] = 0; } else b = 0;
		Forbid(); E->KickMemPtr = q ? (APTR)k : 0; E->KickTagPtr = q >= 6 ? tl : 0; i = (ULONG)SumKickData(); E->KickMemPtr = om; E->KickTagPtr = ot; Permit(); p("kick sum, %s: %lx, without the links %lx\n", (ULONG)what[q], q < 5 ? i : 0, i - a);
	  } }
	{ static struct Interrupt vb; struct Interrupt *o; ULONG c; v[1] = 0; si.is_Code = (APTR)sint; vb = si; vb.is_Node.ln_Pri = -50; AddIntServer(5, &vb); Delay(10); RemIntServer(5, &vb); c = v[1]; Delay(3); p("vblank %ld stops %ld", c >= 8 && c <= 14, c == v[1]); o = SetIntVector(0, 0); p(" old vector %ld", o != 0); p(" again %ld\n", SetIntVector(0, o) != 0); }
	SP("19")
	i = ObtainQuickVector(super1); p("quick vector %ld", i); if (i) p(" next %ld", ObtainQuickVector(super1)); p("\n");
	p("base: neg %ld pos %ld flags %lx quantum %ld vblank %ld power %ld eclock %ld sigs %lx traps %lx chip %lx ext %lx attn %lx\n", E->LibNode.lib_NegSize, E->LibNode.lib_PosSize, E->LibNode.lib_Flags, E->Quantum, E->VBlankFrequency, E->PowerSupplyFrequency, E->ex_EClockFrequency, E->TaskSigAlloc, E->TaskTrapAlloc, E->MaxLocMem, E->MaxExtMem, E->AttnFlags);
	SP("21")
	{ UWORD s = 0, *w = &E->SoftVer; for (i = 0; i < 25; i++) s += w[i]; p("sum %lx chk %ld\n", s, E->ChkBase == ~(ULONG)E); }
	SP("22")
	p("debug"); Debug(0x4B4B); p(" back\n");
	SP("23")
	for (i = 738; i <= 756; i += 6) (void)i;
}

int main(int argc, char **argv)
{
	const char *w = argc > 1 ? argv[1] : "all"; if (argc > 2) lim = atoi(argv[2]); me = FindTask(0); (void)op; (void)order; (void)regs;
#define T(f) if (!strcmp(w, "all") || !strcmp(w, #f)) { p("== " #f "\n"); Flush(Output()); f(); Flush(Output()); }
	T(memory) T(lists) T(format) T(libraries) T(tasks) T(messages) T(rest)
	p("end\n");
	return 0;
}
