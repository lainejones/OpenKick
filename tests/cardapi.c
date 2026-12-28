/* SPDX-License-Identifier: MPL-2.0 */
/* cardapi - card.resource's calls and what they do to Gayle, for tests/cardcmp.py. cardapi [WAIT]: WAIT = seconds in which cards come and go */
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <exec/resident.h>
#include <resources/card.h>
#include <hardware/intbits.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <devices/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Library *CardResource = (APTR)-1; struct Device *TimerBase = (APTR)-1;	/* a value of their own, or libnix opens them */
#include <clib/cardres_protos.h>
#include <inline/cardres.h>
#define G(n) (*(volatile UBYTE *)(0xDA8000 + 0x1000 * (n)))
static char *regs(void) { static char t[4][24]; static int n; n = (n + 1) & 3; sprintf(t[n], "[%02x %02x %02x %02x]", G(0), G(1), G(2), G(3)); return t[n]; }
static volatile ULONG log_[4096]; static volatile UWORD logs;
static ULONG answer, kind; static volatile UBYTE quiet;	/* kind of answer: 0 = answer, 1 = d0. quiet: the handler reads the drive's status, so its interrupt ends */
static ULONG __attribute__((used)) event(register ULONG d0 __asm("d0"), register ULONG *data __asm("a1")) { UWORD i = logs; if (i < 1000) { log_[4 * i] = data[0]; log_[4 * i + 1] = d0; log_[4 * i + 2] = G(0) << 24 | G(1) << 16 | G(2) << 8 | G(3); log_[4 * i + 3] = SysBase->TDNestCnt << 8 | (UBYTE)SysBase->IDNestCnt; logs = i + 1; } if ((data[0] & 3) == 3) { if (quiet || logs > 30) (void)*(volatile UBYTE *)0xA30007; return kind ? d0 : answer; } return d0; }
static void show(const char *t) { UWORD i; printf("%s: %u events", t, logs); for (i = 0; i < logs && i < 40; i++) printf(" (%lx d0 %02lx gayle %08lx nest %04lx)", log_[4 * i], log_[4 * i + 1] & 0xFF, log_[4 * i + 2], log_[4 * i + 3] & 0xFFFF); printf(" %s\n", regs()); logs = 0; }
static struct Interrupt in[8][3]; static ULONG dat[8][3]; static struct CardHandle ch[8];
static void handle(int n, int pri, int flags, int st) { int k; memset(&ch[n], 0, sizeof ch[n]); for (k = 0; k < 3; k++) { memset(&in[n][k], 0, sizeof in[n][k]); dat[n][k] = n * 16 + k + 1 + (k == 2 ? st << 8 : 0); in[n][k].is_Data = &dat[n][k]; in[n][k].is_Code = (void (*)())event; } ch[n].cah_CardNode.ln_Name = "cardapi"; ch[n].cah_CardNode.ln_Pri = pri; ch[n].cah_CardRemoved = &in[n][0]; ch[n].cah_CardInserted = &in[n][1]; ch[n].cah_CardStatus = &in[n][2]; ch[n].cah_CardFlags = flags; }
static const char *who(APTR p) { static char t[4][20]; static int n; int i; for (i = 0; i < 8; i++) if (p == &ch[i]) { n = (n + 1) & 3; sprintf(t[n], "handle %d", i); return t[n]; } if (!p) return "0"; if (p == (APTR)-1) return "-1"; n = (n + 1) & 3; sprintf(t[n], "other"); return t[n]; }
static void servers(int n) { struct Node *s; printf("servers of interrupt %d:", n); for (s = ((struct List *)SysBase->IntVects[n].iv_Data)->lh_Head; s->ln_Succ; s = s->ln_Succ) printf(" '%s' %d", s->ln_Name ? s->ln_Name : "-", s->ln_Pri); puts(""); }
static ULONG sum(const UBYTE *p, ULONG n) { ULONG s = 0; while (n--) s = s * 31 + *p++; return s; }
static ULONG ask(struct CardHandle *h, ULONG code, ULONG size);
#define PEEK(a) (*(volatile UBYTE *)(a))
/* a memory card from the start: is it memory of the system? */
static void memory(void)
{
	struct MemHeader *m; struct CardHandle *o; int i; UBYTE *c = (UBYTE *)0x600000; struct DosList *d;
	for (m = (APTR)SysBase->MemList.lh_Head; m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ) printf("memory %p: type %d pri %d name %s attributes %x %p-%p\n", m, m->mh_Node.ln_Type, m->mh_Node.ln_Pri, m->mh_Node.ln_Name ? m->mh_Node.ln_Name : "-", m->mh_Attributes, m->mh_Lower, m->mh_Upper);
	handle(0, 20, CARDF_IFAVAILABLE, 0); o = CardResource ? OwnCard(&ch[0]) : (APTR)-1;
	if (!o || o == (APTR)-1) { printf("owner %s\n", who(o)); if (!o) ReleaseCard(&ch[0], CARDF_REMOVEHANDLE); }
	else printf("owner '%s' pri %d flags %x functions %d %d %d\n", o->cah_CardNode.ln_Name ? o->cah_CardNode.ln_Name : "-", o->cah_CardNode.ln_Pri, o->cah_CardFlags, !!o->cah_CardRemoved, !!o->cah_CardInserted, !!o->cah_CardStatus);
	printf("gayle %08lx count %ld\n", (ULONG)PEEK(0xDA8000) << 24 | (ULONG)PEEK(0xDA9000) << 16 | (ULONG)PEEK(0xDAA000) << 8 | PEEK(0xDAB000), CardResource ? CardChangeCount() : 0);
	for (i = 0; i < 64; i++) printf("%02x%s", c[i], i % 32 == 31 ? "\n" : ""); for (i = 0x1F0; i < 0x200; i++) printf("%02x", c[i]); puts(""); printf("carddisk.device %d\n", !!FindName(&SysBase->DeviceList, "carddisk.device"));
	d = LockDosList(LDF_DEVICES | LDF_READ); if ((d = FindDosEntry(d, "CC0", LDF_DEVICES))) { struct FileSysStartupMsg *f = BADDR(d->dol_misc.dol_handler.dol_Startup); ULONG *e = BADDR(f->fssm_Environ);
		printf("CC0 task %d stack %ld pri %ld unit %ld flags %lx device %s env", !!d->dol_Task, d->dol_misc.dol_handler.dol_StackSize, d->dol_misc.dol_handler.dol_Priority, f->fssm_Unit, f->fssm_Flags, (char *)BADDR(f->fssm_Device) + 1); for (i = 0; i <= e[0] && i < 20; i++) printf(" %lx", e[i]); puts(""); }
	UnLockDosList(LDF_DEVICES | LDF_READ);
}
static void tuples(struct CardHandle *h)
{
	static UBYTE b[300]; static const UWORD want[] = { 1, 0x15, 0x17, 0x1A, 0x1B, 0x20, 0x21, 0x40, 0x91, 0xFF, 0, 0x101 }; UWORD i, k; ULONG sz, r;
	for (i = 0; i < sizeof want / 2; i++) for (sz = 0; sz <= 40; sz += sz ? 32 : 8) { memset(b, 0xEE, sizeof b); r = CopyTuple(h, b, want[i], sz); printf("CopyTuple %03x size %ld: %ld", want[i], sz, r != 0); for (k = 0; k < 24; k++) printf(" %02x", b[k]); printf(" sum %08lx\n", sum(b, 300)); }
	for (i = 0; i < 6; i++) ask(h, i << 16 | 0x1B, 40); for (i = 0; i < 6; i++) ask(h, (0x8000 | i) << 16 | 0x1B, 40); r = CopyTuple(h, b, 0x80000000 | 1, 8); printf("raw: %ld %02x %02x %02x\n", r, b[0], b[1], b[2]); r = CopyTuple(h, b, 0x80010000 | 1, 8); printf("second raw: %ld %02x %02x %02x\n", r, b[0], b[1], b[2]);
}
static void device(void)
{
	static UBYTE t[16]; struct DeviceTData d; ULONG r, a, b; static const UBYTE x[] = { 0, 0x1A, 0x22, 0x3B, 0x54, 0x6C, 0x7F, 0x80, 0xFF };
	for (a = 0; a < 256; a++) { ULONG s = 0; for (b = 0; b < 256; b++) { memset(t, 0, 16); memset(&d, 0xEE, sizeof d); t[0] = 1; t[1] = 3; t[2] = a; t[3] = b; t[4] = 0xFF; r = DeviceTuple(t, &d); s = s * 31 + r; s = s * 31 + d.dtd_DTsize; s = s * 31 + d.dtd_DTspeed; s = s * 31 + d.dtd_DTtype; s = s * 31 + d.dtd_DTflags; }
		memset(&d, 0xEE, sizeof d); t[3] = 0x0D; r = DeviceTuple(t, &d); printf("DeviceTuple %02lx 0d: %lx size %lx speed %ld type %x flags %x, all %08lx\n", a, r, d.dtd_DTsize, d.dtd_DTspeed, d.dtd_DTtype, d.dtd_DTflags, s); }
	for (a = 0; a < 9; a++) for (b = 0; b < 9; b++) { memset(t, 0, 16); memset(&d, 0xEE, sizeof d); t[0] = 1; t[1] = 5; t[2] = 0x57; t[3] = x[a]; t[4] = x[b]; t[5] = 0x1C; t[6] = 0xFF; r = DeviceTuple(t, &d); printf("DeviceTuple 57 %02x %02x 1c: %lx %lx %ld %x %x\n", x[a], x[b], r, d.dtd_DTsize, d.dtd_DTspeed, d.dtd_DTtype, d.dtd_DTflags); }
	for (a = 0; a < 4; a++) { memset(t, 0, 16); memset(&d, 0xEE, sizeof d); t[0] = a == 3 ? 0x17 : 1; t[1] = a; t[2] = 0x53; t[3] = 0x0D; t[4] = 0xFF; r = DeviceTuple(t, &d); printf("DeviceTuple link %ld: %lx %lx %ld %x %x\n", a, r, d.dtd_DTsize, d.dtd_DTspeed, d.dtd_DTtype, d.dtd_DTflags); }
}
static ULONG ask(struct CardHandle *h, ULONG code, ULONG size)
{ static UBYTE b[300]; ULONG r, k; memset(b, 0xEE, sizeof b); r = CopyTuple(h, b, code, size); printf("  %08lx,%ld: %lx", code, size, r); for (k = 0; k < 10; k++) printf(" %02x", b[k]); printf(" sum %08lx\n", sum(b, 300)); return r; }
/* a memory card with structures of our own in its common memory: chains, links, repeated tuples, a program on the card */
static void cis(void)
{
	static const UWORD rt[] = { 0x4AFC, 0x0060, 0x1000, 0x0060, 0x1100, 0x0128, 0x0900, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 };
	static const struct { const char *t; UBYTE n; UBYTE b[60]; UWORD at2; UBYTE n2; UBYTE b2[40]; } C[] = {
		{ "device, end", 7, { 1, 3, 0x53, 0x0D, 0xFF, 0xFF, 0 } },
		{ "two versions", 20, { 1, 3, 0x53, 0x0D, 0xFF, 0x15, 3, 4, 1, 0xFF, 0x15, 4, 5, 6, 7, 8, 0x15, 1, 9, 0xFF } },
		{ "nulls between", 16, { 1, 3, 0x53, 0x0D, 0xFF, 0, 0, 0, 0x15, 2, 0xAA, 0xBB, 0, 0xFF, 0xFF } },
		{ "does not start with a device", 12, { 0x15, 3, 4, 1, 0xFF, 1, 3, 0x53, 0x0D, 0xFF, 0xFF, 0 } },
		{ "link of ff ends it", 14, { 1, 3, 0x53, 0x0D, 0xFF, 0x15, 0xFF, 4, 1, 0xFF, 0x20, 2, 1, 2 } },
		{ "long link, common", 13, { 1, 3, 0x53, 0x0D, 0xFF, 0x12, 4, 0, 1, 0, 0, 0xFF, 0 }, 0x100, 20, { 0x13, 3, 'C', 'I', 'S', 0x15, 3, 1, 2, 3, 0x20, 4, 1, 2, 3, 4, 0xFF, 0 } },
		{ "long link without target", 13, { 1, 3, 0x53, 0x0D, 0xFF, 0x12, 4, 0, 1, 0, 0, 0xFF, 0 }, 0x100, 20, { 0x15, 3, 1, 2, 3, 0x20, 4, 1, 2, 3, 4, 0xFF, 0 } },
		{ "target behind at once", 20, { 1, 3, 0x53, 0x0D, 0xFF, 0xFF, 0x13, 3, 'C', 'I', 'S', 0x15, 2, 7, 7, 0xFF } },
		{ "no link, target behind", 20, { 1, 3, 0x53, 0x0D, 0xFF, 0x14, 0, 0xFF, 0x13, 3, 'C', 'I', 'S', 0x15, 2, 7, 7, 0xFF } },
		{ "long link, attribute", 13, { 1, 3, 0x53, 0x0D, 0xFF, 0x11, 4, 0, 1, 0, 0, 0xFF, 0 }, 0x100, 20, { 0x13, 3, 'C', 'I', 'S', 0x15, 3, 1, 2, 3, 0xFF, 0 } },
		{ "amiga program at 1000", 16, { 1, 3, 0x53, 0x0D, 0xFF, 0x91, 6, 0, 0x10, 0, 0, 0, 0, 0xFF, 0xFF } },
		{ "the same, big endian", 16, { 1, 3, 0x53, 0x0D, 0xFF, 0x91, 6, 0, 0, 0x10, 0, 0, 0, 0xFF, 0xFF } },
		{ "program, autorun", 16, { 1, 3, 0x53, 0x0D, 0xFF, 0x91, 6, 0, 0x10, 0, 0, 1, 0, 0xFF, 0xFF } },
		{ "program, no tag there", 16, { 1, 3, 0x53, 0x0D, 0xFF, 0x91, 6, 0, 0x20, 0, 0, 0, 0, 0xFF, 0xFF } },
		{ "program, not in its place", 16, { 1, 3, 0x53, 0x0D, 0xFF, 0x91, 6, 0, 0x30, 0, 0, 0, 0, 0xFF, 0xFF } },
		{ "program, short tuple", 14, { 1, 3, 0x53, 0x0D, 0xFF, 0x91, 4, 0, 0x10, 0, 0, 0xFF, 0xFF } },
		{ "a link target twice", 24, { 0x13, 3, 'C', 'I', 'S', 0x15, 1, 9, 0xFF, 0 } },
		{ "a bad link target", 24, { 0x15, 1, 1, 0x13, 3, 'C', 'I', 'X', 0x15, 1, 9, 0xFF, 0 } },
		{ "long link, then no link", 24, { 0x12, 4, 0, 1, 0, 0, 0x14, 0, 0xFF, 0 }, 0x100, 20, { 0x13, 3, 'C', 'I', 'S', 0x15, 3, 1, 2, 3, 0xFF, 0 } },
		{ "long link, more behind it", 24, { 0x12, 4, 0, 1, 0, 0, 0x15, 1, 0x77, 0xFF, 0 }, 0x100, 20, { 0x13, 3, 'C', 'I', 'S', 0x15, 3, 1, 2, 3, 0xFF, 0 } },
		{ "program, alone", 10, { 0x91, 6, 0, 0x10, 0, 0, 0, 0, 0xFF, 0xFF } },
	};
	static const ULONG hi[] = { 0, 1, 2, 3, 0x7FFF, 0x8000, 0x8001, 0x8002, 0x8003, 0x4000, 0xC000, 0xFFFF, 0x100, 0x200 }; UBYTE *m = (UBYTE *)0x600000; UWORD i, k; struct Resident *x;
	handle(0, 20, 0, 0); printf("OwnCard %s", who(OwnCard(&ch[0]))); for (i = 0; i < 300 && !BeginCardAccess(&ch[0]); i++) Delay(1); Delay(50);	/* the card comes in at any moment */ printf(" status %02x begin %x\n", ReadCardStatus(), BeginCardAccess(&ch[0]));
	printf("attribute memory %02x %02x %02x %02x\n", ((UBYTE *)0xA00000)[0], ((UBYTE *)0xA00000)[1], ((UBYTE *)0xA00000)[2], ((UBYTE *)0xA00000)[4]);
	for (i = 0; i < 0x4000; i++) m[i] = 0; puts("empty"); ask(&ch[0], 1, 8); ask(&ch[0], 0, 8); ask(&ch[0], 0xFF, 8);
	for (i = 0; i < sizeof C / sizeof *C; i++) {
		for (k = 0; k < 0x200; k++) m[k] = 0; for (k = 0; k < C[i].n; k++) m[k + (i ? 5 : 0)] = C[i].b[k]; if (i) { static const UBYTE t[] = { 0x13, 3, 'C', 'I', 'S' }; for (k = 0; k < 5; k++) m[k] = t[k]; }	/* the link target: the card's own chain goes on here */
		 for (k = 0; k < C[i].n2; k++) m[C[i].at2 + k] = C[i].b2[k];
		for (k = 0; k < 13; k++) ((UWORD *)(m + 0x1000))[k] = rt[k], ((UWORD *)(m + 0x3000))[k] = rt[k];
		puts(C[i].t); ask(&ch[0], 1, 8); ask(&ch[0], 0x15, 8); ask(&ch[0], 0x20, 8); ask(&ch[0], 0x13, 8); ask(&ch[0], 0x91, 20); ask(&ch[0], 0x10015, 8); ask(&ch[0], 0x10020, 8); ask(&ch[0], 0x10001, 8); ask(&ch[0], 0x100FF, 8); x = IfAmigaXIP(&ch[0]); printf("  IfAmigaXIP %lx\n", (ULONG)x);
		if (i == 1 || i == 2) for (k = 0; k < sizeof hi / 4; k++) ask(&ch[0], hi[k] << 16 | (i == 2 ? 0 : 0x15), 8);
	}
	for (i = 0; i < 0x4000; i++) m[i] = 0;
	ReleaseCard(&ch[0], CARDF_REMOVEHANDLE);
}
/* when do Gayle's registers and the resource's count change? With a handle for the card, which it gives back when the card has gone */
static void watch(void)
{
	static struct { ULONG t, g, c; UWORD l; } w[300]; static struct timerequest tr; struct EClockVal a, b; ULONG e, g, c, n = 0, last = 1, lc = 0, t, back = 0; UWORD ll = 0; struct Node *x; UWORD i;
	OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)&tr, 0); TimerBase = tr.tr_node.io_Device;
	Disable(); for (i = 0; i < 2; i++) for (x = (i ? &SysBase->TaskWait : &SysBase->TaskReady)->lh_Head; x->ln_Succ; x = x->ln_Succ) { w[n].t = (ULONG)x->ln_Name; w[n].g = x->ln_Pri; n++; } Enable(); printf("tasks:"); for (i = 0; i < n; i++) printf(" '%s' %ld", w[i].t ? (char *)w[i].t : "-", w[i].g); puts(""); n = 0;
	handle(0, 0, 0, 0); printf("OwnCard %s\n", who(OwnCard(&ch[0]))); e = ReadEClock(&a);
	do { ReadEClock(&b); t = (b.ev_lo - a.ev_lo) / (e / 1000); g = G(0) << 24 | G(1) << 16 | G(2) << 8 | G(3); c = CardChangeCount(); if (g != last || c != lc || logs != ll) { if (n < 300) { w[n].t = t; w[n].g = g; w[n].c = c; w[n].l = logs; n++; } last = g; lc = c; ll = logs; }
		if (logs & 1 && !(back & 1)) ; if (ll && log_[4 * (ll - 1)] == 1 && back != ll) { ULONG u = t; if (!w[299].t) w[299].t = u; if (u - w[299].t > 300) { ReleaseCard(&ch[0], 0); back = ll; w[299].t = 0; } } } while (t < 12000);
	for (i = 0; i < n && i < 299; i++) printf("%5lu ms %08lx count %lu events %u\n", w[i].t, w[i].g, w[i].c, w[i].l); ReleaseCard(&ch[0], CARDF_REMOVEHANDLE);
}
int main(int argc, char **argv)
{
	static UBYTE tb[300];
	struct CardMemoryMap *m; struct Library *L; ULONG i, r, last, n = 0; struct CardHandle *h; ULONG secs = argc > 1 ? atoi(argv[1]) : 0;
	if (secs == 3) { char *c = AllocMem(8208, MEMF_CHIP | MEMF_CLEAR); strcpy(c, "CARD"); strcat(c, "LOG:"); setvbuf(stdout, c + 8, _IOFBF, 8192); } else setvbuf(stdout, 0, _IOLBF, 1024);
	if (!(L = CardResource = OpenResource("card.resource"))) { puts("no card.resource"); if (secs == 3) { memory(); puts("done"); for (;;) Delay(500); } return 0; }
	printf("start %s\n", regs()); servers(INTB_PORTS); servers(INTB_EXTER);
	printf("node type %d pri %d name %s version %d.%d id %s flags %x neg %u pos %u open %u\n", L->lib_Node.ln_Type, L->lib_Node.ln_Pri, L->lib_Node.ln_Name, L->lib_Version, L->lib_Revision, L->lib_IdString ? (char *)L->lib_IdString : "-", L->lib_Flags, L->lib_NegSize, L->lib_PosSize, L->lib_OpenCnt);
	printf("CardInterface %ld count %ld status %02x\n", CardInterface(), CardChangeCount(), ReadCardStatus());
	m = GetCardMap(); printf("map %lx %lx %lx sizes %lx %lx %lx\n", (ULONG)m->cmm_CommonMemory, (ULONG)m->cmm_AttributeMemory, (ULONG)m->cmm_IOMemory, m->cmm_CommonMemSize, m->cmm_AttributeMemSize, m->cmm_IOMemSize);
	if (secs == 1) { watch(); return 0; }
	if (secs == 2) { cis(); return 0; }
	if (secs == 3) { memory(); puts("done"); for (;;) Delay(500); }	/* the answers stay in chip memory, where tests/cardmem.py finds them */
	if (secs) {
		handle(0, 0, CARDF_POSTSTATUS, 0); handle(1, -5, 0, 1); handle(2, 0, CARDF_DELAYOWNERSHIP, 0); printf("OwnCard %s", who(OwnCard(&ch[0]))); printf(" %s", who(OwnCard(&ch[1]))); printf(" %s\n", who(OwnCard(&ch[2])));
		for (i = 0; i < secs * 10; i++) { Delay(5); if (logs) { Delay(10); printf("at %ld ", i / 10); show("wait"); printf("  count %ld status %02x begin %d %d %d\n", CardChangeCount(), ReadCardStatus(), BeginCardAccess(&ch[0]), BeginCardAccess(&ch[1]), BeginCardAccess(&ch[2]));
				if (!(ReadCardStatus() & CARD_STATUSF_CCDET)) { if (n == 2) { printf("not given back\n"); n++; continue; } for (r = 0; r < 3; r++) { ReleaseCard(&ch[r], 0); printf("  given back %ld %s\n", r, regs()); } n++; }
				else if (n & 1) { ReleaseCard(&ch[0], 0); printf("  given back though it is there %s\n", regs()); Delay(5); show("  next"); } } }
		for (i = 0; i < 3; i++) { ReleaseCard(&ch[i], CARDF_REMOVEHANDLE); show("release"); }
		return 0;
	}
	device();
	/* who gets the card */
	handle(0, 0, 0, 0); h = OwnCard(&ch[0]); printf("own 0: %s flags %x type %d\n", who(h), ch[0].cah_CardFlags, ch[0].cah_CardNode.ln_Type); show("own 0");
	r = BeginCardAccess(&ch[0]); printf("begin %lx %s\n", r, regs()); r = EndCardAccess(&ch[0]); printf("end %lx %s\n", r, regs());
	handle(1, 10, 0, 0); printf("own 1: %s\n", who(OwnCard(&ch[1]))); show("own 1");
	handle(2, 0, CARDF_IFAVAILABLE, 0); printf("own 2 if available: %s\n", who(OwnCard(&ch[2]))); show("own 2");
	handle(3, 5, CARDF_DELAYOWNERSHIP, 0); printf("own 3 delayed: %s\n", who(OwnCard(&ch[3]))); show("own 3");
	printf("not the owner: begin %x end %x misc %x speed %ld volt %ld reset %x resetremove %x\n", BeginCardAccess(&ch[1]), EndCardAccess(&ch[1]), CardMiscControl(&ch[1], 0xA), CardAccessSpeed(&ch[1], 100), CardProgramVoltage(&ch[1], 1), CardResetCard(&ch[1]), CardResetRemove(&ch[1], 1)); printf("%s\n", regs());
	r = CardForceChange(); Delay(5); printf("force %lx count %ld\n", r, CardChangeCount()); show("force"); Delay(25); show("later");
	for (i = 0; i < 4; i++) { printf("%ld begin %x flags %x pri %d\n", i, BeginCardAccess(&ch[i]), ch[i].cah_CardFlags, ch[i].cah_CardNode.ln_Pri); }
	for (i = 0; i < 4; i++) { if (i == 2) continue; ReleaseCard(&ch[i], 0); Delay(10); printf("released %ld ", i); show(""); }
	for (i = 0; i < 4; i++) { if (i == 2) continue; ReleaseCard(&ch[i], CARDF_REMOVEHANDLE); Delay(10); printf("removed %ld ", i); show(""); }
	/* what the owner can do */
	handle(4, 20, CARDF_POSTSTATUS, 0); h = OwnCard(&ch[4]); printf("own 4: %s\n", who(h)); show("own 4");
	if (!h) {
		for (last = -1, i = 0; i <= 2000; i++) { r = CardAccessSpeed(&ch[4], i); if (r != last || (i % 500) == 0) printf("speed %ld -> %ld %s\n", i, r, regs()); last = r; }
		CardAccessSpeed(&ch[4], 250);
		for (i = 0; i < 6; i++) { LONG v = CardProgramVoltage(&ch[4], i); printf("voltage %ld -> %ld %s\n", i, v, regs()); } CardProgramVoltage(&ch[4], 0);
		for (i = 0; i < 256; i++) { UBYTE v = CardMiscControl(&ch[4], i); printf("misc %02lx -> %02x %s status %02x\n", i, v, regs(), ReadCardStatus()); }
		CardMiscControl(&ch[4], 0); CardMiscControl(&ch[4], 0xA4); CardMiscControl(&ch[4], 0x10); printf("misc back %s\n", regs()); show("misc");
		for (i = 0; i < 3; i++) printf("begin %x end %x %s\n", BeginCardAccess(&ch[4]), EndCardAccess(&ch[4]), regs());
		printf("resetremove 1: %x", CardResetRemove(&ch[4], 1)); printf(" %s again %x", regs(), CardResetRemove(&ch[4], 1)); printf(" 0: %x", CardResetRemove(&ch[4], 0)); printf(" %s\n", regs());
		tuples(&ch[4]); printf("tuples %s\n", regs());
		if (argc < 2 && ReadCardStatus() & 8 && CopyTuple(&ch[4], tb, 0x1B, 8)) {	/* a CompactFlash card: its interrupts */
			volatile UBYTE *ev = (UBYTE *)0xA20000, *od = (UBYTE *)0xA30000; UWORD way;
			for (way = 0; way < 6; way++) { if (way >> 1 == 1) continue;		/* answer 0: not dealt with, it comes again for ever, with 3.1 too */
				quiet = way & 1; kind = way >> 1 == 0; answer = way >> 1 == 1 ? 0 : 0x04; ch[4].cah_CardFlags = way & 1 ? CARDF_POSTSTATUS : 0;
				printf("way %d misc %02x", way, CardMiscControl(&ch[4], 0x84)); *(volatile UBYTE *)0xA00200 = 0x41; Delay(5); ev[6] = 0xE0; printf(" status %02x %s", od[7], regs()); od[7] = 0xEC; Delay(10); printf(" drive %02x\n", od[7]); show("identify"); for (i = 0; i < 256; i++) (void)*(volatile UWORD *)0xA20000; Delay(5); printf("drive %02x ", od[7]); show("after");
			}
			quiet = 1; *(volatile UBYTE *)0xA00200 = 0x80; Delay(5); *(volatile UBYTE *)0xA00200 = 0; Delay(5); show("card reset"); ch[4].cah_CardFlags = CARDF_POSTSTATUS;
		}
		printf("xip %lx\n", (ULONG)IfAmigaXIP(&ch[4])); 
		CardAccessSpeed(&ch[4], 100); CardMiscControl(&ch[4], 0xA); CardProgramVoltage(&ch[4], 1); printf("before the reset %s", regs()); r = CardResetCard(&ch[4]); printf(" %lx %s\n", r, regs()); Delay(10); show("reset"); printf("status %02x\n", ReadCardStatus());
		CardAccessSpeed(&ch[4], 100); CardMiscControl(&ch[4], 0xA); CardMiscControl(&ch[4], 0x90); CardProgramVoltage(&ch[4], 1); printf("before the release %s", regs());
	}
	ReleaseCard(&ch[4], CARDF_REMOVEHANDLE); printf(" released %s\n", regs()); show("release 4");
	handle(5, 0, CARDF_RESETREMOVE, 0); h = OwnCard(&ch[5]); printf("own 5: %s %s\n", who(h), regs()); show("own 5"); ReleaseCard(&ch[5], CARDF_REMOVEHANDLE); printf("%s\n", regs());
	handle(6, 0, CARDF_IFAVAILABLE | CARDF_DELAYOWNERSHIP, 0); printf("own 6: %s\n", who(OwnCard(&ch[6]))); show("own 6"); ReleaseCard(&ch[6], CARDF_REMOVEHANDLE);
	handle(7, 0, 0xF0, 0); printf("own 7: %s\n", who(OwnCard(&ch[7]))); show("own 7"); ReleaseCard(&ch[7], CARDF_REMOVEHANDLE);
	printf("end count %ld %s\n", CardChangeCount(), regs());
	return 0;
}
