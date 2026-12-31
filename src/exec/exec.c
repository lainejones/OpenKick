/* SPDX-License-Identifier: MPL-2.0 */
/* exec.library for OpenKick: start, memory, tasks, messages, libraries, devices, semaphores, residents, alerts. entry.S has the rest.
 * Written from the NDK headers and autodocs, the ROM Kernel Manuals and what 3.1 leaves in memory (docs/exec.md). No global variables.
 * Public calls go through the library's table, as in 3.1: programs that replace AllocMem() and the like count on it. */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/alerts.h>
#include <exec/semaphores.h>
#include <exec/devices.h>
#include <exec/io.h>
#include <exec/errors.h>
#include <exec/interrupts.h>
#include <exec/ports.h>
#include <exec/tasks.h>
#include <proto/exec.h>
#include <proto/intuition.h>

#define R(t, n, r) register t n __asm(#r)
#define S R(struct ExecBase *, SysBase, a6)
#define THIS (SysBase->ThisTask)

#define LOWCOP 256
#define LOWMAGIC 0x4F4B4347		/* also in graphics/start.c */
struct Base { struct ExecBase e; UBYTE fpu, fmt, cpu, pad; };	/* entry.S: XFpu, XFmt, XCpu */
struct Chain { struct List list; UWORD bit; };			/* interrupt servers */
#define SFF_SAR 0x8000

extern const LONG x_table[], x_tableend[];
extern const UWORD x_rom[], x_vec2[], x_vec25[];
extern const APTR x_levels[7];
extern const char x_name[], x_id[];
extern struct Resident x_tag;
void x_priv(void); void x_early(void); void x_guru(void); void x_exit(void); void x_chain(void); void x_soft(void); void x_switch(void); void x_coldreboot(void); void x_null(void);
void x_ccu20(void); void x_ccu40(void); void x_cce20(void); void x_cce40(void); void x_cc20(void); void x_cc40(void); void x_pre40(void); void x_post30(void); void x_post40(void); void x_getcc10(void);
ULONG x_valid(APTR); void x_cold(APTR); ULONG x_cpu(void); void x_go(APTR ssp, APTR usp, APTR pc); void x_call(APTR); void x_sleep(void); void x_gone(void);
extern ULONG x_peek(APTR address);
extern ULONG x_ram(ULONG *address, ULONG *other);
LONG x_int(APTR code, APTR data, APTR arg); APTR x_autoinit(APTR code, APTR lib, APTR seg); APTR x_seginit(APTR code, APTR seg);
struct Library *x_openlib(struct Library *, ULONG version); ULONG x_libcall(struct Library *, LONG offset); void x_opendev(struct IORequest *, ULONG unit, ULONG flags, APTR dev); void x_iocall(struct IORequest *, LONG offset);

static void newlist(APTR l)
{
	struct List *h = l;
	h->lh_Head = (struct Node *)&h->lh_Tail; h->lh_Tail = NULL; h->lh_TailPred = (struct Node *)&h->lh_Head;
}

static void clear(APTR p, ULONG n)
{
	ULONG *l = p;
	for (n = (n + 3) >> 2; n; n--) *l++ = 0;
}

/* ---- memory */


/* MEMF_REVERSE: the end of the last piece that is large enough */
static APTR reverse(struct MemHeader *mh, ULONG size)
{
	struct MemChunk *c, *p, *hit = NULL;
	size = (size + 7) & ~7;
	if (!size || size > mh->mh_Free) return NULL;
	for (p = (struct MemChunk *)&mh->mh_First; (c = p->mc_Next); p = c) if (c->mc_Bytes >= size) hit = p;
	if (!hit) return NULL;
	c = hit->mc_Next; mh->mh_Free -= size;
	if (c->mc_Bytes == size) { hit->mc_Next = c->mc_Next; return c; }
	c->mc_Bytes -= size;
	return (UBYTE *)c + c->mc_Bytes;
}


static APTR find(struct ExecBase *SysBase, ULONG size, ULONG req)
{
	struct MemHeader *mh; UWORD want = req; APTR m;
	for (mh = (struct MemHeader *)SysBase->MemList.lh_Head; mh->mh_Node.ln_Succ; mh = (struct MemHeader *)mh->mh_Node.ln_Succ)
		if (!(want & ~mh->mh_Attributes) && mh->mh_Free >= size && (m = req & MEMF_REVERSE ? reverse(mh, size) : Allocate(mh, size))) return m;
	return NULL;
}

APTR c_allocmem(R(ULONG, size, d0), R(ULONG, req, d1), S)
{
	APTR m;
	if (!size) return NULL;
	Forbid();
	m = find(SysBase, size, req);
	if (!m && !(req & MEMF_NO_EXPUNGE)) {		/* memory handlers: ramlib's throws libraries out */
		struct MemHandlerData d; struct Interrupt *i, *next; LONG r;
		d.memh_RequestSize = size; d.memh_RequestFlags = req;
		for (i = (struct Interrupt *)SysBase->ex_MemHandlers.mlh_Head; !m && (next = (struct Interrupt *)i->is_Node.ln_Succ); i = next) {
			d.memh_Flags = 0;
			do {
				SysBase->ex_MemHandler = i;
				r = x_int(i->is_Code, i->is_Data, &d);
				if (r != MEM_DID_NOTHING) m = find(SysBase, size, req);
				d.memh_Flags = MEMHF_RECYCLE;
			} while (!m && r == MEM_TRY_AGAIN);
			next = (struct Interrupt *)i->is_Node.ln_Succ;
		}
		SysBase->ex_MemHandler = NULL;
	}
	Permit();
	if (m && (req & MEMF_CLEAR)) {
		ULONG *l = m, n = (size + 7) >> 3;
		do { *l++ = 0; *l++ = 0; } while (--n);
	}
	return m;
}

static struct MemHeader *header(struct ExecBase *SysBase, APTR a)
{
	struct MemHeader *mh;
	for (mh = (struct MemHeader *)SysBase->MemList.lh_Head; mh->mh_Node.ln_Succ; mh = (struct MemHeader *)mh->mh_Node.ln_Succ)
		if ((ULONG)a >= (ULONG)mh->mh_Lower && (ULONG)a < (ULONG)mh->mh_Upper) return mh;
	return NULL;
}

APTR c_allocabs(R(ULONG, size, d0), R(APTR, at, a1), S)
{
	struct MemHeader *mh; struct MemChunk *c, *p; UBYTE *a = (UBYTE *)((ULONG)at & ~7), *end; APTR r = NULL;
	size = (size + ((ULONG)at & 7) + 7) & ~7;
	if (!size) return NULL;
	end = a + size;
	Forbid();
	if ((mh = header(SysBase, a)))
		for (p = (struct MemChunk *)&mh->mh_First; (c = p->mc_Next); p = c) {
			UBYTE *ce = (UBYTE *)c + c->mc_Bytes;
			if ((UBYTE *)c > a) break;
			if (end > ce) continue;
			if (end < ce) {
				struct MemChunk *n = (struct MemChunk *)end;
				n->mc_Next = c->mc_Next; n->mc_Bytes = ce - end; c->mc_Next = n;
			}
			if ((UBYTE *)c < a) c->mc_Bytes = a - (UBYTE *)c; else p->mc_Next = c->mc_Next;
			mh->mh_Free -= size; r = a;
			break;
		}
	Permit();
	return r;
}

/* FreeMem() of what belongs to nobody. The rest: fast.S */
void c_freemem(R(APTR, mem, a1), R(ULONG, size, d0), S)
{
	(void)mem; (void)size;
	Alert(AN_BadFreeAddr | AT_DeadEnd);
}

ULONG c_availmem(R(ULONG, req, d1), S)
{
	struct MemHeader *mh; struct MemChunk *c; UWORD want = req; ULONG n = 0;
	Forbid();
	for (mh = (struct MemHeader *)SysBase->MemList.lh_Head; mh->mh_Node.ln_Succ; mh = (struct MemHeader *)mh->mh_Node.ln_Succ) {
		if (want & ~mh->mh_Attributes) continue;
		if (req & MEMF_LARGEST) { for (c = mh->mh_First; c; c = c->mc_Next) if (c->mc_Bytes > n) n = c->mc_Bytes; }
		else if (req & MEMF_TOTAL) n += (UBYTE *)mh->mh_Upper - (UBYTE *)mh->mh_Lower + (mh->mh_Lower == mh + 1 ? sizeof *mh : 0);	/* with the header that lies in front of it */
		else n += mh->mh_Free;
	}
	Permit();
	return n;
}

APTR c_allocentry(R(struct MemList *, e, a0), S)
{
	ULONG n = e->ml_NumEntries, i, size = sizeof(struct MemList) - sizeof(struct MemEntry) + n * sizeof(struct MemEntry);
	struct MemList *m = AllocMem(size, MEMF_PUBLIC);
	if (!m) return (APTR)(0x80000000 | MEMF_PUBLIC);
	m->ml_NumEntries = n;
	for (i = 0; i < n; i++) {
		ULONG req = e->ml_ME[i].me_Reqs, len = e->ml_ME[i].me_Length;
		m->ml_ME[i].me_Length = len; m->ml_ME[i].me_Addr = NULL;
		if (len && !(m->ml_ME[i].me_Addr = AllocMem(len, req))) {
			while (i--) if (m->ml_ME[i].me_Length) FreeMem(m->ml_ME[i].me_Addr, m->ml_ME[i].me_Length);
			FreeMem(m, size);
			return (APTR)(0x80000000 | req);
		}
	}
	return m;
}

void c_freeentry(R(struct MemList *, m, a0), S)
{
	ULONG n = m->ml_NumEntries, i;
	for (i = 0; i < n; i++) if (m->ml_ME[i].me_Length) FreeMem(m->ml_ME[i].me_Addr, m->ml_ME[i].me_Length);
	FreeMem(m, sizeof(struct MemList) - sizeof(struct MemEntry) + n * sizeof(struct MemEntry));
}

ULONG c_typeofmem(R(APTR, a, a1), S)
{
	struct MemHeader *mh; ULONG r = 0;
	Forbid();
	if ((mh = header(SysBase, a))) r = mh->mh_Attributes;
	Permit();
	return r;
}

void c_addmemlist(R(ULONG, size, d0), R(ULONG, attr, d1), R(LONG, pri, d2), R(APTR, base, a0), R(char *, name, a1), S)
{
	struct MemHeader *mh = (struct MemHeader *)(((ULONG)base + 7) & ~7); ULONG end = ((ULONG)base + size) & ~7;
	struct MemChunk *c = (struct MemChunk *)(((ULONG)(mh + 1) + 7) & ~7);
	mh->mh_Node.ln_Type = NT_MEMORY; mh->mh_Node.ln_Pri = pri; mh->mh_Node.ln_Name = name;
	mh->mh_Attributes = attr; mh->mh_First = c; mh->mh_Lower = c; mh->mh_Upper = (APTR)end;
	c->mc_Next = NULL; c->mc_Bytes = mh->mh_Free = end - (ULONG)c;
	Forbid();
	Enqueue(&SysBase->MemList, &mh->mh_Node);
	Permit();
}

void c_addmemhandler(R(struct Interrupt *, i, a1), S) { Forbid(); Enqueue((struct List *)&SysBase->ex_MemHandlers, &i->is_Node); Permit(); }

void c_remmemhandler(R(struct Interrupt *, i, a1), S)
{
	Forbid();
	Remove(&i->is_Node);
	Permit();
}

/* pools: pieces up to the threshold come out of puddles, which look like the system's own memory lists; larger ones have memory of their own */
struct Pool { struct MinList puddles, large; ULONG req, size, limit; };
struct Large { struct MinNode node; ULONG size, pad; };

APTR c_createpool(R(ULONG, req, d0), R(ULONG, size, d1), R(ULONG, limit, d2), S)
{
	struct Pool *p;
	size = (size + 7) & ~7;
	if (limit > size || !(p = AllocMem(sizeof(*p), req & ~(MEMF_CHIP | MEMF_FAST | MEMF_24BITDMA | MEMF_REVERSE)))) return NULL;
	newlist(&p->puddles); newlist(&p->large);
	p->req = req; p->size = size; p->limit = limit;
	return p;
}

void c_deletepool(R(struct Pool *, p, a0), S)
{
	struct Node *n;
	if (!p) return;
	while ((n = RemHead((struct List *)&p->puddles))) FreeMem(n, p->size + sizeof(struct MemHeader));
	while ((n = RemHead((struct List *)&p->large))) FreeMem(n, ((struct Large *)n)->size);
	FreeMem(p, sizeof(*p));
}

APTR c_allocpooled(R(struct Pool *, p, a0), R(ULONG, size, d0), S)
{
	struct MemHeader *mh; ULONG *m = NULL, *l, n;
	if (!p || !size) return NULL;
	size = (size + 7) & ~7;
	if (size > p->limit) {
		struct Large *b = AllocMem(size + sizeof(*b), p->req);
		if (!b) return NULL;
		b->size = size + sizeof(*b);
		AddHead((struct List *)&p->large, (struct Node *)b);
		return b + 1;
	}
	for (mh = (struct MemHeader *)p->puddles.mlh_Head; mh->mh_Node.ln_Succ; mh = (struct MemHeader *)mh->mh_Node.ln_Succ)
		if (mh->mh_Free >= size && (m = Allocate(mh, size))) break;
	if (!m) {
		if (!(mh = AllocMem(p->size + sizeof(*mh), p->req & ~MEMF_CLEAR))) return NULL;
		mh->mh_Lower = mh->mh_First = (struct MemChunk *)(mh + 1); mh->mh_Upper = (UBYTE *)(mh + 1) + p->size;
		mh->mh_First->mc_Next = NULL; mh->mh_First->mc_Bytes = mh->mh_Free = p->size; mh->mh_Attributes = 0; mh->mh_Node.ln_Type = NT_MEMORY; mh->mh_Node.ln_Name = NULL;
		AddHead((struct List *)&p->puddles, &mh->mh_Node);
		m = Allocate(mh, size);
	}
	if (m && (p->req & MEMF_CLEAR)) for (l = m, n = size >> 3; n; n--) { *l++ = 0; *l++ = 0; }
	return m;
}

void c_freepooled(R(struct Pool *, p, a0), R(APTR, mem, a1), R(ULONG, size, d0), S)
{
	struct MemHeader *mh;
	if (!p || !mem || !size) return;
	size = (size + 7) & ~7;
	if (size > p->limit) {
		struct Large *b = (struct Large *)mem - 1;
		Remove((struct Node *)b); FreeMem(b, b->size);
		return;
	}
	for (mh = (struct MemHeader *)p->puddles.mlh_Head; mh->mh_Node.ln_Succ; mh = (struct MemHeader *)mh->mh_Node.ln_Succ)
		if ((ULONG)mem >= (ULONG)mh->mh_Lower && (ULONG)mem < (ULONG)mh->mh_Upper) {
			Deallocate(mh, mem, size);
			if (mh->mh_Free == p->size && p->puddles.mlh_Head != p->puddles.mlh_TailPred) {	/* the last one stays: a pool in use would get and give it all the time */
			 Remove(&mh->mh_Node); FreeMem(mh, p->size + sizeof(*mh)); }
			return;
		}
	Alert(AN_BadFreeAddr | AT_DeadEnd);
}

/* ---- libraries, devices, resources */

ULONG c_makefunctions(R(UBYTE *, target, a0), R(const LONG *, funcs, a1), R(UBYTE *, base, a2), S)
{
	const WORD *w = (const WORD *)funcs; UBYTE *t = target; ULONG f;
	for (;;) {
		if (base) { if (*w == -1) break; f = (ULONG)(base + *w++); }
		else { if (*funcs == -1) break; f = *funcs++; }
		t -= 6; *(UWORD *)t = 0x4EF9; *(ULONG *)(t + 2) = f;
	}
	CacheClearU();
	return target - t;
}

void c_initstruct(R(const UBYTE *, i, a1), R(UBYTE *, mem, a2), R(ULONG, size, d0), S)
{
	UBYTE *d = mem, c;
	UWORD *w = (UWORD *)mem;
	for (size = (UWORD)size >> 1; size; size--) *w++ = 0;
	while ((c = *i++)) {
		UWORD n = c & 15, kind = (c >> 4) & 3, how = c >> 6, unit = kind == 0 ? 4 : kind == 1 ? 2 : 1, k; const UBYTE *from;	/* unit bytes, n + 1 times */
		if (how == 2) d = mem + *i++;
		else if (how == 3) { d = mem + (((ULONG)i[0] << 16) | ((ULONG)i[1] << 8) | i[2]); i += 3; }
		if (kind != 2) i = (const UBYTE *)(((ULONG)i + 1) & ~1);
		from = i;
		do {
			if (how == 1) i = from;
			k = unit; do { *d++ = *i++; __asm("" : "+d"(k)); } while (--k);	/* the asm: else gcc multiplies, and there is no __mulsi3 here */
		} while (n--);
		i = (const UBYTE *)(((ULONG)i + 1) & ~1);
	}
}

APTR c_makelibrary(R(const WORD *, funcs, a0), R(APTR, init, a1), R(APTR, code, a2), R(ULONG, size, d0), R(APTR, seg, d1), S)
{
	ULONG n = 0, neg; struct Library *lib; UBYTE *m; const LONG *l = (const LONG *)funcs; BOOL words = *funcs == -1;
	if (words) while (funcs[n + 1] != -1) n++; else while (l[n] != -1) n++;
	neg = (n * 6 + 3) & ~3; 
	if (!(m = AllocMem(neg + size, MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
	lib = (struct Library *)(m + neg);
	if (words) MakeFunctions(lib, (APTR)(funcs + 1), (ULONG)funcs); else MakeFunctions(lib, (APTR)funcs, 0);
	lib->lib_NegSize = neg; lib->lib_PosSize = size;
	if (init) InitStruct(init, lib, 0);
	return code ? x_autoinit(code, lib, seg) : lib;
}

static UWORD libsum(struct Library *lib)
{
	UWORD n = lib->lib_NegSize >> 1, sum = 0; const UWORD *w = (const UWORD *)lib;
	while (n--) sum += *--w;
	return sum;
}

void c_sumlibrary(R(struct Library *, lib, a1), S)
{
	UWORD s;
	if (!(lib->lib_Flags & LIBF_SUMUSED)) return;
	Forbid();
	s = libsum(lib);
	if (lib->lib_Flags & LIBF_CHANGED) { lib->lib_Sum = s; lib->lib_Flags &= ~LIBF_CHANGED; }
	else if (lib->lib_Sum != s) { Alert(AN_LibChkSum); lib->lib_Sum = s; }
	Permit();
}

APTR c_setfunction(R(struct Library *, lib, a1), R(LONG, offset, a0), R(APTR, func, d0), S)
{
	UBYTE *e = (UBYTE *)lib + offset; APTR old;
	Forbid();
	old = *(APTR *)(e + 2);
	lib->lib_Flags |= LIBF_CHANGED;
	Disable();
	*(UWORD *)e = 0x4EF9; *(APTR *)(e + 2) = func;
	Enable();
	CacheClearU();
	SumLibrary(lib);
	Permit();
	return old;
}

static void addlib(struct ExecBase *SysBase, struct List *l, struct Library *lib)
{ lib->lib_Flags |= LIBF_CHANGED;
	Forbid();
	Enqueue(l, &lib->lib_Node);
	Permit();
	SumLibrary(lib);
}
void c_addlibrary(R(struct Library *, lib, a1), S) { addlib(SysBase, &SysBase->LibList, lib); }
void c_adddevice(R(struct Library *, dev, a1), S) { addlib(SysBase, &SysBase->DeviceList, dev); }
void c_addresource(R(struct Node *, r, a1), S) { Forbid(); Enqueue(&SysBase->ResourceList, r); Permit(); }
APTR c_openresource(R(UBYTE *, name, a1), S) { APTR r; Forbid(); r = FindName(&SysBase->ResourceList, name); Permit(); return r; }

ULONG c_remlibrary(R(struct Library *, lib, a1), S)		/* RemDevice(), too: Expunge() */
{
	ULONG r;
	Forbid();
	r = x_libcall(lib, -18);
	Permit();
	return r;
}

struct Library *c_oldopenlibrary(R(UBYTE *, name, a1), S) { return OpenLibrary(name, 0); }

LONG c_opendevice(R(UBYTE *, name, a0), R(ULONG, unit, d0), R(struct IORequest *, io, a1), R(ULONG, flags, d1), S)
{
	struct Device *d; BYTE e;
	Forbid();
	io->io_Error = 0; io->io_Device = NULL; io->io_Unit = NULL;
	if ((d = (struct Device *)FindName(&SysBase->DeviceList, name))) {
		io->io_Device = d;
		x_opendev(io, unit, flags, d);
		if (io->io_Error) io->io_Device = NULL;
	} else io->io_Error = IOERR_OPENFAIL;
	e = io->io_Error;
	Permit();
	return e;
}

ULONG c_closedevice(R(struct IORequest *, io, a1), S)
{
	ULONG r = 0; struct Device *d;
	Forbid();
	if ((d = io->io_Device) && d != (struct Device *)-1) x_iocall(io, -12);		/* the request stays as the device leaves it */
	Permit();
	return r;
}

void c_sendio(R(struct IORequest *, io, a1), S) { io->io_Flags = 0; x_iocall(io, -30); }
void c_abortio(R(struct IORequest *, io, a1), S) { x_iocall(io, -36); }
LONG c_doio(R(struct IORequest *, io, a1), S) { io->io_Flags = IOF_QUICK; x_iocall(io, -30); return WaitIO(io); }
APTR c_checkio(R(struct IORequest *, io, a1), S) { return !(io->io_Flags & IOF_QUICK) && io->io_Message.mn_Node.ln_Type == NT_MESSAGE ? NULL : io; }

LONG c_waitio(R(struct IORequest *, io, a1), S)
{
	if (!(io->io_Flags & IOF_QUICK)) {
		ULONG s = 1L << io->io_Message.mn_ReplyPort->mp_SigBit;
		Disable();
		while (io->io_Message.mn_Node.ln_Type != NT_REPLYMSG) Wait(s);
		Remove(&io->io_Message.mn_Node);
		Enable();
	}
	return io->io_Error;
}

APTR c_createio(R(struct MsgPort *, port, a0), R(ULONG, size, d0), S)
{
	struct IORequest *io;
	if (!port || !(io = AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
	io->io_Message.mn_Node.ln_Type = NT_REPLYMSG; io->io_Message.mn_ReplyPort = port; io->io_Message.mn_Length = size;
	return io;
}
void c_deleteio(R(struct IORequest *, io, a0), S) { if (io) FreeMem(io, io->io_Message.mn_Length); }

/* ---- residents */

/* a new one into the list, by priority. One of the same name goes if it is older, but not one of ours for one at $E00000 */
static UWORD insert(struct Resident **t, UWORD n, struct Resident *r)
{
	UWORD i, k; const UBYTE *a, *b;
	for (i = 0; i < n; i++) {
		for (a = t[i]->rt_Name, b = r->rt_Name; *a && *a == *b; a++, b++) ;
		if (*a != *b) continue;
		if (t[i]->rt_Version > r->rt_Version || (t[i]->rt_Version == r->rt_Version && t[i]->rt_Pri > r->rt_Pri)) return n;
		if (((ULONG)r >> 19) == 0x1C && (ULONG)t[i] >= 0xF80000) return n;	/* an extended ROM adds, it does not replace: under SoftKick it belongs to another Kickstart */
		for (n--, k = i; k < n; k++) t[k] = t[k + 1];
		break;
	}
	for (i = 0; i < n && t[i]->rt_Pri >= r->rt_Pri; i++) ;
	for (k = n; k > i; k--) t[k] = t[k - 1];
	t[i] = r;
	return n + 1;
}

static UWORD scan(struct Resident **t, UWORD n, UWORD max, const UWORD *p, const UWORD *end)
{
	while (p < end) {
		if (*p++ != RTC_MATCHWORD || *(const UWORD **)p != p - 1) continue;
		if (n < max) n = insert(t, n, (struct Resident *)(p - 1));
		if ((const UWORD *)((struct Resident *)(p - 1))->rt_EndSkip > p) p = ((struct Resident *)(p - 1))->rt_EndSkip;
	}
	return n;
}

APTR c_findresident(R(const UBYTE *, name, a1), S)
{
	ULONG *t = SysBase->ResModules, l; const UBYTE *a, *b;
	while ((l = *t++)) {
		if (l & 0x80000000) { t = (ULONG *)(l & 0x7FFFFFFF); continue; }
		for (a = name, b = ((struct Resident *)l)->rt_Name; *a && *a == *b; a++, b++) ;
		if (*a == *b) return (APTR)l;
	}
	return NULL;
}

APTR c_initresident(R(struct Resident *, r, a1), R(APTR, seg, d1), S)
{
	APTR *t; struct Library *lib;
	if (!(r->rt_Flags & RTF_AUTOINIT)) return x_seginit(r->rt_Init, seg);
	t = r->rt_Init;					/* size, functions, data, code */
	if (!(lib = MakeLibrary(t[1], t[2], NULL, (ULONG)t[0], (ULONG)seg))) return NULL;
	if (!lib->lib_Node.ln_Name) {			/* what the tables left out comes from the resident */
		lib->lib_Node.ln_Type = r->rt_Type; lib->lib_Node.ln_Name = r->rt_Name; lib->lib_Flags |= LIBF_SUMUSED | LIBF_CHANGED;
		lib->lib_Version = r->rt_Version; lib->lib_IdString = r->rt_IdString;
	}
	if (t[3] && !(lib = x_autoinit(t[3], lib, seg))) return NULL;
	switch (r->rt_Type) {
	case NT_LIBRARY: AddLibrary(lib); break;
	case NT_DEVICE: AddDevice((struct Device *)lib); break;
	case NT_RESOURCE: AddResource(lib); break;
	}
	return lib;
}

void c_initcode(R(ULONG, class, d0), R(ULONG, version, d1), S)
{
	ULONG *t = SysBase->ResModules, l;
	while ((l = *t++)) {
		if (l & 0x80000000) { t = (ULONG *)(l & 0x7FFFFFFF); continue; }
		if (((struct Resident *)l)->rt_Version >= (UBYTE)version && (((struct Resident *)l)->rt_Flags & (UBYTE)class)) InitResident((struct Resident *)l, 0);
	}
}

/* is memory there, or, if rom, the ROM? */
static BOOL behind(struct ExecBase *SysBase, const void *p, BOOL rom) { return TypeOfMem((APTR)p) || (rom && (ULONG)p >= 0xE00000 && (ULONG)p < 0x1000000); }
/* the MemLists as they are, with their links, and the resident pointers, without the links. After a reset the lists may be damaged: 3.1 and we both write into the lowest chip memory before
 * this. An odd link would stop a 68000 for good, a ring any processor, and one to nowhere an A3000 or A4000 (Gary reports it): then the sum is one that cannot be right. reset: all links are
 * looked at that way; a program may ask about memory that is on no list */
static ULONG kicksum(struct ExecBase *SysBase, BOOL reset)
{
	ULONG sum = ~0UL, *t = SysBase->KickTagPtr, *l; struct MemList *m; UWORD i, left = 0xffff;
	for (m = SysBase->KickMemPtr; m; m = (struct MemList *)m->ml_Node.ln_Succ) {
		if ((ULONG)m & 1 || !--left || (reset && (!behind(SysBase, m, FALSE) || !behind(SysBase, (UBYTE *)m + 15, FALSE) || !behind(SysBase, (UBYTE *)&m->ml_ME[m->ml_NumEntries] - 1, FALSE)))) goto bad;
		for (l = (ULONG *)m, i = 4 + 2 * m->ml_NumEntries; i; i--) sum += *l++;
	}
	if (t) for (;;) {
		if ((ULONG)t & 1 || !--left || (reset && !behind(SysBase, t, TRUE))) goto bad;
		if (!*t) break;
		if (*t & 0x80000000) t = (ULONG *)(*t & 0x7FFFFFFF); else sum += *t++;
	}
	return sum;
bad:	return ~(ULONG)SysBase->KickCheckSum;
}
ULONG c_sumkickdata(S) { return kicksum(SysBase, FALSE); }

/* ---- tasks and signals */

static void resched(struct ExecBase *SysBase)
{
	SysBase->SysFlags |= SFF_SAR;
	if (SysBase->TDNestCnt < 0 && SysBase->IDNestCnt < 0) { Forbid(); Permit(); }	/* Permit() looks at the flag; in an interrupt Schedule() goes back at once */
}

static void ready(struct ExecBase *SysBase, struct Task *t)
{
	t->tc_State = TS_READY;
	Enqueue(&SysBase->TaskReady, &t->tc_Node);
}

APTR c_addtask(R(struct Task *, t, a1), R(APTR, pc, a2), R(APTR, final, a3), S)
{
	UWORD *w; ULONG *l = t->tc_SPReg; UWORD i;
	t->tc_State = TS_ADDED; t->tc_Flags &= TF_SWITCH | TF_LAUNCH; t->tc_IDNestCnt = t->tc_TDNestCnt = -1; t->tc_Node.ln_Type = t->tc_Node.ln_Type ? t->tc_Node.ln_Type : NT_TASK;
	t->tc_SigAlloc = SysBase->TaskSigAlloc; t->tc_SigWait = t->tc_SigRecvd = t->tc_SigExcept = 0;
	t->tc_TrapAlloc = SysBase->TaskTrapAlloc; t->tc_TrapAble = 0;
	if (!t->tc_TrapCode) t->tc_TrapCode = SysBase->TaskTrapCode;
	if (!t->tc_ExceptCode) t->tc_ExceptCode = SysBase->TaskExceptCode;
	*--l = (ULONG)(final ? final : SysBase->TaskExitCode);
	for (i = 15; i; i--) *--l = 0;
	w = (UWORD *)l; *--w = 0; l = (ULONG *)w; *--l = (ULONG)pc;
	if (((struct Base *)SysBase)->fpu) *--l = 0;
	t->tc_SPReg = l;
	Disable();
	ready(SysBase, t);
	Enable();
	if (!THIS || t->tc_Node.ln_Pri > THIS->tc_Node.ln_Pri) resched(SysBase);
	return t;
}

void c_remtask(R(struct Task *, t, a1), S)
{
	struct MemList *m; BOOL self = !t || t == THIS;
	if (self) t = THIS;
	Forbid();
	if (!self) { Disable(); Remove(&t->tc_Node); Enable(); }
	t->tc_State = TS_REMOVED;
	if (t->tc_MemEntry.lh_Head) while ((m = (struct MemList *)RemHead(&t->tc_MemEntry))) FreeEntry(m);
	if (self) x_gone();
	Permit();
}

APTR c_findtask(R(UBYTE *, name, a1), S)
{
	APTR t; const UBYTE *a = name, *b = THIS ? (UBYTE *)THIS->tc_Node.ln_Name : NULL;
	Disable();
	if (!(t = FindName(&SysBase->TaskReady, name)) && !(t = FindName(&SysBase->TaskWait, name)) && b) {
		while (*a && *a == *b) a++, b++;
		if (*a == *b) t = THIS;
	}
	Enable();
	return t;
}

LONG c_settaskpri(R(struct Task *, t, a1), R(LONG, pri, d0), S)
{
	BYTE old;
	Disable();
	old = t->tc_Node.ln_Pri; t->tc_Node.ln_Pri = pri;
	if (t->tc_State == TS_READY) { Remove(&t->tc_Node); ready(SysBase, t); }
	Enable();
	if (t == THIS || !THIS || (t->tc_State == TS_READY && (BYTE)pri > THIS->tc_Node.ln_Pri)) resched(SysBase);
	return old;
}

ULONG c_setsignal(R(ULONG, new, d0), R(ULONG, mask, d1), S)
{
	ULONG old; struct Task *t = THIS;
	Disable();
	old = t->tc_SigRecvd; t->tc_SigRecvd = (old & ~mask) | (new & mask);
	Enable();
	return old;
}

ULONG c_setexcept(R(ULONG, new, d0), R(ULONG, mask, d1), S)
{
	ULONG old; struct Task *t = THIS; BOOL now;
	Disable();
	old = t->tc_SigExcept; t->tc_SigExcept = (old & ~mask) | (new & mask);
	if ((now = (t->tc_SigExcept & t->tc_SigRecvd) != 0)) t->tc_Flags |= TF_EXCEPT;
	Enable();
	if (now) resched(SysBase);
	return old;
}


void c_signal(R(struct Task *, t, a1), R(ULONG, set, d0), S)
{
	BOOL r = FALSE;
	Disable();
	t->tc_SigRecvd |= set;
	if (t->tc_SigExcept & set) { t->tc_Flags |= TF_EXCEPT; r = TRUE; }
	if (t->tc_State == TS_WAIT && ((t->tc_SigWait & set) || r)) {
		Remove(&t->tc_Node);
		ready(SysBase, t);
		if (!THIS || t->tc_Node.ln_Pri > THIS->tc_Node.ln_Pri || THIS->tc_State != TS_RUN) r = TRUE;
	}
	Enable();
	if (r) resched(SysBase);
}

LONG c_allocsignal(R(LONG, n, d0), S)
{
	struct Task *t = THIS; BYTE b = n; ULONG m;
	if (b == -1) { for (b = 31; b >= 0 && (t->tc_SigAlloc & (1L << b)); b--) ; if (b < 0) return -1; }
	m = 1L << b;
	if (t->tc_SigAlloc & m) return -1;
	t->tc_SigAlloc |= m;
	Disable();
	t->tc_SigExcept &= ~m; t->tc_SigWait &= ~m; t->tc_SigRecvd &= ~m;
	Enable();
	return b;
}
void c_freesignal(R(LONG, n, d0), S) { if ((BYTE)n != -1) THIS->tc_SigAlloc &= ~(1L << (n & 31)); }

LONG c_alloctrap(R(LONG, n, d0), S)
{
	struct Task *t = THIS; BYTE b = n;
	if (b == -1) { for (b = 15; b >= 0 && (t->tc_TrapAlloc & (1 << b)); b--) ; if (b < 0) return -1; }
	if (t->tc_TrapAlloc & (1 << b)) return -1;
	t->tc_TrapAlloc |= 1 << b;
	return b;
}
void c_freetrap(R(LONG, n, d0), S) { if ((BYTE)n != -1) THIS->tc_TrapAlloc &= ~(1 << (n & 15)); }

/* ---- messages */

void c_addport(R(struct MsgPort *, p, a1), S)
{
	newlist(&p->mp_MsgList);
	Forbid();
	Enqueue(&SysBase->PortList, &p->mp_Node);
	Permit();
}

APTR c_waitport(R(struct MsgPort *, p, a0), S)
{
	while (!p->mp_MsgList.lh_Head->ln_Succ) Wait(1L << p->mp_SigBit);
	return p->mp_MsgList.lh_Head;
}
APTR c_findport(R(UBYTE *, name, a1), S) { return FindName(&SysBase->PortList, name); }

APTR c_createport(S)
{
	struct MsgPort *p; BYTE s;
	if (!(p = AllocMem(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
	if ((s = AllocSignal(-1)) == -1) { FreeMem(p, sizeof(*p)); return NULL; }
	p->mp_Node.ln_Type = NT_MSGPORT; p->mp_SigBit = s; p->mp_SigTask = THIS; newlist(&p->mp_MsgList);
	return p;
}
void c_deleteport(R(struct MsgPort *, p, a0), S) { if (p) { FreeSignal(p->mp_SigBit); FreeMem(p, sizeof(*p)); } }

/* ---- semaphores. Who waits is a SemaphoreRequest (bit 0 of the task: shared) or a SemaphoreMessage, where the same long word is 0: no type, no priority, and ln_Name is SM_EXCLUSIVE or SM_SHARED */

#define TAKE(s, t) ((s)->ss_Owner = (t), (s)->ss_NestCount = 1)

void c_initsemaphore(R(struct SignalSemaphore *, s, a0), S)
{
	newlist(&s->ss_WaitQueue);
	s->ss_Owner = NULL; s->ss_NestCount = 0; s->ss_QueueCount = -1; s->ss_Link.ln_Type = NT_SIGNALSEM;
}

/* may t have it at once? Then it does */
static BOOL grab(struct SignalSemaphore *s, struct Task *t, BOOL shared)
{
	if (s->ss_QueueCount < 0) TAKE(s, shared ? NULL : t);
	else if (s->ss_Owner == t || (shared && !s->ss_Owner)) s->ss_NestCount++;
	else return FALSE;
	s->ss_QueueCount++;
	return TRUE;
}

static void obtain(struct ExecBase *SysBase, struct SignalSemaphore *s, BOOL shared)
{
	struct SemaphoreRequest q; struct Task *t = THIS;
	Forbid();
	if (!grab(s, t, shared)) {
		q.sr_Waiter = (struct Task *)((ULONG)t | shared);
		s->ss_QueueCount++;
		AddTail((struct List *)&s->ss_WaitQueue, (struct Node *)&q);
		t->tc_SigRecvd &= ~SIGF_SINGLE;
		do Wait(SIGF_SINGLE); while (*(APTR volatile *)&q.sr_Waiter);
	}
	Permit();
}
void c_obtain(R(struct SignalSemaphore *, s, a0), S) { obtain(SysBase, s, FALSE); }
void c_obtainshared(R(struct SignalSemaphore *, s, a0), S) { obtain(SysBase, s, TRUE); }

static LONG attempt(struct ExecBase *SysBase, struct SignalSemaphore *s, BOOL shared)
{
	LONG r;
	Forbid();
	r = grab(s, THIS, shared);
	Permit();
	return r;
}
LONG c_attempt(R(struct SignalSemaphore *, s, a0), S) { return attempt(SysBase, s, FALSE); }
LONG c_attemptshared(R(struct SignalSemaphore *, s, a0), S) { return attempt(SysBase, s, TRUE); }

#define ISMSG(q) (!(q)->sr_Waiter)
static BOOL wantsshared(struct SemaphoreRequest *q) { return ISMSG(q) ? ((struct Message *)q)->mn_Node.ln_Name != NULL : (ULONG)q->sr_Waiter & 1; }

static struct Task *give(struct ExecBase *SysBase, struct SignalSemaphore *s, struct SemaphoreRequest *q)
{
	struct Task *t;
	Remove((struct Node *)q);
	if (ISMSG(q)) {
		struct SemaphoreMessage *m = (struct SemaphoreMessage *)q;
		t = m->ssm_Message.mn_ReplyPort ? m->ssm_Message.mn_ReplyPort->mp_SigTask : NULL;
		m->ssm_Semaphore = s;
		ReplyMsg(&m->ssm_Message);
	} else {
		t = (struct Task *)((ULONG)q->sr_Waiter & ~1);
		q->sr_Waiter = NULL;
		Signal(t, SIGF_SINGLE);
	}
	return t;
}

void c_release(R(struct SignalSemaphore *, s, a0), S)
{
	struct SemaphoreRequest *q, *n;
	Forbid();
	s->ss_NestCount--; s->ss_QueueCount--;
	if (s->ss_NestCount < 0) Alert(AN_SemCorrupt | AT_DeadEnd);
	else if (!s->ss_NestCount) {
		s->ss_Owner = NULL;
		q = (struct SemaphoreRequest *)s->ss_WaitQueue.mlh_Head;
		if (s->ss_QueueCount >= 0 && q->sr_Link.mln_Succ) {
			if (wantsshared(q)) {			/* all who only want to share */
				for (; (n = (struct SemaphoreRequest *)q->sr_Link.mln_Succ); q = n) if (wantsshared(q)) { s->ss_NestCount++; give(SysBase, s, q); }
			} else { s->ss_NestCount = 1; s->ss_Owner = give(SysBase, s, q); }
		}
	}
	Permit();
}

void c_obtainlist(R(struct List *, l, a0), S)
{
	struct SignalSemaphore *s; struct Task *t = THIS; BOOL missing = FALSE;
	Forbid();
	for (s = (struct SignalSemaphore *)l->lh_Head; s->ss_Link.ln_Succ; s = (struct SignalSemaphore *)s->ss_Link.ln_Succ) {
		s->ss_MultipleLink.sr_Waiter = NULL;
		if (grab(s, t, FALSE)) continue;
		s->ss_MultipleLink.sr_Waiter = t; s->ss_QueueCount++; missing = TRUE;
		AddTail((struct List *)&s->ss_WaitQueue, (struct Node *)&s->ss_MultipleLink);
	}
	if (missing) {
		t->tc_SigRecvd &= ~SIGF_SINGLE;
		for (s = (struct SignalSemaphore *)l->lh_Head; s->ss_Link.ln_Succ; s = (struct SignalSemaphore *)s->ss_Link.ln_Succ)
			while (s->ss_Owner != t) Wait(SIGF_SINGLE);
	}
	Permit();
}
void c_releaselist(R(struct List *, l, a0), S)
{
	struct SignalSemaphore *s;
	for (s = (struct SignalSemaphore *)l->lh_Head; s->ss_Link.ln_Succ; s = (struct SignalSemaphore *)s->ss_Link.ln_Succ) ReleaseSemaphore(s);
}
APTR c_findsemaphore(R(UBYTE *, name, a1), S) { return FindName(&SysBase->SemaphoreList, name); }
void c_addsemaphore(R(struct SignalSemaphore *, s, a1), S)
{
	InitSemaphore(s);
	Forbid();
	Enqueue(&SysBase->SemaphoreList, &s->ss_Link);
	Permit();
}

ULONG c_procure(R(struct SignalSemaphore *, s, a0), R(struct SemaphoreMessage *, m, a1), S)
{
	BOOL shared = m->ssm_Message.mn_Node.ln_Name != NULL; ULONG r = 0;
	Forbid();
	m->ssm_Semaphore = (APTR)THIS;			/* whose it is when it gets there */
	if (!(shared && s->ss_Owner) && grab(s, THIS, shared)) { m->ssm_Semaphore = s; ReplyMsg(&m->ssm_Message); r = 1; }
	else { s->ss_QueueCount++; *(UWORD *)&m->ssm_Message.mn_Node.ln_Type = 0; AddTail((struct List *)&s->ss_WaitQueue, &m->ssm_Message.mn_Node); }
	Permit();
	return r;
}
void c_vacate(R(struct SignalSemaphore *, s, a0), R(struct SemaphoreMessage *, m, a1), S)
{
	struct Node *n;
	Forbid();
	for (n = (struct Node *)s->ss_WaitQueue.mlh_Head; n->ln_Succ && n != (struct Node *)m; n = n->ln_Succ) ;
	m->ssm_Semaphore = NULL;
	if (n->ln_Succ) { Remove(n); s->ss_QueueCount--; ReplyMsg(&m->ssm_Message); }
	else ReleaseSemaphore(s);
	Permit();
}

/* ---- interrupts */

#define CHAINS ((1 << 3) | (1 << 4) | (1 << 5) | (1 << 13) | (1 << 15))
#define INTENAW (*(volatile UWORD *)0xDFF09A)
#define INTREQW (*(volatile UWORD *)0xDFF09C)

APTR c_setintvector(R(ULONG, n, d0), R(struct Interrupt *, i, a1), S)
{
	struct IntVector *v = &SysBase->IntVects[n & 15]; APTR old;
	Disable();
	old = v->iv_Node; v->iv_Node = (struct Node *)i;
	if (i) { v->iv_Data = i->is_Data; v->iv_Code = i->is_Code; } else { v->iv_Data = NULL; v->iv_Code = (VOID (*)())x_null; }
	Enable();
	return old;
}

void c_addintserver(R(ULONG, n, d0), R(struct Interrupt *, i, a1), S)
{
	struct Chain *c = SysBase->IntVects[n & 15].iv_Data;
	Disable();
	Enqueue(&c->list, &i->is_Node);
	if ((n &= 15) != 15) INTENAW = 0x8000 | (1 << n);
	Enable();
}

void c_remintserver(R(ULONG, n, d0), R(struct Interrupt *, i, a1), S)
{
	struct Chain *c = SysBase->IntVects[n & 15].iv_Data;
	Disable();
	Remove(&i->is_Node);
	if (!c->list.lh_Head->ln_Succ && (n &= 15) != 15) INTENAW = 1 << n;
	Enable();
}

void c_cause(R(struct Interrupt *, i, a1), S)
{
	Disable();
	if (i->is_Node.ln_Type != NT_SOFTINT) {
		i->is_Node.ln_Type = NT_SOFTINT;
		AddTail((struct List *)&SysBase->SoftInts[((i->is_Node.ln_Pri >> 4) + 2) & 7], &i->is_Node);
		INTREQW = 0x8004;
	}
	Enable();
}

ULONG c_quickvector(R(APTR, code, a0), S)		/* Zorro III boards: a CPU vector of their own */
{
	return 0;		/* none to give, as in 3.1: the caller then takes AddIntServer() */
}

/* ---- text over the serial port, RawDoFmt() */

#define SERDATR (*(volatile UWORD *)0xDFF018)
#define SERDAT (*(volatile UWORD *)0xDFF030)

void c_rawioinit(S) { *(volatile UWORD *)0xDFF032 = 0x174; }
LONG c_rawmaygetchar(S)
{
	UWORD d = SERDATR;
	if (!(d & 0x4000)) return -1;
	INTREQW = 0x0800;
	return d & 0xFF;
}
static void serial(UBYTE c)
{
	ULONG n = 100000;
	while (!(SERDATR & 0x2000) && --n) ;
	SERDAT = 0x100 | c;
}
void c_rawputchar(R(ULONG, c, d0), S)
{
	if (!(UBYTE)c) return;
	if ((UBYTE)c == 10) serial(13);
	serial(c);
}

#define PUT(ch) do { register ULONG d0_ __asm("d0") = (UBYTE)(ch); __asm volatile("jsr (%1)" : "+a"(to), "+a"(func), "+d"(d0_) : : "d1", "a0", "a1", "cc", "memory"); } while (0)

APTR c_rawdofmt(R(const UBYTE *, f, a0), R(const UWORD *, d, a1), R(APTR, fn, a2), R(APTR, dt, a3), S)
{
	static const ULONG ten[] = { 1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10, 1 };
	register APTR to __asm("a3") = dt; register APTR func __asm("a2") = fn; UBYTE buf[16], c; const UBYTE *s;
	while ((c = *f++)) {
		BOOL left = FALSE, wide = FALSE, neg = FALSE; UBYTE pad = ' '; UWORD width = 0, limit = 0, len, i; ULONG v = 0;
		if (c != '%') { PUT(c); continue; }
		if (*f == '-') { left = TRUE; f++; }
		if (*f == '0') { pad = '0'; f++; }
		while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
		if (*f == '.') { f++; while (*f >= '0' && *f <= '9') limit = limit * 10 + *f++ - '0'; }
		if (*f == 'l') { wide = TRUE; f++; }
		c = *f++; s = buf; len = 0;
		switch (c) {
		case 'd': case 'D': case 'u': case 'U':
			if (wide) { v = *(const ULONG *)d; d += 2; } else { v = c == 'd' || c == 'D' ? (ULONG)(LONG)*(const WORD *)d : *d; d++; }
			if ((c == 'd' || c == 'D') && (LONG)v < 0) { neg = TRUE; v = -v; }
			if (neg) buf[len++] = '-';
			for (i = 0; i < 10; i++) {
				UBYTE q = '0';
				while (v >= ten[i]) { v -= ten[i]; q++; }
				if (q != '0' || len > neg || i == 9) buf[len++] = q;
			}
			break;
		case 'x': case 'X':
			if (wide) { v = *(const ULONG *)d; d += 2; } else v = *d++;
			for (i = 28; i; i -= 4) if (v >> i) break;
			for (;; i -= 4) { UBYTE q = (v >> i) & 15; buf[len++] = q < 10 ? '0' + q : 'A' - 10 + q; if (!i) break; }
			break;
		case 'c':
			if (wide) { v = *(const ULONG *)d; d += 2; } else v = *d++;
			buf[len++] = v;
			break;
		case 's':
			s = *(const UBYTE **)d; d += 2;
			if (!s) s = (const UBYTE *)"";
			while (s[len]) len++;
			break;
		case 'b':
			s = (const UBYTE *)(*(const ULONG *)d << 2); d += 2; len = 0;
			if (s) { len = *s++; if (len && !s[len - 1]) len--; } else s = buf;
			break;
		case 0: f--; continue;
		default: PUT(c); continue;
		}
		if (limit && len > limit && s != buf) len = limit;
		width = width > len ? width - len : 0;
		if (!left) {
			if (neg && pad == '0') { PUT('-'); s++; len--; }
			while (width) { PUT(pad); width--; }
		}
		while (len) { PUT(*s); s++; len--; }
		while (width) { PUT(' '); width--; }
	}
	PUT(0);
	return (APTR)d;
}

/* ---- alerts */

static void alerttext(struct ExecBase *SysBase, UBYTE *b, ULONG num, ULONG task)
{
	static const UWORD copy[2] = { 0x16C0, 0x4E75 };	/* move.b d0,(a3)+; rts */
	ULONG arg[4]; const char *k = (num & 0x7FFF0000) >> 16 == 1 || (num & 0x00FF0000) == AG_NoMemory ? "Not enough memory." : num & AT_DeadEnd ? "Software Failure." : "Recoverable Alert.";
	b[0] = 0; b[1] = 38; b[2] = 15; b += 3;
	while ((*b++ = *k++)) ;
	*b++ = 1; b[0] = 0; b[1] = 234; b[2] = 15; b += 3;
	for (k = "Press left mouse button to continue."; (*b++ = *k++); ) ;
	*b++ = 1; b[0] = 0; b[1] = 142; b[2] = 30; b += 3;
	arg[0] = num; arg[1] = task;
	RawDoFmt("Error:  %04x %04x   Task:  %08lx", arg, (VOID (*)())copy, b);
	while (*b++) ;
	*b = 0;
}

static void show(struct ExecBase *SysBase, ULONG num, ULONG task)
{
	struct IntuitionBase *IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 0); UBYTE b[160];
	if (!IntuitionBase) return;
	alerttext(SysBase, b, num, task);
	if (num & AT_DeadEnd) DisplayAlert(num, b, 40); else TimedDisplayAlert(num, b, 40, 560);	/* 11 seconds, like 3.1 */
	CloseLibrary((struct Library *)IntuitionBase);
}

APTR x_hook(void)					/* resident "alert.hook": what happened before the reset */
{
	struct ExecBase *SysBase = *(struct ExecBase **)4;
	if (SysBase->LastAlert[0] != -1) show(SysBase, SysBase->LastAlert[0], SysBase->LastAlert[1]);
	return NULL;
}

void c_alert(R(ULONG, num, d7), S)
{
	volatile UBYTE *led = (volatile UBYTE *)0xBFE001; ULONG task = (ULONG)THIS, n, k; UWORD sr;
	if (!(num & AT_DeadEnd)) {
		register struct ExecBase *a6 __asm("a6") = SysBase;	/* a5 kept by hand: it is the frame pointer here, and gcc does not put it back for a clobber list */
		__asm volatile("move.l %%a5,-(%%sp)\n\tlea 1f(%%pc),%%a5\n\tjsr -30(%%a6)\n\tbra.s 2f\n1:\tmove.w (%%sp),%0\n\trte\n2:\tmove.l (%%sp)+,%%a5" : "=&d"(sr) : "a"(a6) : "d0", "d1", "a0", "a1", "cc", "memory");
		if (!(sr & 0x2000) && THIS && FindName(&SysBase->LibList, "intuition.library")) { show(SysBase, num, task); return; }
	}
	for (k = 0; k < 6; k++) {
		*led ^= 2;
		for (n = 150000; n; n--) (void)*led;		/* CIA: as slow on every machine */
	}
	if (!(num & AT_DeadEnd)) return;
	Disable();
	*(volatile ULONG *)0x100 = num; *(volatile ULONG *)0x104 = task; *(volatile ULONG *)0 = 0x48454C50;
	ColdReboot();
}

/* ---- odds and ends */

APTR c_taggedopen(R(ULONG, n, d0), S)
{
	static const char *const names[] = { "graphics.library", "layers.library", "intuition.library", "dos.library", "icon.library", "expansion.library", "utility.library", "keymap.library", "gadtools.library", "workbench.library" };
	return n - 1 < 10 ? OpenLibrary((APTR)names[n - 1], 0) : NULL;
}

/* $D0: A600, $D1: A1200, one bit at a time. In an A2000 nobody is there and any bits come back, on the real one a steady $DF (tests/gayle.c): no Gayle */
static UBYTE gayleid(void)
{
	volatile UBYTE *g = (volatile UBYTE *)0xDE1000; UBYTE id = 0, i;
	*g = 0;
	for (i = 8; i; i--) id = (id << 1) | (*g >> 7);
	return id;
}
ULONG c_readgayle(S)
{
	UBYTE id, again;
	Disable(); id = gayleid(); again = gayleid(); Enable();
	return id == again && (id & 0xFE) == 0xD0 ? id : 0;
}

/* ---- start */

static void setvec(UBYTE *base, LONG offset, APTR f) { *(APTR *)(base + offset + 2) = f; }

/* the end of chip memory: a word that stays, and nothing changes at 0. Every 4 KB: SoftKick ends memory with one such page. What was there stays, KickTags lie there */
static ULONG chipsize(void)
{
	volatile ULONG *zero = (volatile ULONG *)0, *p; ULONG keep = *zero, a, old, ok;
	for (a = 0x1000; a < 0x200000; a += 0x1000) {
		p = (volatile ULONG *)a; old = *p; *zero = 0;
		*p = 0xA5F01E3C; ok = *zero == 0 && *p == 0xA5F01E3C;
		*p = 0x5A0FE1C3; ok &= *zero == 0 && *p == 0x5A0FE1C3;
		if (*zero) break;				/* the same memory again */
		*p = old;
		if (!ok) break;
	}
	*zero = keep;
	return a;
}

/* the end of slow memory (an A500's trapdoor), 0: none. Without it the custom chips answer there: +$1C are INTENAR and INTREQR, which cannot be written.
   Not beyond $D80000, that is the A600's and A1200's IDE and PCMCIA side */
static ULONG slowsize(void)
{
	ULONG a, *first = (ULONG *)0xC0001C;
	if (!x_ram(first, (ULONG *)0)) return 0;
	for (a = 0xC40000; a < 0xD80000 && x_ram((ULONG *)(a + 0x1C), first); a += 0x40000) ;
	return a;
}

/* called once, supervisor mode, stack below $400: a first ExecBase in chip memory, enough for expansion.library */
void x_start(void)
{
	ULONG help = *(ULONG *)0, num = *(ULONG *)0x100, task = *(ULONG *)0x104, top, cpu, i, keep[3] = { 0, 0, 0 }, cool = 0, alert3 = 0, oldbase = *(ULONG *)4; APTR *v = (APTR *)0;
	struct Base *b; struct ExecBase *SysBase; struct MemHeader *mh; struct Resident **t; UBYTE *raw; UWORD n; BOOL warm;

	for (i = 2; i < 64; i++) v[i] = (APTR)x_early;
	cpu = x_cpu();
	if ((warm = x_valid((APTR)oldbase))) {
		SysBase = (struct ExecBase *)oldbase;
		if (SysBase->ColdCapture) { x_cold(SysBase); oldbase = *(ULONG *)4; SysBase = (struct ExecBase *)oldbase; }
		keep[0] = (ULONG)SysBase->KickMemPtr; keep[1] = (ULONG)SysBase->KickTagPtr; keep[2] = (ULONG)SysBase->KickCheckSum;
		cool = (ULONG)SysBase->CoolCapture; alert3 = SysBase->LastAlert[3];
	}
	top = chipsize();
	mh = (struct MemHeader *)((cpu >> 16) >= 40 ? 0x1000 : 0x400);	/* 68040: the first 4 KB stay out of the list, a page an MMU tool may lock */
	raw = (UBYTE *)(mh + 1) + (((x_tableend - x_table) * 6 + 3) & ~3);
	b = (struct Base *)raw; SysBase = &b->e;
	clear(mh, raw + sizeof(*b) - (UBYTE *)mh);
	c_makefunctions(raw, x_table, NULL, SysBase);
	b->cpu = cpu >> 16; b->fmt = b->cpu >= 10; b->fpu = (cpu & (AFF_68881 | AFF_FPU40)) != 0;
	if (b->fmt) setvec(raw, -528, x_getcc10);
	if (b->cpu >= 40) { setvec(raw, -636, x_ccu40); setvec(raw, -642, x_cce40); setvec(raw, -648, x_cc40); setvec(raw, -762, x_pre40); setvec(raw, -768, x_post40); }
	else if (b->cpu >= 20) { setvec(raw, -636, x_ccu20); setvec(raw, -642, x_cce20); setvec(raw, -648, x_cc20); if (b->cpu == 30) setvec(raw, -768, x_post30); }
	*(APTR *)4 = b;

	SysBase->LibNode.lib_Node.ln_Type = NT_LIBRARY; SysBase->LibNode.lib_Node.ln_Pri = -100; SysBase->LibNode.lib_Node.ln_Name = (char *)x_name;
	SysBase->LibNode.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED; SysBase->LibNode.lib_NegSize = (x_tableend - x_table) * 6; SysBase->LibNode.lib_PosSize = sizeof(struct ExecBase);
	SysBase->LibNode.lib_Version = 40; SysBase->LibNode.lib_Revision = 100; SysBase->LibNode.lib_IdString = (APTR)x_id; SysBase->LibNode.lib_OpenCnt = 1;
	SysBase->SoftVer = x_rom[7];
	SysBase->ChkBase = warm ? 0 : oldbase;			/* expansion.library: perhaps that memory only comes back with the boards */
	SysBase->CoolCapture = (APTR)cool; SysBase->KickMemPtr = (APTR)keep[0]; SysBase->KickTagPtr = (APTR)keep[1]; SysBase->KickCheckSum = (APTR)keep[2];
	SysBase->LastAlert[0] = -1; SysBase->LastAlert[3] = alert3;
	if (help == 0x48454C50) { SysBase->LastAlert[0] = num; SysBase->LastAlert[1] = task; }
	SysBase->MaxLocMem = top; SysBase->AttnFlags = (UWORD)cpu | (b->fpu ? 0x8000 : 0);
	SysBase->IDNestCnt = SysBase->TDNestCnt = -1;
	SysBase->TaskTrapCode = SysBase->TaskExceptCode = (APTR)x_guru; SysBase->TaskExitCode = (APTR)x_exit;
	SysBase->TaskSigAlloc = 0xFFFF; SysBase->TaskTrapAlloc = 0x8000;
	SysBase->Quantum = SysBase->Elapsed = 4; SysBase->ex_LaunchPoint = (ULONG)x_switch;
	for (i = 0; i < 8; i++) newlist((&SysBase->MemList) + i);
	newlist(&SysBase->SemaphoreList); newlist(&SysBase->ex_MemHandlers);
	for (i = 0; i < 5; i++) { newlist(&SysBase->SoftInts[i]); SysBase->SoftInts[i].sh_List.lh_Type = NT_SOFTINT; }
	SysBase->ResourceList.lh_Type = NT_RESOURCE; SysBase->DeviceList.lh_Type = NT_DEVICE; SysBase->IntrList.lh_Type = NT_INTERRUPT; SysBase->LibList.lh_Type = NT_LIBRARY;
	SysBase->PortList.lh_Type = NT_MSGPORT; SysBase->TaskReady.lh_Type = SysBase->TaskWait.lh_Type = NT_TASK; SysBase->SemaphoreList.lh_Type = NT_SIGNALSEM; SysBase->MemList.lh_Type = NT_MEMORY;

	mh->mh_Node.ln_Type = NT_MEMORY; mh->mh_Node.ln_Pri = -10; mh->mh_Node.ln_Name = "chip memory";
	mh->mh_Attributes = MEMF_PUBLIC | MEMF_CHIP | MEMF_LOCAL | MEMF_24BITDMA;
	mh->mh_Lower = (APTR)(mh + 1); mh->mh_Upper = (APTR)top;
	mh->mh_First = (struct MemChunk *)(((ULONG)(b + 1) + 7) & ~7); mh->mh_First->mc_Next = NULL; mh->mh_First->mc_Bytes = mh->mh_Free = top - (ULONG)mh->mh_First;
	AddHead(&SysBase->MemList, &mh->mh_Node);
	if ((top = slowsize())) {
		SysBase->MaxExtMem = (APTR)top;
		mh = (struct MemHeader *)0xC00000; clear(mh, sizeof(*mh));
		mh->mh_Node.ln_Type = NT_MEMORY; mh->mh_Node.ln_Pri = -5; mh->mh_Node.ln_Name = "memory";
		mh->mh_Attributes = MEMF_PUBLIC | MEMF_FAST | MEMF_LOCAL | MEMF_24BITDMA;
		mh->mh_Lower = mh->mh_First = (APTR)(mh + 1); mh->mh_Upper = (APTR)top;
		mh->mh_First->mc_Next = NULL; mh->mh_First->mc_Bytes = mh->mh_Free = top - (ULONG)mh->mh_First;
		AddHead(&SysBase->MemList, &mh->mh_Node);
	}

	for (i = 2; i < 64; i++) v[i] = (APTR)(i < 25 ? x_vec2 + (i - 2) : x_vec25 + (i - 25));
	v[8] = (APTR)x_priv;
	for (i = 0; i < 7; i++) v[25 + i] = x_levels[i];

	t = AllocMem(4 * 128, MEMF_PUBLIC);
	n = scan(t, 0, 127, (const UWORD *)0xF80000, (const UWORD *)0x1000000);
	n = scan(t, n, 127, (const UWORD *)0xF00000, (const UWORD *)0xF80000);
	i = x_peek((APTR)0xE00000); if (i == 0x1111 || i == 0x1114) n = scan(t, n, 127, (const UWORD *)0xE00000, (const UWORD *)0xE80000);
	t[n] = NULL;
	SysBase->ResModules = t;
	InitCode(RTF_SINGLETASK, 0);				/* expansion.library, then x_init(), which does not come back */
}

static void movelist(struct List *l)			/* the list's head has been copied to here */
{
	if ((ULONG)l->lh_TailPred && l->lh_Head->ln_Succ) { l->lh_Head->ln_Pred = (struct Node *)&l->lh_Head; l->lh_TailPred->ln_Succ = (struct Node *)&l->lh_Tail; }
	else newlist(l);
}

static void first(void)					/* the task "exec.library" */
{
	struct ExecBase *SysBase = *(struct ExecBase **)4;
	clear((APTR)0x100, 0x300);				/* the vectors for boards; the first stack was there */
	*(volatile UWORD *)0xDFF096 = 0x8200;
	INTREQW = 0x7FFF; INTENAW = 0x8004; INTENAW = 0xC000;
	if (SysBase->CoolCapture) x_call(SysBase->CoolCapture);
	InitCode(RTF_COLDSTART, 0);				/* strap starts the system */
	RemTask(NULL);
}

/* this module's rt_Init, after expansion.library: all memory is there. ExecBase goes where it survives a reset and is fast */
APTR x_init(void)
{
	struct ExecBase *old = *(struct ExecBase **)4, *SysBase = old; struct Resident **t; ULONG i, neg = (old->LibNode.lib_NegSize + 3) & ~3, *k; UWORD n; UBYTE *m, *stack; struct Chain *c; struct Task *task; struct MemList *ml; struct MemHeader *mh;
	static const UBYTE chains[5] = { 3, 5, 4, 13, 15 };

	for (mh = (struct MemHeader *)SysBase->MemList.lh_Head; mh->mh_Node.ln_Succ; mh = (struct MemHeader *)mh->mh_Node.ln_Succ) mh->mh_Attributes |= MEMF_KICK;	/* this memory is there again when KickMemPtr is looked at */
	if (SysBase->KickMemPtr || SysBase->KickTagPtr) {	/* programs that want to survive: their memory first */
		BOOL ok = kicksum(SysBase, TRUE) == (ULONG)SysBase->KickCheckSum;
		for (ml = SysBase->KickMemPtr; ok && ml; ml = (struct MemList *)ml->ml_Node.ln_Succ)
			for (i = 0; ok && i < ml->ml_NumEntries; i++) ok = AllocAbs(ml->ml_ME[i].me_Length, ml->ml_ME[i].me_Addr) != NULL;
		if (!ok) SysBase->KickMemPtr = SysBase->KickTagPtr = SysBase->KickCheckSum = NULL;
	}
	n = 0; for (t = (struct Resident **)SysBase->ResModules; t[n]; n++) ;
	if ((k = SysBase->KickTagPtr)) while (*k) { if (*k & 0x80000000) k = (ULONG *)(*k & 0x7FFFFFFF); else { if (n < 127) n = insert(t, n, (struct Resident *)*k); k++; } }
	t[n++] = NULL;
	if ((m = AllocMem(neg + sizeof(struct Base), MEMF_PUBLIC))) {	/* the best memory there is, on a Zorro board too */
		CopyMem((UBYTE *)old - neg, m, neg + sizeof(struct Base));
		Disable();
		SysBase = (struct ExecBase *)(m + neg);
		for (i = 0; i < 8; i++) movelist((&SysBase->MemList) + i);
		movelist(&SysBase->SemaphoreList); movelist((struct List *)&SysBase->ex_MemHandlers);
		for (i = 0; i < 5; i++) movelist((struct List *)&SysBase->SoftInts[i]);
		*(struct ExecBase **)4 = SysBase;
		CacheClearU();
		SysBase->IDNestCnt = -1;
		FreeMem((UBYTE *)old - neg, neg + sizeof(struct Base));
	}
	/* room for graphics.library's first copper list (first() in graphics/start.c) at the lowest address there is, as 3.1 has it: games that take
	 * the machine over after LoadView(NULL) load themselves from $1000 on and leave that list running */
	if ((k = AllocMem(LOWCOP, MEMF_CHIP))) { k[0] = LOWMAGIC; k[1] = ~(ULONG)k; }
	if ((k = AllocMem(n * 4, MEMF_PUBLIC))) { CopyMem(t, k, n * 4); SysBase->ResModules = k; FreeMem(t, 4 * 128); }
	stack = AllocMem(6144, MEMF_PUBLIC | (TypeOfMem(SysBase) & MEMF_CHIP ? MEMF_REVERSE : 0));	/* chip memory: at the end, in one piece it is worth more */
	SysBase->SysStkLower = stack; SysBase->SysStkUpper = stack + 6144;
	c = AllocMem(5 * sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
	for (i = 0; i < 16; i++) SysBase->IntVects[i].iv_Code = (VOID (*)())x_null;
	for (i = 0; i < 5; i++, c++) {
		n = chains[i]; newlist(c); c->list.lh_Type = NT_INTERRUPT; c->bit = n == 15 ? 0 : 1 << n;
		SysBase->IntVects[n].iv_Data = c; SysBase->IntVects[n].iv_Code = (VOID (*)())x_chain;
	}
	SysBase->IntVects[2].iv_Code = (VOID (*)())x_soft;
	AddLibrary(&SysBase->LibNode);
	SysBase->ChkBase = ~(ULONG)SysBase; SysBase->ChkSum = 0;
	for (i = 0, n = 0; i < 24; i++) n += ((UWORD *)&SysBase->SoftVer)[i];
	SysBase->ChkSum = ~n;

	m = AllocMem(4096 + sizeof(struct Task) + 4, MEMF_PUBLIC | MEMF_CLEAR);
	task = (struct Task *)(m + 4096 + 4);
	task->tc_Node.ln_Type = NT_TASK; task->tc_Node.ln_Name = (char *)x_name; task->tc_State = TS_RUN; task->tc_IDNestCnt = task->tc_TDNestCnt = -1;
	task->tc_SigAlloc = 0xFFFF; task->tc_TrapAlloc = 0x8000; task->tc_TrapCode = SysBase->TaskTrapCode; task->tc_ExceptCode = SysBase->TaskExceptCode;
	task->tc_SPLower = m; task->tc_SPUpper = task->tc_SPReg = m + 4096; newlist(&task->tc_MemEntry);
	SysBase->ThisTask = task;
	x_go(SysBase->SysStkUpper, m + 4096, first);
	return NULL;
}
