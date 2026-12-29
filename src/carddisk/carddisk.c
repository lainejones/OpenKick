/* SPDX-License-Identifier: MPL-2.0 */
/* carddisk.device: a memory card that has been prepared as a disk (Tools/PrepCard), CC0:. The card's own tuples say where the blocks are, how large, and with which check
 * codes. It is memory, so everything is done at once in BeginIO(), in the caller's own time; a small task only looks at new cards. docs/card.md */
#include <exec/types.h>
#include <exec/errors.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/libraries.h>
#include <exec/memory.h>
#include <devices/trackdisk.h>
#include <dos/filehandler.h>
#include <libraries/expansionbase.h>
#include <resources/card.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include <clib/cardres_protos.h>
#include <inline/cardres.h>

#define EB (*(struct ExecBase **)4)
#define SysBase EB
#define CardResource (b->card)
#define R(t, n, r) register t n __asm(#r)
#define B R(struct Base *, b, a6)
#define COMMON ((UBYTE *)0x600000)

enum { CISTPL_DEVICE = 1, CISTPL_FORMAT = 0x41, CISTPL_GEOMETRY };
struct Disk { ULONG total, bytes, offset; UWORD size, shift, step, cyls, heads, track; UBYTE check, pad; };	/* check: 0 none, 1 sum, 2 CRC */
struct Base {
	struct Library lib;
	UBYTE in, motor;		/* there is a disk */
	struct Library *card;
	struct CardHandle h;
	struct Interrupt gone, come, pins;
	struct Interrupt *remove;	/* TD_REMOVE's, the old way */
	struct List ints;		/* TD_ADDCHANGEINT requests */
	ULONG count;
	UBYTE wp, had;			/* write protected, as last seen; the card was taken by us and has gone */
	struct Disk d;			/* the last one, also when it has gone */
	struct Task task;
	ULONG stack[250];
};
typedef char enough[sizeof(struct Base) <= 1400 ? 1 : -1];	/* BASESIZE in entry.S */
#define NEWS SIGBREAKF_CTRL_E

extern const char k_name[];
void k_in(void); void k_out(void); void k_changed(void); void k_tasks(void);

static ULONG le(const UBYTE *p, UWORD n) { ULONG v = 0; while (n--) v = v << 8 | p[n]; return v; }

/* the card is ours: is it a disk? */
static BOOL look(struct Base *b)
{
	struct Disk d; struct DeviceTData dt; UBYTE t[64]; ULONG size, n; UBYTE *c = (UBYTE *)&d; UWORD i;
	for (i = 0; i < sizeof d; i++) c[i] = 0;
	if (!CopyTuple(&b->h, t, CISTPL_DEVICE, sizeof t - 2) || !(size = DeviceTuple(t, &dt))) return FALSE;
	if (!CopyTuple(&b->h, t, CISTPL_FORMAT, sizeof t - 2) || t[1] < 20 || t[2]) return FALSE;			/* 0: blocks, like a disk */
	d.offset = le(t + 4, 4); d.size = le(t + 12, 2); d.total = le(t + 14, 4);
	switch (t[3]) { case 0: break; case 1 << 3 | 1: d.check = 1; break; case 2 << 3 | 2: d.check = 2; break; default: return FALSE; }
	if (d.check && le(t + 18, 4)) return FALSE;									/* codes in a place of their own: nobody writes that */
	for (d.shift = 7; d.shift < 12 && 1 << d.shift != d.size; d.shift++) ;
	d.step = d.size + d.check;
	if (d.shift == 12 || !d.total || d.total > 0x400000 >> d.shift || d.offset > size) return FALSE;
	for (n = 0, i = 0; i < 16; i++) if (d.step >> i & 1) n += d.total << i;
	if (n > size - d.offset) return FALSE;
	d.bytes = d.total << d.shift;
	d.cyls = d.total; d.heads = d.track = 1;
	if (CopyTuple(&b->h, t, CISTPL_GEOMETRY, sizeof t - 2) && t[1] >= 4 && t[2] && t[3]) { d.track = t[2]; d.heads = t[3]; d.cyls = le(t + 4, 2); }
	CardAccessSpeed(&b->h, dt.dtd_DTspeed ? dt.dtd_DTspeed : 250);
	b->d = d; b->wp = !(ReadCardStatus() & CARD_STATUSF_WR); b->motor = 0;
	return TRUE;
}

static void tell(struct Base *b)
{
	struct Node *n;
	Forbid();
	if (b->remove) Cause(b->remove);
	for (n = b->ints.lh_Head; n->ln_Succ; n = n->ln_Succ) Cause((struct Interrupt *)((struct IOStdReq *)n)->io_Data);
	Permit();
}

/* by card.resource */
void k_inserted(struct Base *b) { Signal(&b->task, NEWS); }
void k_removed(struct Base *b) { b->had = 1; b->motor = 0; if (b->in) { b->in = 0; b->count++; } Signal(&b->task, NEWS); }

static void card(struct Base *b)
{
	if (look(b)) {
		Disable();
		if (BeginCardAccess(&b->h)) { b->in = 1; b->count++; }				/* it may have gone again */
		Enable();
	} else ReleaseCard(&b->h, 0);
}

void k_task(B)
{
	BOOL told = b->in;
	for (;;) {
		Wait(NEWS);
		if (b->had) { b->had = 0; ReleaseCard(&b->h, 0); if (told) { told = FALSE; tell(b); } }
		else if (!b->in && BeginCardAccess(&b->h)) { card(b); if (b->in) { told = TRUE; tell(b); } }
	}
}

/* CCITT's, from 0; the low byte comes first on the card */
static UWORD code(const struct Disk *d, const UBYTE *p)
{
	UWORD n = d->size, r = 0, x;
	if (d->check == 1) { UBYTE s = 0; do s += *p++; while (--n); return s; }
	do { x = (UBYTE)(r >> 8 ^ *p++); x ^= x >> 4; r = r << 8 ^ x << 12 ^ x << 5 ^ x; } while (--n);
	return r;
}

static void copy(struct Base *b, struct IOStdReq *r, BOOL write)
{
	const struct Disk *d = &b->d; ULONG len = r->io_Length, off = r->io_Offset, block, part; UBYTE *p = r->io_Data, *c; UWORD v, i; BYTE err = 0;
	if (write && b->in && b->wp) { r->io_Error = TDERR_WriteProt; return; }
	r->io_Actual = 0;
	if (!len || ((len | off) & (d->size - 1)) || off >= d->bytes || len > d->bytes - off) { r->io_Error = IOERR_BADLENGTH; return; }
	c = COMMON + d->offset;
	if (!d->check) {
		for (c += off; len; len -= part, c += part, p += part) {
			part = len > 16384 ? 16384 : len;
			if (!b->in) goto no;
			if (write) CopyMem(p, c, part); else CopyMem(c, p, part);
			if (!b->in) goto no;							/* it went while we copied: what we have is nothing */
			r->io_Actual += part;
		}
		return;
	}
	block = off >> d->shift;
	c += (block << d->shift) + (d->check == 2 ? block << 1 : block);
	for (; len; len -= d->size, p += d->size, c += d->step) {
		if (!b->in) goto no;
		if (write) {
			CopyMem(p, c, d->size); v = code(d, p);
			for (i = 0; i < d->check; i++, v >>= 8) c[d->size + i] = v;
		} else {
			CopyMem(c, p, d->size); v = code(d, p);
			for (i = 0; i < d->check; i++, v >>= 8) if (c[d->size + i] != (UBYTE)v) err = TDERR_BadSecSum;
		}
		if (!b->in) goto no;
		if (err) { r->io_Error = err; return; }
		r->io_Actual += d->size;
	}
	return;
no:	r->io_Actual = 0; r->io_Error = TDERR_DiskChanged;
}

void k_begin(R(struct IOStdReq *, r, a1), B)
{
	struct DriveGeometry *g; struct Node *n;
	r->io_Error = 0; r->io_Message.mn_Node.ln_Type = NT_MESSAGE;
	switch (r->io_Command & ~TDF_EXTCOM) {
	case CMD_READ: copy(b, r, FALSE); break;
	case CMD_WRITE: case TD_FORMAT: copy(b, r, TRUE); break;
	case CMD_UPDATE: case CMD_CLEAR: break;
	case TD_MOTOR:
		if (b->in) { r->io_Actual = b->motor; b->motor = r->io_Length != 0; } else r->io_Error = TDERR_DiskChanged;
		break;
	case TD_REMOVE: b->remove = r->io_Data; break;
	case TD_CHANGENUM: r->io_Actual = b->count; break;
	case TD_CHANGESTATE: r->io_Actual = !b->in; break;
	case TD_PROTSTATUS:
		if (b->in) b->wp = !(ReadCardStatus() & CARD_STATUSF_WR);
		r->io_Actual = b->wp; break;
	case TD_GETGEOMETRY:
		g = r->io_Data; g->dg_SectorSize = b->d.size; g->dg_TotalSectors = b->d.total; g->dg_Cylinders = b->d.cyls; g->dg_CylSectors = (ULONG)b->d.heads * b->d.track;
		g->dg_Heads = b->d.heads; g->dg_TrackSectors = b->d.track; g->dg_BufMemType = MEMF_PUBLIC; g->dg_DeviceType = DG_DIRECT_ACCESS; g->dg_Flags = DGF_REMOVABLE; g->dg_Reserved = 0;
		break;
	case TD_ADDCHANGEINT:						/* stays here until TD_REMCHANGEINT */
		r->io_Flags &= ~IOF_QUICK; Forbid(); AddTail(&b->ints, &r->io_Message.mn_Node); Permit();
		return;
	case TD_REMCHANGEINT:						/* the same request again, or one with the same interrupt */
		Forbid();
		for (n = b->ints.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == &r->io_Message.mn_Node || ((struct IOStdReq *)n)->io_Data == r->io_Data) { Remove(n); break; }
		Permit();
		break;
	default: r->io_Error = IOERR_NOCMD;
	}
	if (!(r->io_Flags & IOF_QUICK)) ReplyMsg(&r->io_Message);
}

LONG k_abort(R(struct IOStdReq *, r, a1), B) { return -1; }		/* nothing is ever waiting */

void k_open(R(struct IOStdReq *, r, a1), R(ULONG, unit, d0), R(ULONG, flags, d1), B)
{
	(void)flags;
	if (unit) { r->io_Error = IOERR_OPENFAIL; return; }
	b->lib.lib_OpenCnt++; b->lib.lib_Flags &= ~LIBF_DELEXP; r->io_Unit = (struct Unit *)b; r->io_Error = 0; r->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
}
BPTR k_close(R(struct IOStdReq *, r, a1), B) { r->io_Device = (APTR)-1; r->io_Unit = (APTR)-1; b->lib.lib_OpenCnt--; return 0; }

APTR k_init(R(struct Base *, b, d0), R(APTR, seg, a0), R(struct ExecBase *, sb, a6))
{
	static const struct { APTR code; } F[3] = { { k_out }, { k_in }, { k_changed } };
	struct Library *ExpansionBase; struct Interrupt *s = &b->gone; UWORD i; ULONG p[4 + 20]; struct DeviceNode *dn; struct BootNode *bn; (void)seg; (void)sb;
	if (!(b->card = OpenResource("card.resource"))) { FreeMem((UBYTE *)b - b->lib.lib_NegSize, b->lib.lib_NegSize + b->lib.lib_PosSize); return NULL; }
	b->lib.lib_Flags = 0; b->lib.lib_Revision = 100;
	b->ints.lh_Head = (APTR)&b->ints.lh_Tail; b->ints.lh_TailPred = (APTR)&b->ints.lh_Head;
	for (i = 0; i < 3; i++) { s[i].is_Node.ln_Name = (char *)k_name; s[i].is_Data = b; s[i].is_Code = F[i].code; }
	b->h.cah_CardNode.ln_Name = (char *)k_name; b->h.cah_CardNode.ln_Pri = -10; b->h.cah_CardRemoved = &b->gone; b->h.cah_CardInserted = &b->come; b->h.cah_CardStatus = &b->pins;
	b->task.tc_Node.ln_Type = NT_TASK; b->task.tc_Node.ln_Pri = 5; b->task.tc_Node.ln_Name = (char *)k_name; b->task.tc_UserData = b;
	b->task.tc_SPLower = b->stack; b->task.tc_SPUpper = b->stack + 250; b->task.tc_SPReg = b->stack + 250;
	b->task.tc_MemEntry.lh_Head = (APTR)&b->task.tc_MemEntry.lh_Tail; b->task.tc_MemEntry.lh_TailPred = (APTR)&b->task.tc_MemEntry.lh_Head;
	if (!OwnCard(&b->h)) card(b);						/* a card from the start is there at once: the machine may start from it */
	b->h.cah_CardFlags = CARDF_DELAYOWNERSHIP;
	if (b->in) b->count = 1;
	AddTask(&b->task, k_tasks, NULL);
	if ((ExpansionBase = OpenLibrary("expansion.library", 36))) {
		p[0] = (ULONG)"CC0"; p[1] = (ULONG)k_name; p[2] = p[3] = 0;
		p[4] = 19; p[5] = 128; p[6] = 0; p[7] = 1; p[8] = 1; p[9] = 8; p[10] = 2; p[11] = p[12] = p[13] = 0; p[14] = 4; p[15] = 5; p[16] = MEMF_PUBLIC; p[17] = 0x200000; p[18] = 0x7FFFFFFE; p[19] = 3; p[20] = 0x444F5301; p[21] = p[22] = 0; p[23] = 2;
		if (b->in) { p[5] = b->d.size >> 2; p[7] = b->d.heads; p[9] = b->d.track; p[14] = b->d.cyls - 1; }
		if ((dn = MakeDosNode(p))) {
			dn->dn_StackSize = 600; dn->dn_Priority = 10;
			if ((bn = AllocMem(sizeof *bn, MEMF_PUBLIC | MEMF_CLEAR))) {
				/* not with AddBootNode(): without a board that makes a drive that is only mounted. This one starts the machine from its boot blocks, as a floppy */
				bn->bn_Node.ln_Type = NT_BOOTNODE; bn->bn_Node.ln_Pri = 3; bn->bn_DeviceNode = dn;
				Forbid(); Enqueue(&((struct ExpansionBase *)ExpansionBase)->MountList, &bn->bn_Node); Permit();
			}
		}
		CloseLibrary(ExpansionBase);
	}
	return b;
}
