/* SPDX-License-Identifier: MPL-2.0 */
/* ramlib: libraries and devices from disk. exec.library knows only what is in memory; this takes its calls over, looks in the ROM and on
 * the disk, and gives the memory back when it is needed. A process of its own loads, so that a plain task can open a library too.
 * No global variables: struct R hangs on ex_RamLibPrivate. docs/ramlib.md says what is as in 3.1 and what is not. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/io.h>
#include <exec/libraries.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>

#define EB (*(struct ExecBase **)4)
#define NAMEMAX 254			/* longer names are never looked for, as in 3.1 */
#define TRIED 0x10			/* lib_Flags, exec's private bit: asked to go in this round already */

struct R {
	APTR openlib, closelib, closedev, remlib, remdev, opendev;	/* exec's own. entry.S knows the first five (0, 4, 8, 12, 16) */
	struct MsgPort *port;
	struct Process *proc;
	struct DosLibrary *dos;
	struct Interrupt handler;
	char path[NAMEMAX + 6];
};

struct Ask {
	struct Message msg;
	const char *name;
	ULONG version;
	BPTR dir, home;
	APTR window;
	LONG device;
};

extern const char r_name[];
extern void v_openlib(void), v_opendev(void), v_closelib(void), v_closedev(void), v_remlib(void), v_remdev(void), r_handler(void);
extern struct Library *r_oldlib(APTR f, const char *name, ULONG version);
extern LONG r_olddev(APTR f, const char *name, ULONG unit, struct IORequest *io, ULONG flags);
extern BPTR r_expunge(struct Library *l);

void r_unload(BPTR seg)
{
	struct ExecBase *SysBase = EB;
	struct DosLibrary *DOSBase = ((struct R *)SysBase->ex_RamLibPrivate)->dos;

	UnLoadSeg(seg);
}

/* the name without its path; *n = the length of the whole */
static const char *file(const char *s, LONG *n)
{
	const char *f = s, *p = s;

	for (; *p; p++)
		if (*p == ':' || *p == '/') f = p + 1;
	*n = p - s;
	return f;
}

static BOOL same(const char *a, const char *b)
{
	while (*a && *a == *b) a++, b++;
	return *a == *b;
}

static struct Library *find(const char *name, LONG device)
{
	struct ExecBase *SysBase = EB;
	struct Library *l;

	Forbid();
	l = (struct Library *)FindName(device ? &SysBase->DeviceList : &SysBase->LibList, name);
	Permit();
	return l;
}

/* is this very node in the list? */
static BOOL listed(struct Library *l, struct List *list)
{
	struct Node *n;

	for (n = list->lh_Head; n->ln_Succ; n = n->ln_Succ)
		if (n == (struct Node *)l) return TRUE;
	return FALSE;
}

static struct Resident *module(BPTR seg)
{
	for (; seg; seg = *(BPTR *)BADDR(seg)) {
		UWORD *p = (UWORD *)BADDR(seg) + 2, *end = (UWORD *)((UBYTE *)BADDR(seg) - 4 + ((ULONG *)BADDR(seg))[-1]) - (sizeof(struct Resident) / 2 - 1);

		for (; p < end; p++)
			if (*p == RTC_MATCHWORD && ((struct Resident *)p)->rt_MatchTag == (struct Resident *)p) return (struct Resident *)p;
	}
	return NULL;
}

/* start what was loaded. FALSE: it is of no use and its memory can go */
static BOOL start(BPTR seg, const char *want, struct Ask *a)
{
	struct ExecBase *SysBase = EB;
	struct Resident *r = module(seg);
	struct Library *l;
	BOOL gone;

	if (!r || r->rt_Type != (a->device ? NT_DEVICE : NT_LIBRARY) || r->rt_Version < a->version || !same(r->rt_Name, want)) return FALSE;
	l = InitResident(r, seg);
	if (find(want, a->device)) return TRUE;
	if (!l) return FALSE;
	if (!(r->rt_Flags & RTF_AUTOINIT)) return TRUE;		/* it runs, whatever it is: leave it alone */
	/* the library has another name than the module said */
	Forbid();
	if (!listed(l, &SysBase->LibList) && !listed(l, &SysBase->DeviceList)) gone = FALSE;
	else gone = !l->lib_OpenCnt && r_expunge(l) == seg;
	Permit();
	return !gone;
}

/* find the library or device and start it. Runs in our process, whose current directory and window are the caller's */
static void load(struct Ask *a)
{
	struct ExecBase *SysBase = EB;
	struct R *g = SysBase->ex_RamLibPrivate;
	struct DosLibrary *DOSBase = g->dos;
	struct Resident *r;
	LONG n, i;
	const char *want = file(a->name, &n);
	BOOL path = FALSE;
	BPTR seg;

	if (find(want, a->device)) return;				/* somebody else was faster */
	if ((r = FindResident(want)) && r->rt_Type == (a->device ? NT_DEVICE : NT_LIBRARY) && r->rt_Version >= a->version) {
		InitResident(r, 0);
		if (find(want, a->device)) return;
	}
	for (i = 0; i < n; i++)
		if (a->name[i] == ':') path = TRUE;
	seg = 0;
	if (!path) {
		*(ULONG *)g->path = a->device ? 0x44455653 : 0x4c494253;	/* DEVS LIBS */
		g->path[4] = ':';
		for (i = 0; i <= n; i++) g->path[5 + i] = a->name[i];
		seg = LoadSeg(g->path);
	}
	if (!seg) seg = LoadSeg(a->name);
	if (seg && !start(seg, want, a)) UnLoadSeg(seg);
}

static void serve(void)
{
	struct ExecBase *SysBase = EB;
	struct R *g = SysBase->ex_RamLibPrivate;
	struct DosLibrary *DOSBase = g->dos;
	struct Process *me = (struct Process *)FindTask(NULL);
	struct Ask *a;

	for (;;) {
		WaitPort(g->port);
		while ((a = (struct Ask *)GetMsg(g->port))) {
			BPTR old = CurrentDir(a->dir);

			me->pr_WindowPtr = a->window;
			me->pr_HomeDir = a->home;		/* for names with PROGDIR: */
			load(a);
			me->pr_HomeDir = 0;
			me->pr_WindowPtr = NULL;
			CurrentDir(old);
			ReplyMsg(&a->msg);
		}
	}
}

/* the process: its port must have a signal of its own, the shared one is used by semaphores while a file is loaded */
static void process(void)
{
	struct ExecBase *SysBase = EB;
	struct R *g = SysBase->ex_RamLibPrivate;

	g->port->mp_SigTask = FindTask(NULL);
	g->port->mp_SigBit = AllocSignal(-1);
	g->port->mp_Flags = PA_SIGNAL;
	if (g->port->mp_MsgList.lh_Head->ln_Succ) SetSignal(1L << g->port->mp_SigBit, 1L << g->port->mp_SigBit);
	serve();
}

/* have it loaded, and wait */
static void ask(const char *name, ULONG version, LONG device)
{
	struct ExecBase *SysBase = EB;
	struct R *g = SysBase->ex_RamLibPrivate;
	struct Process *me = (struct Process *)FindTask(NULL);
	struct MsgPort back;
	struct Ask a;
	BOOL proc = me->pr_Task.tc_Node.ln_Type == NT_PROCESS;

	a.name = name;
	a.version = version;
	a.device = device;
	if (me == g->proc) {						/* a library that opens another one as it starts */
		load(&a);
		return;
	}
	a.dir = proc ? me->pr_CurrentDir : 0;
	a.window = proc ? me->pr_WindowPtr : NULL;
	a.home = proc ? me->pr_HomeDir : 0;
	back.mp_Node.ln_Type = NT_MSGPORT;
	back.mp_Node.ln_Name = NULL;
	back.mp_Flags = PA_SIGNAL;
	back.mp_SigBit = SIGB_SINGLE;
	back.mp_SigTask = me;
	back.mp_MsgList.lh_Head = (struct Node *)&back.mp_MsgList.lh_Tail;
	back.mp_MsgList.lh_Tail = NULL;
	back.mp_MsgList.lh_TailPred = (struct Node *)&back.mp_MsgList.lh_Head;
	a.msg.mn_Node.ln_Type = NT_MESSAGE;
	a.msg.mn_Node.ln_Name = NULL;
	a.msg.mn_ReplyPort = &back;
	a.msg.mn_Length = sizeof(a);
	SetSignal(0, SIGF_SINGLE);
	PutMsg(g->port, &a.msg);
	while (!GetMsg(&back)) Wait(SIGF_SINGLE);
}

/* not there, or too old. TRUE: worth looking for one */
static BOOL look(const char *want, LONG device)
{
	struct ExecBase *SysBase = EB;
	struct Library *l;
	BPTR seg = 0;
	BOOL yes;

	Forbid();
	if ((l = find(want, device)) && !device) seg = r_expunge(l);	/* an old one makes room: now, or when the last user closes it */
	yes = !find(want, device);
	Permit();
	if (seg) r_unload(seg);
	return yes;
}

struct Library *r_openlib(const char *name, ULONG version)
{
	struct ExecBase *SysBase = EB;
	struct R *g = SysBase->ex_RamLibPrivate;
	LONG n;
	const char *want = file(name, &n);
	struct Library *l = r_oldlib(g->openlib, want, version);

	if (l || n > NAMEMAX) return l;
	Forbid();
	l = find(want, 0);
	n = l && l->lib_Version >= version;				/* it does not want to be opened */
	Permit();
	if (n || !look(want, 0)) return NULL;
	ask(name, version, 0);
	return r_oldlib(g->openlib, want, version);
}

LONG r_opendev(const char *name, ULONG unit, struct IORequest *io, ULONG flags)
{
	struct ExecBase *SysBase = EB;
	struct R *g = SysBase->ex_RamLibPrivate;
	LONG n, e;
	const char *want = file(name, &n);

	if (find(want, 1) || n > NAMEMAX) return r_olddev(g->opendev, want, unit, io, flags);
	ask(name, 0, 1);
	e = r_olddev(g->opendev, want, unit, io, flags);
	return e;
}

/* memory is short: one library or device that nobody uses goes, then exec tries again */
LONG r_flush(struct MemHandlerData *d)
{
	struct ExecBase *SysBase = EB;
	struct List *list;
	struct Library *l;
	LONG i;

	for (i = 0; i < 2; i++) {
		list = i ? &SysBase->DeviceList : &SysBase->LibList;
		if (!(d->memh_Flags & MEMHF_RECYCLE))
			for (l = (struct Library *)list->lh_Head; l->lib_Node.ln_Succ; l = (struct Library *)l->lib_Node.ln_Succ) l->lib_Flags &= ~TRIED;
	}
	for (i = 0; i < 2; i++) {
		list = i ? &SysBase->DeviceList : &SysBase->LibList;
		for (l = (struct Library *)list->lh_Head; l->lib_Node.ln_Succ; ) {
			BPTR seg;

			if (l->lib_OpenCnt || l->lib_Flags & TRIED) {
				l = (struct Library *)l->lib_Node.ln_Succ;
				continue;
			}
			l->lib_Flags |= TRIED;
			seg = r_expunge(l);
			if (seg) r_unload(seg);
			if (seg || !listed(l, list)) return MEM_TRY_AGAIN;
			l = (struct Library *)list->lh_Head;		/* the list may have changed */
		}
	}
	return MEM_DID_NOTHING;
}

static APTR take(LONG vector, void (*f)(void))
{
	struct ExecBase *SysBase = EB;

	return SetFunction((struct Library *)SysBase, vector, (APTR)f);
}

APTR r_init(void)
{
	struct ExecBase *SysBase = EB;
	struct DosLibrary *DOSBase;
	struct R *g;
	struct TagItem t[11];

	if (!(DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 37))) return NULL;
	if (!(g = AllocMem(sizeof(*g), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
	g->dos = DOSBase;
	if (!(g->port = AllocMem(sizeof(*g->port), MEMF_PUBLIC | MEMF_CLEAR))) goto fail;
	g->port->mp_Node.ln_Type = NT_MSGPORT;
	g->port->mp_Flags = PA_IGNORE;
	g->port->mp_MsgList.lh_Head = (struct Node *)&g->port->mp_MsgList.lh_Tail;
	g->port->mp_MsgList.lh_TailPred = (struct Node *)&g->port->mp_MsgList.lh_Head;
	SysBase->ex_RamLibPrivate = g;
	t[0].ti_Tag = NP_Entry;		t[0].ti_Data = (ULONG)process;
	t[1].ti_Tag = NP_Name;		t[1].ti_Data = (ULONG)r_name;
	t[2].ti_Tag = NP_StackSize;	t[2].ti_Data = 4096;
	t[3].ti_Tag = NP_Input;		t[3].ti_Data = 0;
	t[4].ti_Tag = NP_Output;	t[4].ti_Data = 0;
	t[5].ti_Tag = NP_CurrentDir;	t[5].ti_Data = 0;
	t[6].ti_Tag = NP_HomeDir;	t[6].ti_Data = 0;
	t[7].ti_Tag = NP_ConsoleTask;	t[7].ti_Data = 0;
	t[8].ti_Tag = NP_WindowPtr;	t[8].ti_Data = 0;
	t[9].ti_Tag = NP_CopyVars;	t[9].ti_Data = FALSE;
	t[10].ti_Tag = TAG_END;
	Forbid();
	if ((g->proc = CreateNewProc(t))) {
		g->openlib = take(-552, v_openlib);
		g->opendev = take(-444, v_opendev);
		g->closelib = take(-414, v_closelib);
		g->closedev = take(-450, v_closedev);
		g->remlib = take(-402, v_remlib);
		g->remdev = take(-438, v_remdev);
		CacheClearU();
		g->handler.is_Node.ln_Type = NT_INTERRUPT;
		g->handler.is_Node.ln_Name = (char *)r_name;
		g->handler.is_Data = g;
		g->handler.is_Code = r_handler;
		AddMemHandler(&g->handler);
		Permit();
		return NULL;
	}
	SysBase->ex_RamLibPrivate = NULL;
	Permit();
	FreeMem(g->port, sizeof(*g->port));
fail:	FreeMem(g, sizeof(*g));
	return NULL;
}
