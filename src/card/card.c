/* SPDX-License-Identifier: MPL-2.0 */
/* card.resource: who has the credit card slot of an A600 or A1200, and Gayle's registers for it. docs/card.md
 * A card that comes in is offered to the handles in the order of their priorities, one after the other as they give it back; each gets it once. A card that goes: its owner
 * is told in the interrupt, and there is no next one before the owner has given it back. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/libraries.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <resources/card.h>
#include <hardware/intbits.h>
#include <devices/timer.h>
#include <proto/exec.h>

#define EB (*(struct ExecBase **)4)
#define SysBase EB
#define R(t, n, r) register t n __asm(#r)
#define B R(struct Base *, b, a6)

/* Gayle: pins (and bit 0: the slot is off, bit 1: digital audio, bit 3: write protection off); what has changed, a 0 clears it (bits 0, 1: kept; 1: reset when the card
 * goes); interrupts wanted; speed and voltage. The IDE port shares them: bit 7 of the middle two is not ours */
#define PINS   (*(volatile UBYTE *)0xDA8000)
#define CHANGE (*(volatile UBYTE *)0xDA9000)
#define WANTED (*(volatile UBYTE *)0xDAA000)
#define CONFIG (*(volatile UBYTE *)0xDAB000)
#define RESET  (*(volatile UBYTE *)0xA40000)
#define OFF 1
#define DETECT CARD_STATUSF_CCDET
#define MINE 0x7C
#define USUAL 0x6C			/* detect, BVD1, write protection, busy */
#define ATTRIBUTE 0xA00000
#define COMMON 0x600000UL
#define SETTLE 220000			/* us from a change to the look whether a card is in */

enum { CISTPL_DEVICE = 1, CISTPL_FORMAT = 0x41, DTYPE_SRAM = 6, DTYPE_DRAM };
struct Base {
	struct Library lib;
	UBYTE keep, gone;		/* bits 0 and 1 of CHANGE; the owner's card is no longer there, and it has not given it back yet */
	struct CardMemoryMap map;
	struct List handles, had;	/* whose turn is still to come with this card, and who has had it */
	UBYTE there, fresh;		/* a card is in and may be given out; nobody has been told of it yet */
	struct CardHandle *owner;
	ULONG count;
	struct Interrupt low, high;
	struct Task task;
	ULONG stack[400];
};
typedef char enough[sizeof(struct Base) <= 1840 ? 1 : -1];	/* BASESIZE in entry.S */
#define LOOK SIGBREAKF_CTRL_E		/* something has changed: is there a card? */
#define OFFER SIGBREAKF_CTRL_F

extern const char r_name[];
void r_server(void); void r_tasks(void); ULONG r_call(struct Interrupt *, ULONG);

static void clear(struct Base *b, UBYTE bits) { CHANGE = (0xFC & ~bits) | b->keep; }
static void usual(struct Base *b)
{
	Disable();
	b->keep = 0; clear(b, MINE); CONFIG = 0; WANTED = (WANTED & 0x83) | USUAL; PINS = PINS & OFF;
	Enable();
}

/* the card has gone, or is to be treated so. Interrupts are off */
static void removed(struct Base *b)
{
	struct CardHandle *h = b->owner;
	b->keep = 0; clear(b, MINE); CONFIG = 0; WANTED = (WANTED & 0x83) | USUAL; PINS = OFF;
	b->there = 0; b->count++;
	if (h && !b->gone) { b->gone = 1; if (h->cah_CardRemoved) r_call(h->cah_CardRemoved, 0); }
	Signal(&b->task, LOOK);
}

void r_interrupt(B)
{
	UBYTE c = CHANGE & WANTED & MINE; struct CardHandle *h = b->owner; ULONG r;
	if (!c) return;
	if (c & DETECT) { if (b->there) removed(b); else { clear(b, MINE); Signal(&b->task, LOOK); } return; }
	if (!h || b->gone || !h->cah_CardStatus) { clear(b, c); return; }
	r = r_call(h->cah_CardStatus, c);				/* it says what is dealt with; the rest comes again */
	clear(b, r & MINE);
	if (h->cah_CardFlags & CARDF_POSTSTATUS) r_call(h->cah_CardStatus, 0);
}

/* the next handle's turn. Under Forbid() */
static void offer(struct Base *b)
{
	struct CardHandle *h;
	if (!b->there || b->owner) return;
	if ((h = (APTR)RemHead(&b->handles))) {
		AddTail(&b->had, &h->cah_CardNode); b->owner = h;
		if (h->cah_CardFlags & CARDF_RESETREMOVE) { b->keep = 2; clear(b, 0); }
		if (h->cah_CardInserted) r_call(h->cah_CardInserted, 0);
	}
	if (b->fresh) { b->fresh = 0; b->count++; }
}

void r_task(B)
{
	struct timerequest tr; struct MsgPort p; UBYTE *c = (UBYTE *)&tr; UWORD i; ULONG s; BOOL timer; struct Node *n;
	for (i = 0; i < sizeof tr; i++) c[i] = 0;
	p.mp_Node.ln_Type = NT_MSGPORT; p.mp_Node.ln_Name = NULL; p.mp_Flags = PA_SIGNAL; p.mp_SigBit = AllocSignal(-1); p.mp_SigTask = &b->task;
	p.mp_MsgList.lh_Head = (APTR)&p.mp_MsgList.lh_Tail; p.mp_MsgList.lh_Tail = NULL; p.mp_MsgList.lh_TailPred = (APTR)&p.mp_MsgList.lh_Head;
	tr.tr_node.io_Message.mn_ReplyPort = &p; tr.tr_node.io_Message.mn_Length = sizeof tr;
	timer = !OpenDevice("timer.device", UNIT_VBLANK, (struct IORequest *)&tr, 0);
	for (;;) {
		s = Wait(LOOK | OFFER);
		if (s & LOOK) {
			do {						/* contacts bounce: until it has been quiet for a while */
				tr.tr_node.io_Command = TR_ADDREQUEST; tr.tr_time.tv_secs = 0; tr.tr_time.tv_micro = SETTLE; if (timer) DoIO((struct IORequest *)&tr);
			} while (SetSignal(0, LOOK) & LOOK);
			Forbid(); Disable();
			PINS = 0; for (i = 0; i < 20; i++) (void)PINS;		/* no pins to be seen while the slot is off */
			if (PINS & DETECT) {
				clear(b, MINE);
				if (!b->there) { b->there = b->fresh = 1; while ((n = RemHead(&b->had))) Enqueue(&b->handles, n); }
			} else if (b->gone) PINS = OFF;
			Enable(); Permit();
		}
		Forbid(); offer(b); Permit();
	}
}

struct CardHandle *r_own(R(struct CardHandle *, h, a1), B)
{
	struct CardHandle *r;
	Forbid();
	if (b->there && !b->owner && !b->fresh) r = NULL; else r = b->owner && !b->gone ? b->owner : (APTR)-1;
	if (!r || !(h->cah_CardFlags & CARDF_IFAVAILABLE)) {
		if (h->cah_CardFlags & CARDF_DELAYOWNERSHIP) { if (!r) Signal(&b->task, OFFER); r = (APTR)-1; }
		if (r) Enqueue(&b->handles, &h->cah_CardNode);
		else { AddTail(&b->had, &h->cah_CardNode); b->owner = h; if (h->cah_CardFlags & CARDF_RESETREMOVE) { Disable(); b->keep = 2; clear(b, 0); Enable(); } }
	}
	Permit();
	return r;
}

void r_release(R(struct CardHandle *, h, a1), R(ULONG, flags, d0), B)
{
	struct Node *n; UWORD i;
	Forbid();
	if (b->owner == h) {
		Disable();
		usual(b); b->owner = NULL;
		if (b->gone) { b->gone = 0; PINS = 0; Signal(&b->task, b->there ? OFFER : LOOK); } else Signal(&b->task, OFFER);
		Enable();
	}
	if (flags & CARDF_REMOVEHANDLE)
		for (i = 0; i < 2; i++) for (n = (i ? &b->had : &b->handles)->lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == &h->cah_CardNode) { Remove(n); i = 2; break; }		/* one that was turned away is not in the list */
	Permit();
}

struct CardMemoryMap *r_map(B) { return &b->map; }
static BOOL mine(struct Base *b, struct CardHandle *h) { return b->owner == h && !b->gone; }
BOOL r_begin(R(struct CardHandle *, h, a1), B) { return mine(b, h); }		/* EndCardAccess() asks the same */
ULONG r_status(B) { return PINS & MINE; }

BOOL r_resetremove(R(struct CardHandle *, h, a1), R(ULONG, on, d0), B)
{
	BOOL r;
	Disable();
	if ((r = mine(b, h))) { b->keep = on ? 2 : 0; clear(b, 0); }
	Enable();
	return r;
}

ULONG r_misc(R(struct CardHandle *, h, a1), R(ULONG, bits, d1), B)
{
	UBYTE i = bits & (CARD_INTF_BVD1 | CARD_INTF_BVD2 | CARD_INTF_BSY); ULONG r = 0;
	Disable();
	if (mine(b, h)) {
		PINS = bits & (CARD_ENABLEF_DIGAUDIO | CARD_DISABLEF_WP);
		if (bits & CARD_INTF_SETCLR) WANTED = WANTED | i; else WANTED = WANTED & ~i;
		r = i | (bits & (CARD_ENABLEF_DIGAUDIO | CARD_DISABLEF_WP));
	}
	Enable();
	return r;
}

ULONG r_speed(R(struct CardHandle *, h, a1), R(ULONG, ns, d0), B)
{
	static const struct { UWORD ns; UBYTE bits; } T[] = { { 100, 8 }, { 150, 4 }, { 250, 0 }, { 720, 12 } }; UWORD i; ULONG r = 0;
	Disable();
	if (mine(b, h)) for (i = 0; i < 4; i++) if (ns <= T[i].ns) { CONFIG = (CONFIG & 3) | T[i].bits; r = T[i].ns; break; }
	Enable();
	return r;
}

LONG r_voltage(R(struct CardHandle *, h, a1), R(ULONG, v, d0), B)
{
	LONG r;
	Disable();
	if ((r = mine(b, h))) CONFIG = (CONFIG & 12) | (v & 3);
	Enable();
	return r;
}

BOOL r_reset(R(struct CardHandle *, h, a1), B)
{
	UWORD i;
	if (!mine(b, h)) return FALSE;
	RESET = 0; for (i = 0; i < 100; i++) (void)*(volatile UBYTE *)0xBFE001;	/* 140 us, the CIA is as slow everywhere. PCMCIA wants 10 */
	(void)RESET;
	return TRUE;
}

/* ---- what the card says of itself: a chain of tuples (code, length, data) in the attribute memory, there every other byte. It may go on elsewhere: where a
 * long link says; without one, at the start of the common memory. A link target must stand there */
static UBYTE byte(struct Base *b, BOOL common, ULONG at)
{
	if (at >= (common ? b->map.cmm_CommonMemSize : b->map.cmm_AttributeMemSize >> 1)) return 0xFF;
	return *(volatile UBYTE *)(common ? COMMON + at : ATTRIBUTE + 2 * at);
}

BOOL r_tuple(R(struct CardHandle *, h, a1), R(UBYTE *, buf, a0), R(ULONG, code, d1), R(ULONG, size, d0), B)
{
	BOOL common = FALSE, first = TRUE, r = FALSE, link, none, linkc = FALSE; ULONG at = 0, to = 0, i, len; UWORD chains, tuples = 0; WORD skip = code >> 16; UBYTE c = code, old;
	if (!mine(b, h)) return FALSE;
	old = CONFIG; CONFIG = old | 12;				/* its attribute memory may be slower than the rest */
	for (chains = 0; chains < 16 && !r; chains++) {
		if (!first) {
			buf[0] = byte(b, common, at); buf[1] = byte(b, common, at + 1);
			if (buf[0] != 0x13) break;
			for (i = 0; i < 3; i++) buf[2 + i] = byte(b, common, at + 2 + i);
			if (buf[2] != 'C' || buf[3] != 'I' || buf[4] != 'S') break;
			at += buf[1] + 2;
		}
		link = none = FALSE;
		while (++tuples) {					/* 65535 are enough: memory full of zeros */
			buf[0] = byte(b, common, at); buf[1] = byte(b, common, at + 1); len = buf[1];
			if (!buf[0]) { at++; continue; }		/* a filler, without a length */
			if (buf[0] == c && --skip < 0) {
				if (size > len) size = len;
				for (i = 0; i < size; i++) buf[2 + i] = byte(b, common, at + 2 + i);
				r = TRUE; break;
			}
			if (buf[0] == 0x11 || buf[0] == 0x12) {
				linkc = buf[0] == 0x12; link = TRUE;
				for (i = 0; i < 4; i++) buf[2 + i] = byte(b, common, at + 2 + i);
				to = buf[5] << 24 | buf[4] << 16 | buf[3] << 8 | buf[2];
			}
			if (buf[0] == 0x14) { none = TRUE; link = FALSE; }	/* it takes back a link before it, too */
			if (buf[0] == 0xFF || len == 0xFF) break;
			at += len + 2;
		}
		if (!tuples) break;
		if (link) { common = linkc; at = to; }
		else if (first && !none) { common = TRUE; at = 0; }
		else break;
		first = FALSE;
	}
	CONFIG = old;
	return r;
}

/* a device tuple: type and speed of the card's memory, and its size */
ULONG r_device(R(const UBYTE *, t, a0), R(struct DeviceTData *, d, a1), B)
{
	static const UBYTE speed[] = { 0, 25, 20, 15, 10, 0, 0 }, tenths[] = { 0, 10, 12, 13, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 70, 80 };
	const UBYTE *end = t + 2 + t[1]; UBYTE id, x, e; ULONG n, size;
	if (!t[1] || !t[2] || t[2] == 0xFF || t[2] >> 4 == 14) return 0;	/* type 14: more of it follows, nobody knows what */
	id = t[2]; t += 3; d->dtd_DTtype = id >> 4;
	if ((id & 7) == 7) {
		x = *t++;
		if (x & 0x80) return 0;
		n = tenths[x >> 3];
		if ((e = x & 7)) while (--e) n = (n << 3) + (n << 1); else n = (UWORD)n / 10;
	} else n = (UWORD)(speed[id & 7] * 10);
	d->dtd_DTspeed = n;
	if (t >= end) return d->dtd_DTsize = 1;		/* no size in it */
	if (*t == 0xFF) return 0;
	x = *t & 7; size = x == 7 ? 0 : (ULONG)((*t >> 3) + 1) << (9 + 2 * x);
	return d->dtd_DTsize = size;
}

/* a program that runs where it is on the card: the place of its ROMTag, the lowest byte first */
struct Resident *r_xip(R(struct CardHandle *, h, a2), B)
{
	UBYTE t[24]; ULONG at; struct Resident *r;
	{ register struct CardHandle *a1 __asm("a1") = h; if (!r_tuple(a1, t, CISTPL_AMIGAXIP, 8, b) || t[1] < 6) return NULL; }
	at = t[5] << 24 | t[4] << 16 | t[3] << 8 | t[2];
	if (at & 1 || at >= b->map.cmm_CommonMemSize) return NULL;
	r = (APTR)(COMMON + at);
	return r->rt_MatchWord == RTC_MATCHWORD && r->rt_MatchTag == r ? r : NULL;
}

BOOL r_force(B)
{
	Disable();
	if (b->there) removed(b);
	Enable();
	return TRUE;
}
ULONG r_count(B) { return b->count; }

/* a card with plain memory that has not been prepared as anything else is more memory for the machine. Its size, and its speed is set */
static ULONG memory(struct Base *b)
{
	struct CardHandle h; struct DeviceTData d; UBYTE t[32], *c = (UBYTE *)&h; UWORD i; ULONG size = 0;
	for (i = 0; i < sizeof h; i++) c[i] = 0;
	b->owner = &h;
	if (r_tuple(&h, t, CISTPL_DEVICE, 30, b) && (size = r_device(t, &d, b)))
		if ((d.dtd_DTtype != DTYPE_SRAM && d.dtd_DTtype != DTYPE_DRAM) || size < 0x10000) size = 0;
	if (size && r_tuple(&h, t, CISTPL_FORMAT, 20, b)) size = 0;
	if (size) { r_speed(&h, d.dtd_DTspeed ? d.dtd_DTspeed : 250, b); }
	b->owner = NULL;
	return size;
}

APTR r_init(R(struct Base *, b, d0), R(APTR, seg, a0), R(struct ExecBase *, sb, a6))
{
	struct MemHeader *m; UWORD i; ULONG size; struct Interrupt *s; (void)seg;
	{ register ULONG id __asm("d0"); register struct ExecBase *a6 __asm("a6") = sb; __asm volatile("jsr -816(%%a6)" : "=d"(id) : "a"(a6) : "d1", "a0", "a1", "cc", "memory"); if (!id) goto no; }	/* ReadGayle() */
	for (m = (APTR)sb->MemList.lh_Head; m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ) if ((ULONG)m->mh_Upper > COMMON && (ULONG)m->mh_Lower < ATTRIBUTE) goto no;	/* memory of a board is where the card's would be */
	b->lib.lib_Flags = 0; b->lib.lib_Revision = 100;
	b->map.cmm_CommonMemory = (UBYTE *)COMMON; b->map.cmm_AttributeMemory = (UBYTE *)ATTRIBUTE; b->map.cmm_IOMemory = (UBYTE *)0xA20000;
	b->map.cmm_CommonMemSize = 0x400000; b->map.cmm_AttributeMemSize = b->map.cmm_IOMemSize = 0x20000;
	b->handles.lh_Head = (APTR)&b->handles.lh_Tail; b->handles.lh_TailPred = (APTR)&b->handles.lh_Head;
	b->had.lh_Head = (APTR)&b->had.lh_Tail; b->had.lh_TailPred = (APTR)&b->had.lh_Head;
	WANTED = WANTED & 0x83; PINS = 0; for (i = 0; i < 100; i++) (void)*(volatile UBYTE *)0xBFE001;
	b->there = (PINS & DETECT) != 0;
	if (b->there && (size = memory(b))) {				/* then it is there for good: no resource, and the machine starts anew when it is pulled out */
		Disable(); PINS = 0; b->keep = 2; clear(b, MINE); WANTED = (WANTED & 0x83) | DETECT; Enable();
		AddMemList(size - 0x200, MEMF_PUBLIC | MEMF_FAST, -5, (APTR)(COMMON + 0x200), (STRPTR)r_name);
		goto no;
	}
	b->task.tc_Node.ln_Type = NT_TASK; b->task.tc_Node.ln_Pri = 15; b->task.tc_Node.ln_Name = (char *)r_name; b->task.tc_UserData = b;
	b->task.tc_SPLower = b->stack; b->task.tc_SPUpper = b->stack + 400; b->task.tc_SPReg = b->stack + 400;
	b->task.tc_MemEntry.lh_Head = (APTR)&b->task.tc_MemEntry.lh_Tail; b->task.tc_MemEntry.lh_TailPred = (APTR)&b->task.tc_MemEntry.lh_Head;
	AddTask(&b->task, r_tasks, NULL);
	for (i = 0; i < 2; i++) {
		s = i ? &b->high : &b->low; s->is_Node.ln_Type = NT_INTERRUPT; s->is_Node.ln_Name = (char *)r_name; s->is_Node.ln_Pri = i ? -127 : 127; s->is_Data = b; s->is_Code = r_server;
		AddIntServer(i ? INTB_EXTER : INTB_PORTS, s);
	}
	usual(b);						/* only now: nobody else ends these interrupts */
	return b;
no:	FreeMem((UBYTE *)b - b->lib.lib_NegSize, b->lib.lib_NegSize + b->lib.lib_PosSize);
	return NULL;
}
