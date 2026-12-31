/* SPDX-License-Identifier: MPL-2.0 */
/* ramdrive.device: a disk in memory that is still there after a reset (RAD:). A unit is as large as the mounted device that names it. Its memory hangs on
 * exec's KickMemPtr and KickTagPtr; after a reset exec starts the tag, and the unit puts itself on the list of boot devices. docs/ramdrive.md. */
#include <exec/types.h>
#include <exec/errors.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <exec/semaphores.h>
#include <devices/trackdisk.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <libraries/expansion.h>
#include <libraries/expansionbase.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include <stddef.h>

#define EB (*(struct ExecBase **)4)
#define MAGIC 0x4f4b5244		/* OKRD */
/* After a reset exec takes the pieces back one by one with AllocAbs(), and each time writes the header of the free memory that is left, 8 bytes, right behind
 * the piece. Whatever lies there next would lose its start: so each piece begins with 8 bytes that nobody needs. */
#define GAP 8
#define KICKMEM (MEMF_KICK | MEMF_REVERSE | MEMF_PUBLIC | MEMF_CLEAR)
#define ENVS 21				/* longs of the environment that are kept */

struct Rad {
	struct MemList ml;		/* two entries: this, the disk */
	struct MemEntry second;
	struct Resident tag;
	ULONG tags[2];
	char tagname[20];
	UWORD code[48];
	struct Rad *next;
	struct SignalSemaphore sem;	/* shared while a request copies, exclusive while the disk goes away */
	ULONG number, flags, size;
	UBYTE *data;			/* NULL: killed */
	UWORD change;
	ULONG env[ENVS];
	char name[34];
};

struct Dev {
	struct Library lib;
	UWORD pad;
	ULONG magic;			/* at 36 and 40: the stub in entry.S */
	void (*revive)(struct Dev *d, UWORD *code);
	struct Rad *units;
	char name[34];
};

extern const char d_name[], d_id[], d_expname[], d_dosname[];
extern UWORD d_stub[], d_stubend[];
extern void d_null(void);

/* 16 x 16 bits: all that a 68000 can do without a library */
static ULONG mul(UWORD a, UWORD b)
{
	ULONG r = a;

	__asm("mulu.w %1,%0" : "+d"(r) : "d"(b) : "cc");
	return r;
}

static void copy(char *to, const char *from)
{
	while ((*to++ = *from++)) ;
}

static void newsum(struct ExecBase *SysBase)
{
	SysBase->KickCheckSum = (APTR)SumKickData();
}

/* take a module and its memory off exec's lists: the next reset gives it back */
static void forget(struct ExecBase *SysBase, struct Resident *r)
{
	ULONG *link = (ULONG *)&SysBase->KickTagPtr, *p, bit = 0;	/* link: what leads to p, a table of tags */
	struct MemList **m = (struct MemList **)&SysBase->KickMemPtr, *l;
	UWORD i;

	while ((p = (ULONG *)(*link & 0x7fffffff))) {
		if ((struct Resident *)*p == r) {
			if (p[1] & 0x80000000) *link = (p[1] & 0x7fffffff) | bit;
			else *link = p[1] ? (ULONG)(p + 1) | bit : 0;
			break;
		}
		while (*p && !(*p & 0x80000000)) {			/* others side by side: close the gap */
			if ((struct Resident *)*p == r) {
				do p[0] = p[1]; while (*p && !(*p++ & 0x80000000));
				goto memory;
			}
			p++;
		}
		if (!*p) break;
		link = p;
		bit = 0x80000000;
	}
memory:
	for (; (l = *m); m = (struct MemList **)&l->ml_Node.ln_Succ)
		for (i = 0; i < l->ml_NumEntries; i++)
			if ((ULONG)r - (ULONG)l->ml_ME[i].me_Addr < l->ml_ME[i].me_Length) {
				*m = (struct MemList *)l->ml_Node.ln_Succ;
				newsum(SysBase);
				return;
			}
	newsum(SysBase);
}

/* after a reset: exec has kept the memory, make a boot device of it */
static void revive(struct Dev *d, UWORD *code)
{
	struct ExecBase *SysBase = EB;
	struct Rad *u = (struct Rad *)((UBYTE *)code - offsetof(struct Rad, code));
	struct Library *ExpansionBase;
	struct DeviceNode *n;
	struct BootNode *b;
	ULONG p[4 + ENVS];
	UWORD i;

	InitSemaphore(&u->sem);
	u->change = 1;
	u->next = d->units;
	d->units = u;
	if (!(ExpansionBase = OpenLibrary(d_expname, 36))) return;
	p[0] = (ULONG)u->name;
	p[1] = (ULONG)d_name;
	p[2] = u->number;
	p[3] = u->flags;
	for (i = 0; i < ENVS; i++) p[4 + i] = u->env[i];
	/* not AddBootNode: that makes a node of type 0, which is mounted but never booted from */
	if ((n = MakeDosNode(p)) && (b = AllocMem(sizeof(*b), MEMF_PUBLIC | MEMF_CLEAR))) {
		b->bn_Node.ln_Type = NT_BOOTNODE;
		b->bn_Node.ln_Pri = u->env[0] >= DE_BOOTPRI ? (BYTE)u->env[DE_BOOTPRI] : 0;
		b->bn_DeviceNode = n;
		Forbid();
		Enqueue(&((struct ExpansionBase *)ExpansionBase)->MountList, &b->bn_Node);
		Permit();
	}
	CloseLibrary(ExpansionBase);
}

/* a unit of 3.1's driver: its tag points into 3.1's ROM. Runs at priority 25, before exec comes to the units (20) */
void d_init(struct Dev *d)
{
	struct ExecBase *SysBase = EB;
	ULONG *p;

	d->magic = MAGIC;
	d->revive = revive;
	d->lib.lib_Revision = 100;
again:
	for (p = SysBase->KickTagPtr; p && *p; ) {
		struct Resident *r = (struct Resident *)*p;
		const char *a = "ramdrive.unit", *b;

		if (*p & 0x80000000) {
			p = (ULONG *)(*p & 0x7fffffff);
			continue;
		}
		for (b = r->rt_Name; b && *a && *a == *b; a++, b++) ;
		if (b && !*a && ((ULONG)r->rt_Init >= 0xf80000 && (ULONG)r->rt_Init < 0x1000000)) {
			r->rt_Init = (APTR)d_null;
			forget(SysBase, r);
			goto again;
		}
		p++;
	}
}

/* is this the mounted device for the unit? */
static struct FileSysStartupMsg *startup(struct ExecBase *SysBase, struct DeviceNode *n, ULONG unit)
{
	struct FileSysStartupMsg *f = BADDR(n->dn_Startup);
	const char *a = d_name;
	UBYTE *b;
	UWORD k;

	if ((ULONG)n->dn_Startup < 64 || n->dn_Startup & 0xc0000000 || !TypeOfMem(f)) return NULL;
	b = BADDR(f->fssm_Device);
	if (f->fssm_Unit != unit || f->fssm_Device & 0xc0000000 || !TypeOfMem(b) || !TypeOfMem(BADDR(f->fssm_Environ))) return NULL;
	k = *b++;
	while (k && *a && *b == *a) a++, b++, k--;
	return !*a && (!k || !*b) ? f : NULL;
}

/* the size of the disk in bytes, 0: none */
static ULONG size(ULONG *e)
{
	ULONG n, high = e[DE_UPPERCYL] + 1, bytes = e[DE_SIZEBLOCK] << 2;

	if (e[0] < DE_UPPERCYL || e[DE_NUMHEADS] > 0xffff || e[DE_BLKSPERTRACK] > 0xffff || e[DE_SIZEBLOCK] > 0x2000 || high > 0xffff) return 0;
	n = mul(e[DE_NUMHEADS], e[DE_BLKSPERTRACK]);
	if (n > 0xffff) return 0;
	n = mul(n, high);
	if (mul(n >> 16, bytes) > 0x7fff) return 0;
	n = (mul(n >> 16, bytes) << 16) + mul(n, bytes);
	return n > 0x7fffff00 ? 0 : n;
}

/* a new disk is ready for use, as with 3.1: an empty volume RAM_n. Nothing that needs more than 25 blocks of bitmap */
static void format(struct Rad *u)
{
	ULONG *e = u->env, l = e[DE_SIZEBLOCK], n, root, last, b, bit = 1, sum, i, *r, *m, *w;
	UWORD track = mul(e[DE_NUMHEADS], e[DE_BLKSPERTRACK]), k = 0;
	char *name;

	if (e[0] < DE_DOSTYPE || (e[DE_DOSTYPE] & ~7) != 0x444f5300 || l < 128 || (n = mul(track, e[DE_UPPERCYL] + 1 - e[DE_LOWCYL])) > 50000 || n < 8) return;
	r = (ULONG *)u->data + mul(mul(track, e[DE_LOWCYL]), l);
	*r = e[DE_DOSTYPE];
	root = last = (n - 1 + e[DE_RESERVEDBLKS]) >> 1;
	r += mul(root, l);
	for (i = e[DE_RESERVEDBLKS]; i < n; i += (l - 1) << 5) r[l - 49 + k++] = ++last;
	m = r + l;
	if (e[DE_DOSTYPE] & 4) {			/* the types with a directory cache: an empty one behind the bitmap */
		w = r + mul(++last - root, l);
		r[l - 2] = w[1] = last;
		w[2] = root;
		w[0] = 33;
		w[5] = -(33 + last + root);
	}
	r[0] = 2;
	r[3] = l - 56;
	r[l - 50] = -1;
	r[l - 1] = 1;
	name = (char *)(r + l - 20);
	copy(name, "\005RAM_0");
	name[5] += (UWORD)u->number % 10;
	w = m + 1;
	for (b = e[DE_RESERVEDBLKS]; b < n; b++) {
		if (b < root || b > last) *w |= bit;
		if ((bit <<= 1)) continue;
		bit = 1;
		if (++w == m + l) {
			m = w;
			w++;
		}
	}
	for (b = root; k-- != (UWORD)-1; b++, r += l) {		/* each sums up to 0 */
		for (sum = i = 0; i < l; i++) sum += r[i];
		r[b == root ? 5 : 0] = -sum;
	}
}

static struct Rad *create(struct Dev *d, struct ExecBase *SysBase, ULONG number)
{
	struct DosLibrary *dos = (struct DosLibrary *)FindName(&SysBase->LibList, d_dosname);
	struct DeviceNode *n = NULL;
	struct FileSysStartupMsg *f = NULL;
	struct Rad *u;
	UBYTE *s;
	ULONG *e, bytes, i;

	if (!dos || !dos->dl_Root) return NULL;
	n = BADDR(((struct DosInfo *)BADDR(dos->dl_Root->rn_Info))->di_DevInfo);
	while (n && !(n->dn_Type == DLT_DEVICE && (f = startup(SysBase, n, number)))) n = BADDR(n->dn_Next);
	if (!n) return NULL;
	e = BADDR(f->fssm_Environ);
	if (!(bytes = size(e))) return NULL;
	if (!(s = AllocMem(sizeof(*u) + GAP, KICKMEM))) return NULL;
	u = (struct Rad *)(s + GAP);
	if (!(s = AllocMem(bytes + GAP, KICKMEM))) {
		FreeMem((UBYTE *)u - GAP, sizeof(*u) + GAP);
		return NULL;
	}
	u->data = s + GAP;
	u->size = bytes;
	u->number = number;
	u->flags = f->fssm_Flags;
	for (i = 0; i <= e[0] && i < ENVS; i++) u->env[i] = e[i];
	if (u->env[0] >= ENVS) u->env[0] = ENVS - 1;
	s = BADDR(n->dn_Name);
	for (i = 0; i < s[0] && i < 31; i++) u->name[i] = s[i + 1];
	copy(u->tagname, "ramdrive.unit 00\r\n");
	u->tagname[14] += (UWORD)number / 10;
	u->tagname[15] += (UWORD)number % 10;
	for (i = 0; d_stub + i < d_stubend; i++) u->code[i] = d_stub[i];
	u->tag.rt_MatchWord = RTC_MATCHWORD;
	u->tag.rt_MatchTag = &u->tag;
	u->tag.rt_EndSkip = u + 1;
	u->tag.rt_Flags = RTF_COLDSTART;
	u->tag.rt_Pri = 20;
	u->tag.rt_Name = u->tagname;
	u->tag.rt_IdString = u->tagname;
	u->tag.rt_Init = u->code;
	u->ml.ml_NumEntries = 2;
	u->ml.ml_ME[0].me_Addr = (UBYTE *)u - GAP;
	u->ml.ml_ME[0].me_Length = sizeof(*u) + GAP;
	u->second.me_Addr = u->data - GAP;
	u->second.me_Length = bytes + GAP;
	u->ml.ml_Node.ln_Succ = SysBase->KickMemPtr;
	SysBase->KickMemPtr = u;
	u->tags[0] = (ULONG)&u->tag;
	u->tags[1] = SysBase->KickTagPtr ? (ULONG)SysBase->KickTagPtr | 0x80000000 : 0;
	SysBase->KickTagPtr = u->tags;
	newsum(SysBase);
	format(u);
	CacheClearU();
	InitSemaphore(&u->sem);
	u->change = 1;
	u->next = d->units;
	d->units = u;
	return u;
}

static struct Rad *find(struct Dev *d, ULONG number)
{
	struct Rad *u;

	for (u = d->units; u && (u->number != number); u = u->next) ;
	return u;
}

/* exec calls these under Forbid() */
void d_open(ULONG number, struct IOExtTD *io, struct Dev *d)
{
	struct ExecBase *SysBase = EB;
	struct Rad *u = number > 99 ? NULL : find(d, number);

	if (!u && number <= 99) u = create(d, SysBase, number);
	if (!u) {
		io->iotd_Req.io_Error = IOERR_OPENFAIL;
		io->iotd_Req.io_Device = NULL;
		io->iotd_Req.io_Unit = NULL;
		return;
	}
	d->lib.lib_OpenCnt++;
	io->iotd_Req.io_Unit = (APTR)u;
	io->iotd_Req.io_Error = 0;
	io->iotd_Req.io_Message.mn_Node.ln_Type = NT_REPLYMSG;
}

void d_close(struct IOExtTD *io, struct Dev *d)
{
	io->iotd_Req.io_Device = (APTR)-1;
	io->iotd_Req.io_Unit = (APTR)-1;
	d->lib.lib_OpenCnt--;
}

/* the disk goes, its memory too; the unit stays and answers with errors until the next reset, or it would come back with the next one who asks.
 * The answer is its name, for the command RemRAD */
char *d_kill(ULONG number, struct Dev *d)
{
	struct ExecBase *SysBase = EB;
	struct Rad *u;
	char *name = NULL;
	UWORD i;

	Forbid();
	u = find(d, number);
	Permit();
	if (!u) return NULL;
	ObtainSemaphore(&u->sem);
	if (u->data) {
		Forbid();
		forget(SysBase, &u->tag);
		Permit();
		FreeMem(u->data - GAP, u->size + GAP);
		u->data = NULL;
		u->change++;
		name = d->name;
		copy(name, u->name);
		for (i = 0; name[i]; i++) ;
		name[i++] = ':';
		name[i] = 0;
	}
	ReleaseSemaphore(&u->sem);
	return name;
}

void d_begin(struct IOExtTD *io, struct Dev *d)
{
	struct ExecBase *SysBase = EB;
	struct Rad *u = (struct Rad *)io->iotd_Req.io_Unit;
	ULONG off = io->iotd_Req.io_Offset, len = io->iotd_Req.io_Length;
	UWORD c = io->iotd_Req.io_Command;
	BYTE e = 0;

	io->iotd_Req.io_Message.mn_Node.ln_Type = NT_MESSAGE;
	if (c & TDF_EXTCOM && c != (UWORD)~0) {
		c &= ~TDF_EXTCOM;
		if (c != CMD_READ && c != CMD_WRITE && c != TD_FORMAT && c != CMD_UPDATE && c != CMD_CLEAR && c != TD_SEEK && c != TD_MOTOR && !(c >= TD_REMOVE && c <= TD_PROTSTATUS)) c = 0;
	}
	switch (c) {
	case CMD_READ:
	case CMD_WRITE:
	case TD_FORMAT:
		ObtainSemaphoreShared(&u->sem);
		if (!u->data) e = TDERR_DiskChanged;
		else if (off > u->size || len > u->size - off) e = IOERR_BADLENGTH;
		else {
			if (c == CMD_READ) CopyMem(u->data + off, io->iotd_Req.io_Data, len);
			else CopyMem(io->iotd_Req.io_Data, u->data + off, len);
			io->iotd_Req.io_Actual = len;
		}
		ReleaseSemaphore(&u->sem);
		break;
	case CMD_UPDATE:
	case CMD_CLEAR:
	case TD_REMOVE:
		break;
	case TD_MOTOR:
		io->iotd_Req.io_Actual = 1;
		break;
	case TD_CHANGENUM:
		io->iotd_Req.io_Actual = u->change;
		break;
	case TD_CHANGESTATE:
		io->iotd_Req.io_Actual = u->data ? 0 : 1;
		break;
	case TD_PROTSTATUS:
		io->iotd_Req.io_Actual = 0;
		break;
	case TD_GETGEOMETRY: {
		struct DriveGeometry *g = io->iotd_Req.io_Data;
		UWORD bytes = u->env[DE_SIZEBLOCK] << 2;

		if (len < sizeof(*g)) {
			e = IOERR_BADLENGTH;
			break;
		}
		g->dg_SectorSize = bytes;
		g->dg_Cylinders = u->env[DE_UPPERCYL] + 1;
		g->dg_CylSectors = mul(u->env[DE_NUMHEADS], u->env[DE_BLKSPERTRACK]);
		g->dg_TotalSectors = mul(g->dg_CylSectors, g->dg_Cylinders);
		g->dg_Heads = u->env[DE_NUMHEADS];
		g->dg_TrackSectors = u->env[DE_BLKSPERTRACK];
		g->dg_BufMemType = MEMF_PUBLIC;
		g->dg_DeviceType = DG_DIRECT_ACCESS;
		g->dg_Flags = 0;
		g->dg_Reserved = 0;
		io->iotd_Req.io_Actual = sizeof(*g);
		break;
	}
	default:
		e = IOERR_NOCMD;
	}
	io->iotd_Req.io_Error = e;
	if (!(io->iotd_Req.io_Flags & IOF_QUICK)) ReplyMsg(&io->iotd_Req.io_Message);
}
