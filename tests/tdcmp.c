/* SPDX-License-Identifier: MPL-2.0 */
/* tdcmp GROUP... - asks trackdisk.device everything and prints the answers, without addresses, so that two ROMs can be compared (tests/tdtest.py runs it).
 * The disk in DF1: is a pattern (tests/tdtest.py), nothing on it is needed; it is written to. Groups: node open cmd read write raw rawout label multi stop change time */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <devices/trackdisk.h>
#include <devices/timer.h>
#include <dos/dosextens.h>
#include <hardware/cia.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
static void say(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
#define printf say
#define prb (*(volatile UBYTE *)0xbfd100)
#define pra (*(volatile UBYTE *)0xbfe001)
struct Device *TimerBase; static struct timerequest tr; static struct MsgPort *port; static struct IOExtTD *io, *io2; static int unit = 1; static UBYTE *chip, *chip2, *fast; static ULONG efreq;
static const char *names[] = { "INVALID", "RESET", "READ", "WRITE", "UPDATE", "CLEAR", "STOP", "START", "FLUSH", "MOTOR", "SEEK", "FORMAT", "REMOVE", "CHANGENUM", "CHANGESTATE", "PROTSTATUS", "RAWREAD", "RAWWRITE", "GETDRIVETYPE", "GETNUMTRACKS", "ADDCHANGEINT", "REMCHANGEINT", "GETGEOMETRY", "EJECT" };
static const char *cname(UWORD c) { static char b[30]; sprintf(b, "%s%s", c & TDF_EXTCOM ? "ETD_" : "", (c & 0x7fff) < 24 ? names[c & 0x7fff] : "?"); if ((c & 0x7fff) >= 24) sprintf(b + strlen(b), "%d", c & 0x7fff); return b; }
static ULONG now(void) { struct EClockVal v; efreq = ReadEClock(&v); return v.ev_lo; }
static ULONG ms(ULONG t) { return (now() - t) / (efreq / 1000); }
static struct IOExtTD *req(void) { return (APTR)CreateIORequest(port, sizeof(struct IOExtTD)); }
static int opened(struct IOExtTD *i, int u, ULONG fl) { return OpenDevice("trackdisk.device", u, (APTR)i, fl); }
static void fill(struct IOExtTD *i, UWORD c, APTR d, ULONG len, ULONG off) { i->iotd_Req.io_Command = c; i->iotd_Req.io_Data = d; i->iotd_Req.io_Length = len; i->iotd_Req.io_Offset = off; i->iotd_Req.io_Actual = 0xdeadbee0; i->iotd_Req.io_Error = 77; i->iotd_Req.io_Flags = 0; i->iotd_Count = 0xffffffff; i->iotd_SecLabel = 0; }
static void begin(struct IOExtTD *i) { register APTR a1 __asm("a1") = i; register APTR a6 __asm("a6") = i->iotd_Req.io_Device; __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory"); }
static LONG stopio(struct IOExtTD *i) { register LONG d0 __asm("d0"); register APTR a1 __asm("a1") = i; register APTR a6 __asm("a6") = i->iotd_Req.io_Device; __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0; }
/* waits, at most so many ticks */
static int wait(struct IOExtTD *i, int ticks) { while (ticks-- > 0) { if (CheckIO((APTR)i)) { WaitIO((APTR)i); return 1; } Delay(1); } return 0; }
static const char *num(LONG v) { static char b[4][16]; static int n; n = (n + 1) & 3; if (v == (LONG)0xdeadbee0) return "kept"; sprintf(b[n], "%ld", v); return b[n]; }
static int run(UWORD c, APTR d, ULONG len, ULONG off, UBYTE fl)
{
    int ok = 1; fill(io, c, d, len, off); io->iotd_Req.io_Flags = fl; SetSignal(0, 1L << port->mp_SigBit); begin(io);
    if (fl & IOF_QUICK && io->iotd_Req.io_Flags & IOF_QUICK) printf(" at once"); else ok = wait(io, 500);
    if (!ok) { LONG r; printf(" NO ANSWER"); r = stopio(io); printf(" abort %ld", r); if (!wait(io, 200)) { printf(" still none\n"); Forbid(); Remove((struct Node *)io); Permit(); io = req(); opened(io, unit, 1); return 0; } }
    printf(" error %d actual %s flags %02x", io->iotd_Req.io_Error, num(io->iotd_Req.io_Actual), io->iotd_Req.io_Flags); return ok;
}
static void one(UWORD c, APTR d, ULONG len, ULONG off, UBYTE fl) { printf(" %s len %ld off %ld:", cname(c), (long)len, (long)off); run(c, d, len, off, fl); printf("\n"); }
/* what is right on the pattern disk: long k of the disk is k * 0x10204081 ^ k >> 3 */
static ULONG want(ULONG k) { return k * 0x10204081UL ^ k >> 3; }
static int right(const UBYTE *p, ULONG len, ULONG off) { ULONG i; for (i = 0; i < len; i++) { ULONG w = want((off + i) >> 2); if (p[i] != (UBYTE)(w >> (24 - 8 * ((off + i) & 3)))) return 0; } return 1; }
static void pat(UBYTE *p, ULONG len, ULONG off) { ULONG i; for (i = 0; i < len; i++) p[i] = want((off + i) >> 2) >> (24 - 8 * ((off + i) & 3)); }
static void motor(int on) { fill(io, TD_MOTOR, 0, on, 0); DoIO((APTR)io); }
static void quiet(UWORD c) { fill(io, c, 0, 0, 0); DoIO((APTR)io); }
static int count(void) { fill(io, TD_CHANGENUM, 0, 0, 0); DoIO((APTR)io); return io->iotd_Req.io_Actual; }
#define PUB(i) ((struct TDU_PublicUnit *)(i)->iotd_Req.io_Unit)

static void pub(struct TDU_PublicUnit *u) { printf(" unit flags %02x open %d comp %d %d %d step %ld settle %ld retry %d pub %02x track %d calibrate %ld counter %ld postwrite %ld side %ld\n", u->tdu_Unit.unit_flags, u->tdu_Unit.unit_OpenCnt, u->tdu_Comp01Track, u->tdu_Comp10Track, u->tdu_Comp11Track, u->tdu_StepDelay, u->tdu_SettleDelay, u->tdu_RetryCnt, u->tdu_PubFlags, u->tdu_CurrTrk, u->tdu_CalibrateDelay, u->tdu_Counter, u->tdu_PostWriteDelay, u->tdu_SideSelectDelay); }
static void tasks(void)
{
    int j, n = 0; struct { char nm[40]; int pri, st, stack; ULONG wait, alloc; } t[8]; struct Node *x; Disable();
    for (j = 0; j < 2; j++) for (x = (j ? &SysBase->TaskReady : &SysBase->TaskWait)->lh_Head; x->ln_Succ; x = x->ln_Succ) if (x->ln_Name && strstr(x->ln_Name, "disk") && n < 8) { struct Task *k = (APTR)x; strncpy(t[n].nm, x->ln_Name, 39); t[n].nm[39] = 0; t[n].pri = x->ln_Pri; t[n].st = x->ln_Type; t[n].stack = (char *)k->tc_SPUpper - (char *)k->tc_SPLower; t[n].wait = k->tc_SigWait; t[n++].alloc = k->tc_SigAlloc; }
    Enable(); for (j = 0; j < n; j++) printf(" task \"%s\" pri %d type %d stack %d wait %08lx alloc %08lx\n", t[j].nm, t[j].pri, t[j].st, t[j].stack, t[j].wait, t[j].alloc);
}
static void node(void)
{
    struct Resident *t = FindResident("trackdisk.device"); struct Device *d = io->iotd_Req.io_Device; struct Library *l = (APTR)d; int i; struct TDU_PublicUnit *u = PUB(io); struct Unit *n = (APTR)u;
    printf(" tag flags %02x version %d type %d pri %d id %s", t->rt_Flags, t->rt_Version, t->rt_Type, t->rt_Pri, t->rt_IdString);
    printf(" type %d pri %d flags %02x neg %d pos %d version %d.%d id %s open %d\n", l->lib_Node.ln_Type, l->lib_Node.ln_Pri, l->lib_Flags, l->lib_NegSize, l->lib_PosSize, l->lib_Version, l->lib_Revision, l->lib_IdString ? (char *)l->lib_IdString : "none\n", l->lib_OpenCnt);
    for (i = 34; i < l->lib_PosSize; i += 4) { ULONG v = *(ULONG *)((char *)l + i); printf(" %s", !v ? "0" : v < 0x10000 ? "small" : v == (ULONG)SysBase ? "exec" : v == (ULONG)n ? "unit1" : v >= 0xf80000 && v < 0x1000000 ? "ROM" : TypeOfMem((APTR)v) ? "RAM" : "other"); } printf("\n");
    printf(" port type %d pri %d name %s flags %d sig %d task %s empty %d pad %d\n", n->unit_MsgPort.mp_Node.ln_Type, n->unit_MsgPort.mp_Node.ln_Pri, n->unit_MsgPort.mp_Node.ln_Name ? n->unit_MsgPort.mp_Node.ln_Name : "none", n->unit_MsgPort.mp_Flags, n->unit_MsgPort.mp_SigBit, n->unit_MsgPort.mp_SigTask ? ((struct Node *)n->unit_MsgPort.mp_SigTask)->ln_Name : "none", !n->unit_MsgPort.mp_MsgList.lh_Head->ln_Succ, n->unit_pad);
    pub(u); tasks();
    { struct Node *x; for (x = SysBase->ResourceList.lh_Head; x->ln_Succ; x = x->ln_Succ) if (!strcmp(x->ln_Name, "disk.resource")) { UBYTE *r = (UBYTE *)x; printf(" disk.resource drives taken %02x\n", r[38]); } }
}
static void opens(void)
{
    static const ULONG fl[] = { 0, 1, 2, 0xffffffff }; int u, f; LONG m0, m1, m2; struct IOExtTD *q = req();
    for (u = -1; u < 6; u++) for (f = 0; f < 4; f++) {
        BYTE r; q->iotd_Req.io_Error = 77; q->iotd_Req.io_Unit = (APTR)1; q->iotd_Req.io_Device = (APTR)1; r = OpenDevice("trackdisk.device", u, (APTR)q, fl[f]);
        printf(" unit %d flags %lx: %d error %d device %s unit %s", u, fl[f], r, q->iotd_Req.io_Error, !q->iotd_Req.io_Device ? "0" : q->iotd_Req.io_Device == (APTR)-1 ? "-1" : q->iotd_Req.io_Device == (APTR)1 ? "kept" : "there", !q->iotd_Req.io_Unit ? "0" : q->iotd_Req.io_Unit == (APTR)-1 ? "-1" : q->iotd_Req.io_Unit == (APTR)1 ? "kept" : "there");
        printf(" type %d", q->iotd_Req.io_Message.mn_Node.ln_Type); if (!r) { printf(" opencnt %d", q->iotd_Req.io_Unit->unit_OpenCnt); CloseDevice((APTR)q); printf(" closed: device %s unit %s", q->iotd_Req.io_Device == (APTR)-1 ? "-1" : q->iotd_Req.io_Device ? "there" : "0", q->iotd_Req.io_Unit == (APTR)-1 ? "-1" : q->iotd_Req.io_Unit ? "there" : "0"); } printf("\n");
    }
    for (f = 0; f < 4; f++) { m0 = AvailMem(MEMF_CHIP); m1 = AvailMem(MEMF_ANY); m2 = opened(q, f, 1); if (!m2) { CloseDevice((APTR)q); Delay(5); printf(" unit %d opened and closed: %ld chip, %ld all\n", f, m0 - (LONG)AvailMem(MEMF_CHIP), m1 - (LONG)AvailMem(MEMF_ANY)); } }
    q->iotd_Req.io_Message.mn_Length = 48; printf(" length 48: %d", OpenDevice("trackdisk.device", unit, (APTR)q, 0)); printf("\n"); tasks();
}
static void cmds(void)
{
    static struct DriveGeometry g; int c, k;
    for (k = 0; k < 2; k++) for (c = 0; c < 28; c++) { UWORD x = c | (k ? TDF_EXTCOM : 0); if (c == CMD_STOP || c == TD_REMOVE || c == TD_ADDCHANGEINT || c == TD_REMCHANGEINT || c == TD_RAWWRITE || c == TD_FORMAT || c == CMD_WRITE) continue; memset(&g, 0xaa, sizeof(g)); printf(" %s:", cname(x)); run(x, c == TD_GETGEOMETRY ? (APTR)&g : (APTR)chip, c == TD_GETGEOMETRY ? sizeof(g) : c == TD_MOTOR ? 0 : 512, 0, IOF_QUICK); printf("\n"); if (c == TD_GETGEOMETRY) printf("  %ld %ld %ld %ld %ld %ld %ld %d %d %d\n", g.dg_SectorSize, g.dg_TotalSectors, g.dg_Cylinders, g.dg_CylSectors, g.dg_Heads, g.dg_TrackSectors, g.dg_BufMemType, g.dg_DeviceType, g.dg_Flags, g.dg_Reserved); }
    for (c = 100; c < 65000; c += 7777) one(c, chip, 512, 0, 0);
    printf("== motor\n"); one(TD_MOTOR, 0, 1, 0, 0); one(TD_MOTOR, 0, 1, 0, 0); one(TD_MOTOR, 0, 0, 0, 0); one(TD_MOTOR, 0, 0, 0, 0); one(TD_MOTOR, 0, 5, 0, 0); one(TD_MOTOR, 0, 0x10000, 0, 0); one(TD_MOTOR, 0, 0, 0, 0); one(CMD_READ, chip, 512, 0, 0); one(TD_MOTOR, 0, 0, 0, 0);
    printf("== geometry lengths\n"); for (c = 0; c < 40; c += 4) { int i; memset(&g, 0xaa, sizeof(g)); printf(" %d:", c); run(TD_GETGEOMETRY, &g, c, 0, 0); for (i = 0; i < 8 && ((ULONG *)&g)[i] != 0xaaaaaaaa; i++) ; printf(" longs %d\n", i); }
    printf("== seek\n"); { static const LONG o[] = { 0, 512, 5632, 11264, 100 * 5632, 100 * 5632 + 1, 159 * 5632, 901119, 901120, 166 * 5632, -1 }; for (c = 0; c < 11; c++) { printf(" to %ld:", o[c]); run(TD_SEEK, 0, 0, o[c], 0); printf(" track %d\n", PUB(io)->tdu_CurrTrk); } }
}
static void reads(void)
{
    static const struct { LONG len, off; int where; } t[] = { { 512, 0, 0 }, { 512, 512, 0 }, { 512, 5632, 0 }, { 1024, 5120, 0 }, { 5632, 5632, 0 }, { 11264, 0, 0 }, { 11264, 2560, 0 }, { 512, 900608, 0 }, { 1024, 900608, 0 }, { 512, 901120, 0 }, { 512, 901632, 0 }, { 512, -512, 0 }, { 0, 0, 0 }, { 0, 901120, 0 }, { 0, 1, 0 }, { 1, 0, 0 }, { 511, 0, 0 }, { 513, 0, 0 }, { 700, 1024, 0 }, { 512, 1, 0 }, { 512, 256, 0 }, { 512, 700, 0 }, { -512, 0, 0 }, { 512, 0, 1 }, { 512, 1024, 2 }, { 5632, 5632 * 7, 2 }, { 11264, 5632 * 9, 1 }, { 512, 1024, 3 }, { 5632, 5632 * 20, 3 }, { 11264 * 3, 5632 * 33 + 512, 2 }, { 1024, 5632 * 2 - 512, 3 }, { 5632, 5632 * 4, 4 }, { 5632, 5632 * 5, 5 } };
    int i; for (i = 0; i < sizeof(t) / sizeof(*t); i++) {
        UBYTE *b = t[i].where == 0 ? chip : t[i].where == 1 ? fast : t[i].where == 2 ? chip + 1 : t[i].where == 3 ? fast + 1 : t[i].where == 4 ? chip + 2 : fast + 2; LONG n = t[i].len > 0 ? t[i].len : 0, k; memset(chip, 0xaa, 40000); memset(fast, 0xaa, 40000);
        printf(" len %ld off %ld buffer %d:", t[i].len, t[i].off, t[i].where); run(CMD_READ, b, t[i].len, t[i].off, 0); for (k = n + 600; k && b[k - 1] == 0xaa; k--) ; printf(" data %s", right(b, n, t[i].off) ? "right" : "other"); printf(" up to %s\n", k == n ? "length" : k < n && k > n - 9 ? "length" : k ? "elsewhere" : "nothing"); 
        if (k > n || (k < n - 8)) printf("  last %ld\n", k);
    }
    motor(0);
}
static void track(void) { fill(io, CMD_CLEAR, 0, 0, 0); DoIO((APTR)io); }
static void writes(void)
{
    LONG c0 = count(), k; pat(chip, 40000, 0x1000); 
    printf("== write is kept\n"); one(CMD_WRITE, chip, 512, 0, 0); printf(" counter %ld\n", (long)count() - c0); one(CMD_READ, chip2, 512, 0, 0); printf(" same %d\n", !memcmp(chip, chip2, 512)); track(); one(CMD_READ, chip2, 512, 0, 0); printf(" after clear: old %d new %d\n", right(chip2, 512, 0), !memcmp(chip, chip2, 512));
    printf("== update\n"); one(CMD_WRITE, chip, 512, 0, 0); one(CMD_UPDATE, 0, 0, 0, 0); track(); one(CMD_READ, chip2, 5632, 0, 0); printf(" new %d rest old %d\n", !memcmp(chip, chip2, 512), right(chip2 + 512, 5120, 512));
    printf("== other track\n"); one(CMD_WRITE, chip + 512, 1024, 5632, 0); one(CMD_READ, chip2, 512, 5632 * 3, 0); track(); one(CMD_READ, chip2, 5632, 5632, 0); printf(" new %d rest old %d\n", !memcmp(chip + 512, chip2, 1024), right(chip2 + 1024, 4608, 5632 + 1024));
    printf("== whole track, no read before\n"); track(); one(CMD_WRITE, fast, 5632, 5632 * 50, 0); motor(0); track(); one(CMD_READ, chip2, 5632, 5632 * 50, 0); printf(" new %d\n", !memcmp(fast, chip2, 5632));
    printf("== across tracks\n"); pat(fast, 40000, 0x54321); one(CMD_WRITE, fast + 1, 20480, 5632 * 60 + 1024, 0); one(CMD_UPDATE, 0, 0, 0, 0); track(); one(CMD_READ, chip2, 5632 * 5, 5632 * 60, 0); printf(" new %d before old %d after old %d\n", !memcmp(fast + 1, chip2 + 1024, 20480), right(chip2, 1024, 5632 * 60), right(chip2 + 21504, 5632 * 5 - 21504, 5632 * 60 + 21504));
    printf("== format\n"); pat(chip, 40000, 0x7654); one(TD_FORMAT, chip, 5632, 5632 * 70, 0); track(); one(CMD_READ, chip2, 5632, 5632 * 70, 0); printf(" new %d\n", !memcmp(chip, chip2, 5632)); one(TD_FORMAT, chip, 11264, 5632 * 72, 0); track(); one(CMD_READ, chip2, 11264, 5632 * 72, 0); printf(" new %d\n", !memcmp(chip, chip2, 11264));
    one(TD_FORMAT, chip, 512, 5632 * 74, 0); one(TD_FORMAT, chip, 5632, 5632 * 74 + 512, 0); one(TD_FORMAT, chip, 6000, 5632 * 74, 0); one(TD_FORMAT, chip, 0, 5632 * 74, 0); one(TD_FORMAT, chip, 5632, 901120, 0); track(); one(CMD_READ, chip2, 11264, 5632 * 74, 0); printf(" old %d %d new %d\n", right(chip2, 5632, 5632 * 74), right(chip2 + 5632, 5632, 5632 * 75), !memcmp(chip, chip2, 512));
    printf("== bad ones\n"); one(CMD_WRITE, chip, 100, 0, 0); one(CMD_WRITE, chip, 512, 100, 0); one(CMD_WRITE, chip, 0, 0, 0); one(CMD_WRITE, chip, 1024, 900608, 0); one(CMD_WRITE, chip, 512, 901120, 0); one(CMD_UPDATE, 0, 0, 0, 0); track(); one(CMD_READ, chip2, 512, 900608, 0); printf(" new %d\n", !memcmp(chip, chip2, 512));
    printf("== motor off writes?\n"); one(CMD_WRITE, chip, 512, 5632 * 80, 0); motor(0); Delay(100); track(); one(CMD_READ, chip2, 512, 5632 * 80, 0); printf(" new %d\n", !memcmp(chip, chip2, 512)); one(CMD_WRITE, chip, 512, 5632 * 80, 0); Delay(250); track(); one(CMD_READ, chip2, 512, 5632 * 80, 0); printf(" waited: new %d\n", !memcmp(chip, chip2, 512));
    printf("== reset\n"); one(CMD_WRITE, chip, 512, 5632 * 82, 0); one(CMD_RESET, 0, 0, 0, 0); one(CMD_READ, chip2, 512, 5632 * 82, 0); printf(" new %d\n", !memcmp(chip, chip2, 512)); (void)k; motor(0);
}
/* ---- raw ---- */
static ULONG dec(const UWORD *p, LONG gap) { return ((ULONG)(p[0] & 0x5555) << 1 | (p[gap] & 0x5555)) << 16 | ((ULONG)(p[1] & 0x5555) << 1 | (p[gap + 1] & 0x5555)); }
static void layout(const UWORD *p, LONG n)
{
    LONG i, last = -1; ULONG bits = 0; UWORD *a = AllocVec(n * 2 + 4, MEMF_CLEAR); LONG b, found = 0, len = 0; if (!a) return;
    /* find a sync at any bit, then lay everything out from there */
    for (b = 0; b < n * 16 - 32; b++) { bits = bits << 1 | (p[b >> 4] >> (15 - (b & 15)) & 1); if (b > 32 && bits == 0x44894489) { found = b + 1 - 32; break; } }
    if (!found) { printf(" no sync\n"); FreeVec(a); return; }
    for (i = 0; i < n - (found >> 4) - 2; i++) { ULONG v = (ULONG)p[(found >> 4) + i] << 16 | p[(found >> 4) + i + 1]; a[i] = v >> (16 - (found & 15)); } len = i;
    printf(" syncs:"); for (i = 0; i < len - 540; i++) if (a[i] == 0x4489 && a[i + 1] == 0x4489) { ULONG h = dec(a + i + 2, 2); printf(" [+%ld %08lx]", last < 0 ? 0 : i - last, h); last = i; i++; } printf("\n");
    for (i = 0; i < 1; i++) { ULONG h = dec(a + 2, 2), s = 0, s2 = 0; int k; for (k = 2; k < 22; k += 2) s ^= (ULONG)a[k] << 16 | a[k + 1]; for (k = 30; k < 542; k += 2) s2 ^= (ULONG)a[k] << 16 | a[k + 1]; printf(" first: header %08lx sums %d %d\n", h, (s & 0x55555555) == dec(a + 22, 2), (s2 & 0x55555555) == dec(a + 26, 2)); }
    /* clock bits right? */
    { int bad = 0, one1 = 0; for (i = 2; i < len - 2; i++) { ULONG v = (ULONG)a[i - 1] << 16 | a[i]; if (a[i] == 0x4489) continue; for (b = 0; b < 15; b++) if ((v >> b & 3) == 3) one1++; for (b = 0; b < 13; b++) if (!(v >> b & 15)) bad++; } printf(" doubled ones %d, long gaps %d\n", one1 > 20 ? 99 : one1, bad > 20 ? 99 : bad); }
    /* the gap: the words before the lowest number of sectors to go */
    for (i = 0; i < len - 1200; i++) if (a[i] == 0x4489 && a[i + 1] == 0x4489 && (dec(a + i + 2, 2) & 0xff) == 1) { LONG e = i + 542, k, r = 0; UWORD w = 0; printf(" after the last sector:"); for (k = e; k < len - 1 && !(a[k] == 0x4489 && a[k + 1] == 0x4489); k++) { if (a[k] == w) r++; else { if (r) printf(" %04x*%s", w, r > 9 ? "many" : num(r)); w = a[k]; r = 1; } if (k > e + 1500) break; } printf(" %04x*%s then %04x, %ld words\n", w, r > 9 ? "many" : num(r), a[k], k - e); break; }
    FreeVec(a);
}
static void raws(void)
{
    static const struct { LONG len, off; UBYTE fl; } t[] = { { 100, 0, 0 }, { 100, 0, 0x20 }, { 100, 0, 0x10 }, { 13630, 0, 0x20 }, { 13630, 5, 0x20 }, { 13630, 159, 0x20 }, { 13630, 160, 0x20 }, { 13630, 168, 0x20 }, { 101, 0, 0x20 }, { 0, 0, 0x20 }, { 0, 0, 0 }, { 32766, 1, 0x20 }, { 32768, 1, 0x20 }, { 40000, 1, 0x20 }, { 65534, 1, 0 }, { 131072, 1, 0 }, { 100, 0, 0x30 }, { 2, 0, 0x20 }, { 1000, 5632, 0x20 } }; int i;
    UBYTE *big = AllocMem(140000, MEMF_CHIP); if (!big) { printf(" no memory\n"); return; }
    for (i = 0; i < sizeof(t) / sizeof(*t); i++) { LONG k, n; memset(big, 0, 140000); printf(" raw read len %ld track %ld flags %02x:", t[i].len, t[i].off, t[i].fl); run(TD_RAWREAD, big, t[i].len, t[i].off, t[i].fl); for (k = 140000; k && !big[k - 1]; k--) ; n = t[i].len; printf(" data to %s\n", k <= n && k > n - 9 ? "length" : num(k)); if (t[i].fl & 0x20 && k > 12) printf("  starts %04x %04x\n", ((UWORD *)big)[0], ((UWORD *)big)[1]); if (n == 13630 && k) layout((UWORD *)big, 6815); }
    printf(" into fast RAM:"); memset(fast, 0, 2000); run(TD_RAWREAD, fast, 1000, 0, 0x20); { LONG k; for (k = 2000; k && !fast[k - 1]; k--) ; printf(" data %d\n", k > 0); } printf(" odd address:"); run(TD_RAWREAD, big + 1, 1000, 0, 0x20); printf("\n");
    motor(0); FreeMem(big, 140000);
}
static void encode(UWORD *o, ULONG v) { ULONG od = v >> 1 & 0x55555555, ev = v & 0x55555555; o[0] = od >> 16; o[1] = od; o[2] = ev >> 16; o[3] = ev; }
static void clocks(UWORD *p, LONG n) { LONG i; int prev = 0; for (i = 0; i < n; i++) { UWORD w = p[i]; int b; if (w == 0x4489) { prev = 1; continue; } for (b = 14; b >= 0; b -= 2) { int d = w >> b & 1; if (!prev && !d) w |= 2 << b; prev = d; } p[i] = w; } }
static void rawout(void)
{
    UWORD *b = AllocMem(40000, MEMF_CHIP | MEMF_CLEAR); int s, i, f; static const UBYTE fl[] = { 0, 0x10, 0x20 }; if (!b) return;
    printf("== what WRITE leaves\n"); pat(chip, 5632, 0); one(CMD_WRITE, chip, 5632, 5632 * 6, 0); one(CMD_UPDATE, 0, 0, 0, 0); one(TD_RAWREAD, b, 32000, 6, 0x20); layout(b, 16000);
    printf("== what FORMAT leaves\n"); one(TD_FORMAT, chip, 5632, 5632 * 7, 0); one(TD_RAWREAD, b, 32000, 7, 0x20); layout(b, 16000);
    for (f = 0; f < 3; f++) {
        printf("== raw write flags %02x\n", fl[f]); memset(b, 0, 40000); { UWORD *p = b; for (i = 0; i < 300; i++) *p++ = 0; for (s = 0; s < 11; s++) { ULONG h = 0xff000000UL | (ULONG)(90 + f) << 16 | s << 8 | (11 - s), sum = 0; UWORD *q; *p++ = 0; *p++ = 0; *p++ = 0x4489; *p++ = 0x4489; q = p; encode(p, h); p += 4; for (i = 0; i < 16; i++) *p++ = 0; for (i = 0; i < 20; i += 2) sum ^= (ULONG)q[i] << 16 | q[i + 1]; encode(p, sum & 0x55555555); p += 4; { UWORD *d = p + 4; ULONG ds = 0; for (i = 0; i < 128; i++) { ULONG v = want(i + s * 128 + f), od = v >> 1 & 0x55555555, ev = v & 0x55555555; d[i * 2] = od >> 16; d[i * 2 + 1] = od; d[256 + i * 2] = ev >> 16; d[257 + i * 2] = ev; } for (i = 0; i < 512; i += 2) ds ^= (ULONG)d[i] << 16 | d[i + 1]; encode(p, ds & 0x55555555); p += 4 + 512; } } clocks(b, 6400); }
        printf(" write:"); run(TD_RAWWRITE, b, 12800, 90 + f, fl[f]); printf("\n"); one(CMD_READ, chip2, 5632, 5632 * (90 + f), 0); for (i = 0; i < 1408 && ((ULONG *)chip2)[i] == want(i + f); i++) ; printf(" longs right %d\n", i);
    }
    one(TD_RAWWRITE, b, 0, 100, 0); one(TD_RAWWRITE, b, 12800, 160, 0); one(TD_RAWWRITE, b, 12800, 168, 0); one(TD_RAWWRITE, b, 32768, 101, 0); one(TD_RAWWRITE, fast, 1000, 101, 0);
    motor(0); FreeMem(b, 40000);
}
static int xrun(UWORD c, APTR d, ULONG len, ULONG off, ULONG cnt, APTR lab) { fill(io, c, d, len, off); io->iotd_Count = cnt; io->iotd_SecLabel = lab; printf(" %s len %ld off %ld count %+ld labels %d:", cname(c), len, off, (long)cnt - count(), lab != 0); fill(io, c, d, len, off); io->iotd_Count = cnt; io->iotd_SecLabel = lab; SendIO((APTR)io); if (!wait(io, 500)) { printf(" NO ANSWER\n"); return 0; } printf(" error %d actual %s", io->iotd_Req.io_Error, num(io->iotd_Req.io_Actual)); return 1; }
static void labels(void)
{
    static UBYTE lab[16 * 24], l2[16 * 24]; int i, n = count(); xrun(ETD_READ, chip2, 1024, 5632 * 100 + 1024, n, l2); printf(" label on the disk %02x %02x next %02x\n", l2[0], l2[1], l2[16]); for (i = 0; i < sizeof(lab); i++) lab[i] = i * 7 + 3; pat(chip, 11264, 0x3000);
    xrun(ETD_WRITE, chip, 1024, 5632 * 110 + 512, n, lab); printf("\n"); memset(l2, 0xaa, sizeof(l2)); xrun(ETD_READ, chip2, 5632, 5632 * 110, n, l2); printf(" in the buffer: labels %d, before %02x, after %02x\n", !memcmp(l2 + 16, lab, 32), l2[0], l2[48]); one(CMD_UPDATE, 0, 0, 0, 0); track(); memset(l2, 0xaa, sizeof(l2)); xrun(ETD_READ, chip2, 5632, 5632 * 110, n, l2); printf(" data %d labels %d, before %02x, after %02x, end %02x\n", !memcmp(chip2 + 512, chip, 1024), !memcmp(l2 + 16, lab, 32), l2[0], l2[48], l2[176]);
    xrun(ETD_FORMAT, chip, 11264, 5632 * 112, n, lab); printf("\n"); track(); memset(l2, 0xaa, sizeof(l2)); xrun(ETD_READ, chip2, 11264, 5632 * 112, n, l2); printf(" data %d labels %d %d\n", !memcmp(chip2, chip, 11264), !memcmp(l2, lab, 176), !memcmp(l2 + 176, lab + 176, 176)); for (i = 0; i < 24; i++) printf(" %02x%02x", l2[i * 16], l2[i * 16 + 15]); printf("\n"); track(); one(CMD_WRITE, chip, 512, 5632 * 105 + 512, 0); one(CMD_UPDATE, 0, 0, 0, 0); track(); xrun(ETD_READ, chip2, 5632, 5632 * 105, n, l2); for (i = 0; i < 4; i++) printf(" %02x%02x", l2[i * 16], l2[i * 16 + 15]); printf("\n");
    xrun(ETD_WRITE, chip, 512, 5632 * 112, n, 0); printf("\n"); one(CMD_WRITE, chip, 512, 5632 * 112 + 512, 0); one(CMD_UPDATE, 0, 0, 0, 0); track(); xrun(ETD_READ, chip2, 5632, 5632 * 112, n, l2); printf(" labels after a write without: first %02x %02x, second %02x %02x, third %d\n", l2[0], l2[1], l2[16], l2[17], !memcmp(l2 + 32, lab + 32, 16));
    printf("== counts\n"); for (i = -1; i < 2; i++) { static const UWORD c[] = { ETD_READ, ETD_WRITE, ETD_UPDATE, ETD_CLEAR, ETD_SEEK, ETD_MOTOR, ETD_RAWREAD, ETD_FORMAT, TDF_EXTCOM | TD_CHANGESTATE, TDF_EXTCOM | TD_PROTSTATUS, TDF_EXTCOM | TD_CHANGENUM }; int k; for (k = 0; k < 11; k++) { xrun(c[k], chip2, k == 5 ? 0 : k == 7 ? 5632 : 512, k == 6 ? 3 : 5632 * 120, n + i, 0); printf("\n"); } }
    xrun(ETD_READ, chip2, 512, 0, 0, 0); printf("\n"); xrun(ETD_READ, chip2, 512, 0, 0x80000000, 0); printf("\n"); motor(0);
}
static void multi(void)
{
    struct IOExtTD *q[4]; int i, k; ULONG t; printf("== four at once\n"); for (i = 0; i < 4; i++) { q[i] = req(); *q[i] = *io; q[i]->iotd_Req.io_Message.mn_ReplyPort = port; }
    motor(1); for (i = 0; i < 4; i++) { fill(q[i], CMD_READ, chip + i * 5632, 5632, 5632 * (30 - 9 * i)); SendIO((APTR)q[i]); } for (i = 0; i < 4; i++) { struct Message *m; WaitPort(port); m = GetMsg(port); for (k = 0; k < 4; k++) if (m == (APTR)q[k]) printf(" answer to %d: %d right %d\n", k, q[k]->iotd_Req.io_Error, right(chip + k * 5632, 5632, 5632 * (30 - 9 * k))); }
    printf("== abort\n"); for (i = 0; i < 4; i++) { fill(q[i], CMD_READ, chip + i * 5632, 5632, 5632 * (40 - 9 * i)); SendIO((APTR)q[i]); } for (i = 3; i >= 0; i--) printf(" abort %d: %ld\n", i, stopio(q[i])); for (i = 0; i < 4; i++) { WaitIO((APTR)q[i]); printf(" %d: error %d actual %s\n", i, q[i]->iotd_Req.io_Error, num(q[i]->iotd_Req.io_Actual)); }
    printf("== flush\n"); for (i = 0; i < 4; i++) { fill(q[i], CMD_READ, chip + i * 5632, 5632, 5632 * (40 - 9 * i)); SendIO((APTR)q[i]); } printf(" flush:"); run(CMD_FLUSH, 0, 0, 0, IOF_QUICK); printf("\n"); for (i = 0; i < 4; i++) { WaitIO((APTR)q[i]); printf(" %d: error %d actual %s\n", i, q[i]->iotd_Req.io_Error, num(q[i]->iotd_Req.io_Actual)); }
    printf("== a second opener\n"); t = 0; opened(io2, unit, 0); printf(" same unit %d open count %d\n", io2->iotd_Req.io_Unit == io->iotd_Req.io_Unit, PUB(io)->tdu_Unit.unit_OpenCnt); CloseDevice((APTR)io2); printf(" %d\n", PUB(io)->tdu_Unit.unit_OpenCnt); (void)t; motor(0);
}
static void stops(void)
{
    fill(io2, 0, 0, 0, 0); io2->iotd_Req.io_Device = io->iotd_Req.io_Device; io2->iotd_Req.io_Unit = io->iotd_Req.io_Unit; one(CMD_STOP, 0, 0, 0, IOF_QUICK); printf(" unit flags %02x\n", PUB(io)->tdu_Unit.unit_flags);
    fill(io2, CMD_READ, chip, 512, 0); SendIO((APTR)io2); Delay(60); printf(" read while stopped: %s, flags %02x\n", CheckIO((APTR)io2) ? "answered" : "waits", PUB(io)->tdu_Unit.unit_flags); one(TD_CHANGESTATE, 0, 0, 0, IOF_QUICK); one(CMD_START, 0, 0, 0, IOF_QUICK); printf(" then %s error %d\n", wait(io2, 200) ? "answered" : "no answer", io2->iotd_Req.io_Error); one(CMD_START, 0, 0, 0, IOF_QUICK); motor(0);
}
/* ---- disks that come and go: the emulator takes the disk out and puts it back, see tdtest.py ---- */
static volatile int hits; static void soft(void) { hits++; }
static int state(void) { fill(io, TD_CHANGESTATE, 0, 0, 0); DoIO((APTR)io); return io->iotd_Req.io_Actual; }
static int gap = 2; static int until(int want0, int sec) { ULONG i, n = sec * 50 / gap; for (i = 0; i < n; i++) { if ((state() != 0) == want0) return 1; Delay(gap); } return 0; }
static void change(int dirty)
{
    gap = 200;
    static struct Interrupt a = { { 0, 0, NT_INTERRUPT, 0, "tdcmp" }, 0, (APTR)soft }, b2 = { { 0, 0, NT_INTERRUPT, 0, "tdcmp2" }, 0, (APTR)soft }; int c0 = count(), i, had; struct IOExtTD *ad = req(), *rm = req(); *ad = *io; *rm = *io; ad->iotd_Req.io_Message.mn_ReplyPort = port; rm->iotd_Req.io_Message.mn_ReplyPort = port;
    fill(ad, TD_ADDCHANGEINT, &a, sizeof(a), 0); SendIO((APTR)ad); Delay(5); printf(" add change int: %s\n", CheckIO((APTR)ad) ? "answered" : "kept"); fill(io, TD_REMOVE, &b2, 0, 0); io->iotd_Req.io_Data = &b2; DoIO((APTR)io); printf(" remove: error %d actual %s\n", io->iotd_Req.io_Error, num(io->iotd_Req.io_Actual)); hits = 0;
    pat(chip, 1024, 0x9000); if (dirty) one(CMD_WRITE, chip, 512, 5632 * 130, 0); motor(0); had = until(1, 30); printf(" taken out: %d, count +%d, interrupts %d\n", had, count() - c0, hits); one(CMD_READ, chip2, 512, 0, 0); one(CMD_WRITE, chip, 512, 0, 0); one(CMD_UPDATE, 0, 0, 0, 0); one(CMD_CLEAR, 0, 0, 0, 0); one(TD_PROTSTATUS, 0, 0, 0, 0); one(TD_SEEK, 0, 0, 5632 * 50, 0); one(TD_MOTOR, 0, 1, 0, 0); one(TD_MOTOR, 0, 0, 0, 0); one(TD_FORMAT, chip, 5632, 0, 0); one(TD_RAWREAD, chip2, 1000, 0, 0x20); one(TD_GETDRIVETYPE, 0, 0, 0, 0); { static struct DriveGeometry g; one(TD_GETGEOMETRY, &g, 32, 0, 0); printf(" total %ld\n", g.dg_TotalSectors); } one(TD_GETNUMTRACKS, 0, 0, 0, 0); xrun(ETD_READ, chip2, 512, 0, count(), 0); printf("\n"); xrun(ETD_READ, chip2, 512, 0, count() - 1, 0); printf("\n");
    pub(PUB(io)); hits = 0; c0 = count(); had = until(0, 30); printf(" put in: %d, count +%d, interrupts %d\n", had, count() - c0, hits); one(CMD_READ, chip2, 512, 5632 * 130, 0); printf(" old %d new %d\n", right(chip2, 512, 5632 * 130), !memcmp(chip, chip2, 512)); one(TD_PROTSTATUS, 0, 0, 0, 0);
    fill(ad, TD_REMCHANGEINT, &a, sizeof(a), 0); begin(ad); printf(" remchangeint: %s", wait(ad, 50) ? "answered" : "no answer"); printf(" error %d, flags %02x\n", ad->iotd_Req.io_Error, ad->iotd_Req.io_Flags); (void)i; (void)rm; fill(io, TD_REMOVE, 0, 0, 0); DoIO((APTR)io); printf(" remove 0: error %d\n", io->iotd_Req.io_Error); motor(0);
}
static void times(void)
{
    ULONG t; int i; motor(0); track(); Delay(50); t = now(); fill(io, CMD_READ, chip, 512, 0); DoIO((APTR)io); printf(" first read, motor off: %lu ms\n", ms(t)); t = now(); fill(io, CMD_READ, chip, 512, 1024); DoIO((APTR)io); printf(" same track: %lu ms\n", ms(t));
    t = now(); for (i = 0; i < 40; i++) { fill(io, CMD_READ, chip, 5632, 5632 * i); DoIO((APTR)io); if (io->iotd_Req.io_Error) printf(" error %d\n", io->iotd_Req.io_Error); } printf(" 40 tracks one by one: %lu ms\n", ms(t)); t = now(); fill(io, CMD_READ, chip, 5632 * 7, 5632 * 40); for (i = 0; i < 5; i++) { fill(io, CMD_READ, chip, 5632 * 7, 5632 * (40 + 7 * i)); DoIO((APTR)io); } printf(" 35 tracks in large pieces: %lu ms\n", ms(t));
    t = now(); fill(io, CMD_READ, chip, 512, 5632 * 158); DoIO((APTR)io); printf(" seek far and read: %lu ms\n", ms(t)); t = now(); fill(io, TD_SEEK, 0, 0, 0); DoIO((APTR)io); printf(" seek back: %lu ms\n", ms(t)); t = now(); fill(io, TD_SEEK, 0, 0, 5632 * 2); DoIO((APTR)io); printf(" one step: %lu ms\n", ms(t));
    pat(chip, 5632 * 7, 0); t = now(); for (i = 0; i < 5; i++) { fill(io, CMD_WRITE, chip, 5632 * 7, 5632 * (10 + 7 * i)); DoIO((APTR)io); } quiet(CMD_UPDATE); printf(" write 35 tracks: %lu ms\n", ms(t)); t = now(); motor(0); printf(" motor off: %lu ms\n", ms(t)); t = now(); motor(1); printf(" motor on: %lu ms\n", ms(t)); motor(0);
}
static void bads(void)
{
    int k, s; ULONG t; for (k = 20; k < 30; k++) { track(); printf(" track %d:", k); for (s = 0; s < 11; s++) { fill(io, CMD_READ, chip, 512, (k * 11 + s) * 512); DoIO((APTR)io); printf(" %d%s", io->iotd_Req.io_Error, io->iotd_Req.io_Error ? "" : right(chip, 512, (k * 11 + s) * 512) ? "" : "?"); } track(); t = now(); fill(io, CMD_READ, chip, 5632, k * 5632); DoIO((APTR)io); printf("  whole: %d actual %ld in about %ld s\n", io->iotd_Req.io_Error, io->iotd_Req.io_Actual, (ms(t) + 500) / 1000); }
    pat(chip, 512, 0x777); for (k = 20; k < 30; k += 1) { track(); printf(" write to track %d:", k); run(CMD_WRITE, chip, 512, k * 5632, 0); run(CMD_UPDATE, 0, 0, 0, 0); printf("\n"); track(); one(CMD_READ, chip2, 512, k * 5632 + 1536, 0); track(); pat(chip, 5632, 0x999); one(CMD_WRITE, chip, 5632, k * 5632, 0); one(CMD_UPDATE, 0, 0, 0, 0); track(); one(CMD_READ, chip2, 5632, k * 5632, 0); printf(" new %d\n", !memcmp(chip, chip2, 5632)); }
    track(); one(CMD_READ, chip, 5632 * 3, 19 * 5632, 0); motor(0);
}
static void all(void) { static struct DriveGeometry g; one(CMD_READ, chip2, 512, 0, 0); one(CMD_WRITE, chip, 512, 0, 0); one(CMD_UPDATE, 0, 0, 0, 0); one(CMD_CLEAR, 0, 0, 0, 0); one(TD_FORMAT, chip, 5632, 0, 0); one(TD_RAWREAD, chip2, 1000, 0, 0x20); one(TD_RAWREAD, chip2, 1000, 0, 0); one(TD_RAWWRITE, chip2, 1000, 0, 0); one(TD_PROTSTATUS, 0, 0, 0, 0); one(TD_CHANGESTATE, 0, 0, 0, 0); one(TD_CHANGENUM, 0, 0, 0, 0); one(TD_SEEK, 0, 0, 5632 * 50, 0); one(TD_MOTOR, 0, 1, 0, 0); one(TD_MOTOR, 0, 0, 0, 0); one(TD_GETDRIVETYPE, 0, 0, 0, 0); memset(&g, 0xaa, 32); one(TD_GETGEOMETRY, &g, 32, 0, 0); printf(" total %ld\n", g.dg_TotalSectors); one(TD_GETNUMTRACKS, 0, 0, 0, 0); xrun(ETD_READ, chip2, 512, 0, count(), 0); printf("\n"); pub(PUB(io)); }
static void other(int u) { CloseDevice((APTR)io); if (opened(io, u, 1)) { printf(" no unit %d\n", u); exit(0); } pub(PUB(io)); all(); }
/* disk out and in, the motor on all the time, watched by reading only */
static void away(void)
{
    int c0 = count(), i, last = -99, lc = -1; ULONG t = now(); track(); motor(1); for (i = 0; i < 1000 && ms(t) < 40000; i++) { int c; track(); fill(io, CMD_READ, chip, 512, 5632 * (i & 3)); DoIO((APTR)io); c = io->iotd_Req.io_Error; if (c != last || count() - c0 != lc) { printf(" read: error %d count +%d state %d\n", c, count() - c0, state() != 0); last = c; lc = count() - c0; } Delay(10); } motor(0); Delay(200); printf(" motor off: state %d count +%d\n", state() != 0, count() - c0); one(CMD_READ, chip, 512, 0, 0); motor(0);
}
/* the state is asked for all the time: is a change seen? */
static void asked(int how)
{
    static struct Interrupt a = { { 0, 0, NT_INTERRUPT, 0, "tdcmp" }, 0, (APTR)soft }; int c0 = count(), had; struct IOExtTD *ad = req(); *ad = *io; ad->iotd_Req.io_Message.mn_ReplyPort = port; hits = 0; gap = how & 4 ? 200 : 2;
    if (how & 1) { fill(ad, TD_ADDCHANGEINT, &a, sizeof(a), 0); SendIO((APTR)ad); } if (how & 2) { fill(io, TD_REMOVE, &a, 0, 0); DoIO((APTR)io); } if (how & 8) { one(CMD_READ, chip, 512, 0, 0); motor(0); }
    had = until(1, 25); printf(" taken out: %d count +%d interrupts %d\n", had, count() - c0, hits); had = until(0, 25); printf(" put in: %d count +%d interrupts %d\n", had, count() - c0, hits); if (how & 1) { fill(ad, TD_REMCHANGEINT, &a, sizeof(a), 0); begin(ad); wait(ad, 50); } if (how & 2) { fill(io, TD_REMOVE, 0, 0, 0); DoIO((APTR)io); }
}
/* one drive only (DRIVES=1): what a 5.25" and a 150 rpm drive would look like, from their id */
static void types(void)
{
    static const ULONG id[] = { 0xffffffff, 0x55555555, 0xaaaaaaaa, 0x12345678 }; int k; struct Node *x; for (x = SysBase->ResourceList.lh_Head; x->ln_Succ; x = x->ln_Succ) if (!strcmp(x->ln_Name, "disk.resource")) break;
    for (k = 0; k < 4; k++) { int u = k == 3 ? 1 : k ? k + 1 : 1; static struct DriveGeometry g; ULONG *ids = (ULONG *)((char *)x + 48); if (k) ids[u] = id[k]; printf(" id %08lx flags 0: %d", ids[u], opened(io2, u, 0)); if (!io2->iotd_Req.io_Error) CloseDevice((APTR)io2); printf(" flags 1: %d id now %08lx\n", opened(io2, u, 1), ids[u]); if (io2->iotd_Req.io_Error) continue; pub(PUB(io2)); { struct IOExtTD *s = io; io = io2; one(TD_GETDRIVETYPE, 0, 0, 0, 0); one(TD_GETNUMTRACKS, 0, 0, 0, 0); one(TD_GETGEOMETRY, &g, 32, 0, 0); io = s; } printf(" %ld %ld %ld %ld %ld\n", g.dg_TotalSectors, g.dg_Cylinders, g.dg_CylSectors, g.dg_Heads, g.dg_TrackSectors); }
}
int main(int c, char **v)
{
    int i; if (c > 1 && !strcmp(v[1], "types")) unit = 0; port = CreateMsgPort(); io = req(); io2 = req(); chip = AllocMem(80000, MEMF_CHIP); chip2 = chip + 40000; fast = AllocMem(40010, MEMF_FAST); if (!fast) fast = AllocMem(40010, MEMF_ANY); OpenDevice("timer.device", UNIT_ECLOCK, (APTR)&tr, 0); TimerBase = tr.tr_node.io_Device; if (c > 1 && v[1][0] == 'u') unit = atoi(v[1] + 1);
    if (!chip || !fast) { printf("no memory\n"); return 20; }
    { LONG a = AvailMem(MEMF_CHIP), b = AvailMem(MEMF_FAST); if (c > 1 && !strcmp(v[1], "node")) { opened(io, unit, 1); printf("opened: chip %ld fast %ld\n", a - (LONG)AvailMem(MEMF_CHIP), b - (LONG)AvailMem(MEMF_FAST)); CloseDevice((APTR)io); } }
    if ((i = opened(io, unit, 1))) { printf("no unit %d: %d\n", unit, i); return 20; }
    for (i = 1; i < c; i++) { printf("== %s\n", v[i]); if (!strcmp(v[i], "node")) node(); else if (!strcmp(v[i], "open")) opens(); else if (!strcmp(v[i], "cmd")) cmds(); else if (!strcmp(v[i], "read")) reads(); else if (!strcmp(v[i], "write")) writes(); else if (!strcmp(v[i], "raw")) raws(); else if (!strcmp(v[i], "rawout")) rawout(); else if (!strcmp(v[i], "label")) labels(); else if (!strcmp(v[i], "bad")) bads(); else if (!strcmp(v[i], "prot")) other(2); else if (!strcmp(v[i], "empty")) other(3); else if (!strcmp(v[i], "types")) types(); else if (!strcmp(v[i], "away")) away(); else if (!strcmp(v[i], "multi")) multi(); else if (!strcmp(v[i], "stop")) stops(); else if (!strcmp(v[i], "change")) change(0); else if (!strcmp(v[i], "dirty")) change(1); else if (!strncmp(v[i], "asked", 5)) asked(atoi(v[i] + 5)); else if (!strcmp(v[i], "time")) times(); }
    CloseDevice((APTR)io); printf("\nended\n"); return 0;
}
