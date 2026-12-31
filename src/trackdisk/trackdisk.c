/* SPDX-License-Identifier: MPL-2.0 */
/* trackdisk.device for OpenKick: floppy disks, 880 KB and 1.76 MB. Written from the NDK's devices/trackdisk.h and resources/disk.h, the autodocs, the hardware manual and tests against
 * the original (docs/trackdisk.md).
 * Every drive has a task. It keeps one track, decoded, in any memory; the raw data goes through one buffer in chip memory for all drives, used only by the one that owns disk.resource. */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <devices/timer.h>
#include <hardware/cia.h>
#include <resources/disk.h>
#define __NOLIBBASE__
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define SysBase (*(struct ExecBase **)4)
#define prb (*(volatile UBYTE *)0xbfd100)
#define pra (*(volatile UBYTE *)0xbfe001)
#define CHIP(o) (*(volatile UWORD *)(0xdff000 + (o)))
#define DSKPT (*(volatile APTR *)0xdff020)
#define DSKLEN CHIP(0x24)
#define DSKSYNC CHIP(0x7e)
#define INTENA CHIP(0x9a)
#define INTREQ CHIP(0x9c)
#define ADKCON CHIP(0x9e)
#define SYNC 0x4489
#define M55 0x55555555UL
#define SF_PRIV (1L << 8)               /* timers, disk.resource */
#define SF_UNIT (1L << 9)               /* requests */
#define SF_DISK (1L << 10)              /* the controller is done */
#define STACK 1024
#define GAP 1660                        /* bytes before the first sector */
#define SECRAW 1088                     /* a sector on the disk */
#define POLL 2500000                    /* microseconds from one look at the disk to the next */
#define UNKNOWN 0xffff                  /* tdu_CurrTrk: nobody knows where the heads are */

struct Dev { struct Library lib; struct DiscResource *disk; struct Library *cia; struct Unit1 *unit[4]; UBYTE *raw; ULONG rawsize; struct timerequest micro, vblank; };
__asm("DEVSIZE = 146\n");
const char size_check[sizeof(struct Dev) == 146 ? 1 : -1] __attribute__((unused, section(".text")));
struct Unit1 {
    struct TDU_PublicUnit p;
    struct Dev *dev;
    struct Task *me;
    struct MsgPort priv;
    struct DiscResourceUnit dru;
    struct timerequest delay, poll;
    struct List ints;                   /* TD_ADDCHANGEINT */
    struct Interrupt *removeint;        /* TD_REMOVE */
    UBYTE *data;                        /* the track: sectors, then labels */
    ULONG datasize, valid, all;         /* which sectors are right; all of them */
    UWORD track, secs, tracks, lower;   /* the track kept; sectors a track; lower: DSKLEN for the index interrupt */
    UBYTE num, type, motor, in, started, stopped, dirty, lost, err, port, none;   /* none: no drive there; port: what goes to the drives' port */
    struct Task task;
    ULONG stack[STACK / 4];
};
#define P(u) (&(u)->p)
#define IO(i) (&(i)->iotd_Req)
extern const char td_name[], td_id[];
extern void td_block(void), td_index(void), td_none(void), td_start(void);

static void newlist(struct List *l) { l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (struct Node *)&l->lh_Head; }
static void begin(APTR req) { register APTR a1 REG(a1) = req; register struct Device *a6 REG(a6) = ((struct IORequest *)req)->io_Device; __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory"); }
/* disk.resource and cia.resource: one argument in d0 and a1 */
static ULONG rcall(APTR base, WORD off, ULONG n, APTR p)
{
    register ULONG d0 REG(d0) = n; register APTR a1 REG(a1) = p; register APTR a6 REG(a6) = base; register APTR a2 REG(a2) = (char *)base + off;
    __asm volatile("jsr (a2)" : "+r"(d0), "+r"(a1) : "r"(a6), "r"(a2) : "d1", "a0", "cc", "memory"); return d0;
}
static void tsend(struct timerequest *t, ULONG us) { t->tr_node.io_Command = TR_ADDREQUEST; t->tr_time.tv_secs = 0; while (us >= 1000000) { us -= 1000000; t->tr_time.tv_secs++; } t->tr_time.tv_micro = us; t->tr_node.io_Flags = 0; begin(t); }
static void pause(struct Unit1 *u, ULONG us) { if (us) { tsend(&u->delay, us); WaitIO((APTR)&u->delay); } }

/* ---- the drive ---- */
static void out(struct Unit1 *u) { prb = u->port; }
/* a drive takes over its motor's line at the moment it is selected */
static void sel(struct Unit1 *u) { UBYTE s = CIAF_DSKSEL0 << u->num; u->port = (u->port | 0x78 | CIAF_DSKMOTOR) & (u->motor ? (UBYTE)~CIAF_DSKMOTOR : 0xff); out(u); u->port &= ~s; out(u); }
static void step(struct Unit1 *u, int in, ULONG wait)
{
    if (in) u->port &= ~CIAF_DSKDIREC; else u->port |= CIAF_DSKDIREC;
    out(u); u->port &= ~CIAF_DSKSTEP; out(u); out(u); u->port |= CIAF_DSKSTEP; out(u); pause(u, wait);
}
static int home(void) { return !(pra & CIAF_DSKTRACK0); }
static UBYTE calibrate(struct Unit1 *u)
{
    int i; for (i = 0; i < 90 && !home(); i++) step(u, 0, P(u)->tdu_CalibrateDelay);
    pause(u, P(u)->tdu_SettleDelay); if (!home()) { P(u)->tdu_CurrTrk = UNKNOWN; return TDERR_SeekError; }
    P(u)->tdu_CurrTrk = 0; return 0;
}
static UBYTE seek(struct Unit1 *u, UWORD track)
{
    UWORD was, to = track >> 1; UBYTE e, side = u->port;
    if (P(u)->tdu_CurrTrk == UNKNOWN && (e = calibrate(u))) return e;
    was = P(u)->tdu_CurrTrk >> 1;
    if (track & 1) u->port &= ~CIAF_DSKSIDE; else u->port |= CIAF_DSKSIDE;
    out(u);
    if (was != to) { while (was != to) { if (was < to) { step(u, 1, P(u)->tdu_StepDelay); was++; } else { step(u, 0, P(u)->tdu_StepDelay); was--; } } pause(u, P(u)->tdu_SettleDelay); }
    else if (side != u->port) pause(u, P(u)->tdu_SideSelectDelay);
    P(u)->tdu_CurrTrk = track;
    if (!to && !home()) return calibrate(u);
    return 0;
}
/* what is in the drive decides how much fits on a track: a drive for HD disks says so only while one is in. The motor is off */
static void identify(struct Unit1 *u)
{
    ULONG id; if (u->type == DRIVE5_25) return;
    id = rcall(u->dev->disk, DR_READUNITID, u->num, 0);
    if (id == DRT_150RPM) { u->type = DRIVE3_5_150RPM; u->secs = 22; } else if (id == DRT_AMIGA) { u->type = DRIVE3_5; u->secs = 11; }
    u->all = (1UL << u->secs) - 1; sel(u);
}
static void forget(struct Unit1 *u) { u->valid = 0; u->dirty = 0; u->track = UNKNOWN; }
static void changed(struct Unit1 *u, int in)
{
    struct Node *n; P(u)->tdu_Counter++; u->in = in; if (u->dirty) u->lost = 1; forget(u);
    Forbid(); if (u->removeint) Cause(u->removeint); for (n = u->ints.lh_Head; n->ln_Succ; n = n->ln_Succ) Cause(((struct IOStdReq *)n)->io_Data); Permit();
}
/* Has the disk been taken out, or one put in? The drive's line stays low from the moment a disk is taken out until the heads are moved with a disk in */
static void look(struct Unit1 *u)
{
    if (u->in && !(pra & CIAF_DSKCHANGE)) { if (u->motor) { u->motor = 0; sel(u); } changed(u, 0); }
    if (!u->in) {
        UWORD t; if (u->none) { if (!home()) return; u->none = 0; }
        if (P(u)->tdu_CurrTrk == UNKNOWN) calibrate(u);
        t = P(u)->tdu_CurrTrk;
        if (t != UNKNOWN && t > 1) { step(u, 0, P(u)->tdu_StepDelay); P(u)->tdu_CurrTrk = t - 2; }
        else { int in = !(P(u)->tdu_PubFlags & TDPF_NOCLICK); step(u, in, P(u)->tdu_StepDelay); if (in && t != UNKNOWN) P(u)->tdu_CurrTrk = t + 2; }
        if (pra & CIAF_DSKCHANGE) { if (u->motor) { u->motor = 0; sel(u); } identify(u); changed(u, 1); }
    }
}
/* Takes the message out of its port if it is there. Its type alone does not say so: ReplyMsg changes that before it puts the message into the list */
static int taken(struct Message *m)
{
    struct Node *n; int found = 0;
    Disable();
    for (n = m->mn_ReplyPort->mp_MsgList.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == &m->mn_Node) { Remove(n); found = 1; break; }
    Enable(); return found;
}
/* the controller is ours from here to give(): 0, or TDERR_DiskChanged. A request meant for a disk that has gone must not reach the next one */
static UBYTE get(struct Unit1 *u)
{
    ULONG n;
    for (;;) {
        u->dru.dru_Message.mn_Node.ln_Type = NT_MESSAGE;
        if (rcall(u->dev->disk, DR_GETUNIT, 0, &u->dru)) break;
        while (!taken(&u->dru.dru_Message)) Wait(SF_PRIV);
    }
    n = P(u)->tdu_Counter; sel(u); if (u->in && !(pra & CIAF_DSKCHANGE)) look(u);
    return u->in && n == P(u)->tdu_Counter ? 0 : TDERR_DiskChanged;
}
static void give(struct Unit1 *u) { rcall(u->dev->disk, DR_GIVEUNIT, 0, 0); }
/* Reading starts when the drive says it is ready, or after half a second: too early only costs another try. Writing has to wait until it is, half a second at least for drives
 * whose line always says so, 1.5 s at most for those that never do. A real drive needs 1.23 s with an HD disk; "started" is 2 until the disk is known to be fast enough to write */
static void motor(struct Unit1 *u, int on, int writing)
{
    int i; if (u->motor == on && (u->started != 2 || !writing)) return;
    if (u->motor != on) { u->motor = on; sel(u); if (!on) return; u->started = 2; }
    for (i = 1; i <= (writing ? 75 : 25); i++) { pause(u, 20000); if (!(pra & CIAF_DSKRDY) && (!writing || i >= 25)) break; }
    if (writing) u->started = 1;
}

/* ---- the controller ---- */
static UBYTE dma(struct Unit1 *u, UBYTE *p, ULONG len, int writing, UBYTE flags)
{
    UWORD l = 0x8000 | (writing ? 0x4000 : 0) | len >> 1, adk = 0x9100; ULONG n = len, us, got; UWORD t = P(u)->tdu_CurrTrk; UBYTE e = 0;
    if (!len) return 0;
    if (t >= P(u)->tdu_Comp01Track) adk |= 0x2000;
    if (t >= P(u)->tdu_Comp10Track) adk = (adk & ~0x6000) | 0x4000;
    if (t >= P(u)->tdu_Comp11Track) adk |= 0x6000;
    if (flags & IOTDF_WORDSYNC && !writing) adk |= 0x400;
    CachePreDMA(p, (LONG *)&n, writing ? DMA_ReadFromRAM : 0);
    DSKLEN = DSKDMAOFF; ADKCON = 0x7700; ADKCON = adk; DSKSYNC = SYNC; DSKPT = p;
    SetSignal(0, SF_DISK); INTREQ = 2; INTENA = 0x8002;
    if (flags & IOTDF_INDEXSYNC) { u->lower = l; rcall(u->dev->cia, -24, 0x10, 0); rcall(u->dev->cia, -18, 0x90, 0); } else { DSKLEN = l; DSKLEN = l; }
    us = (len << 4) + 250000; if (u->secs == 22) us += us; if (flags & IOTDF_INDEXSYNC) us += 200000;
    tsend(&u->delay, us);
    for (;;) {
        got = Wait(SF_DISK | SF_PRIV); if (got & SF_DISK) break;
        if (CheckIO((APTR)&u->delay)) { e = writing ? TDERR_NotSpecified : TDERR_NoSecHdr; break; }
    }
    if (flags & IOTDF_INDEXSYNC) { rcall(u->dev->cia, -18, 0x10, 0); u->lower = 0; }
    DSKLEN = DSKDMAOFF; INTENA = 2;
    AbortIO((APTR)&u->delay); WaitIO((APTR)&u->delay);
    n = len; CachePostDMA(p, (LONG *)&n, writing ? DMA_ReadFromRAM : 0);
    if (writing) pause(u, P(u)->tdu_PostWriteDelay);
    return e;
}
static ULONG dec(const ULONG *p) { return (p[0] & M55) << 1 | (p[1] & M55); }
static ULONG sum(const ULONG *p, int n) { ULONG s = 0; while (n-- > 0) s ^= *p++; return s & M55; }
/* one sector's data: 128 long words of odd bits, then the even ones. Gives the exclusive or of what they mean. The loop that counts on a 68000 */
static ULONG join(const ULONG *from, ULONG *to)
{
    register const ULONG *a0 REG(a0) = from; register ULONG *a1 REG(a1) = to; register ULONG x REG(d0) = 0, a REG(d1), b REG(d2), m REG(d3) = M55; register UWORD n REG(d4) = 31;
#define ONE "move.l (%0)+,%3\n move.l 508(%0),%4\n and.l %5,%3\n and.l %5,%4\n add.l %3,%3\n or.l %4,%3\n eor.l %3,%2\n move.l %3,(%1)+\n"
    __asm volatile("1:\n " ONE ONE ONE ONE "dbra %6,1b" : "+a"(a0), "+a"(a1), "+d"(x), "=&d"(a), "=&d"(b), "+d"(m), "+d"(n) : : "cc", "memory");
    return x;
}
/* takes every good sector we do not have yet out of the raw data */
static void decode(struct Unit1 *u, UWORD *w, UWORD *end, UWORD track)
{
    end -= 540;
    while (w <= end) {
        ULONG h, *p, bit, *d, s; int i; UWORD n;
        if (*w++ != SYNC || *w == SYNC) continue;
        p = (ULONG *)w; h = dec(p); n = h >> 8 & 0xff;
        if (h >> 16 != (0xff00 | track) || n >= u->secs || dec(p + 10) != sum(p, 10)) continue;
        bit = 1UL << n; if (u->valid & bit) { w += 540; continue; }
        d = (ULONG *)(u->data + ((ULONG)n << 9)); s = join(p + 14, d);
        if (((s >> 1 ^ s) & M55) != dec(p + 12)) { u->err = TDERR_BadSecSum; continue; }
        d = (ULONG *)(u->data + ((ULONG)u->secs << 9) + (n << 4)); for (i = 0; i < 4; i++) d[i] = (p[2 + i] & M55) << 1 | (p[6 + i] & M55);
        u->valid |= bit; w += 540;
    }
}
/* memory for this kind of disk; only the size a disk needs, once one is read or written */
static UBYTE buffers(struct Unit1 *u)
{
    struct Dev *d = u->dev; ULONG raw = u->secs * SECRAW, data = u->secs * (512 + 16);
    raw += u->secs == 22 ? SECRAW + 2 * GAP : SECRAW + GAP;
    if (d->rawsize < raw) { UBYTE *p = AllocMem(raw, MEMF_CHIP); if (!p) return TDERR_NoMem; if (d->raw) FreeMem(d->raw, d->rawsize); d->raw = p; d->rawsize = raw; }
    if (u->datasize < data) { UBYTE *p = AllocMem(data, MEMF_PUBLIC); if (!p) return TDERR_NoMem; if (u->data) FreeMem(u->data, u->datasize); u->data = p; u->datasize = data; }
    return 0;
}
/* until the wanted sectors are there. The first try is one turn of the disk and a bit, for drives and disks 3 % off; the others take a sector more, as 3.1 does */
static UBYTE readtrack(struct Unit1 *u, ULONG want)
{
    UBYTE e, *raw; int i; ULONG len;
    if ((e = get(u)) || (e = buffers(u))) goto end;
    motor(u, 1, 0); if ((e = seek(u, u->track))) goto end;
    raw = u->dev->raw; u->err = TDERR_NoSecHdr;
    for (i = 0; i <= P(u)->tdu_RetryCnt; i++) {
        if (i && !(i & 3)) { P(u)->tdu_CurrTrk = UNKNOWN; if ((e = seek(u, u->track))) goto end; }
        if (!(pra & CIAF_DSKCHANGE)) { look(u); e = TDERR_DiskChanged; goto end; }
        len = i ? 14716 : 13120; if (u->secs == 22) len += len;
        if (!(e = dma(u, raw, len, 0, IOTDF_WORDSYNC))) decode(u, (UWORD *)raw, (UWORD *)(raw + len), u->track);
        if (!(want & ~u->valid)) { e = 0; goto end; }
    }
    e = u->err;
end: give(u); return e;
}
/* ---- writing ---- */
static ULONG spread(ULONG *o, const ULONG *s, int n, int gap) { ULONG x = 0; while (--n >= 0) { ULONG v = *s++, a = v >> 1 & M55, b = v & M55; x ^= a ^ b; o[gap] = b; *o++ = a; } return x; }
static ULONG get4(const UBYTE *p) { return (ULONG)p[0] << 24 | (ULONG)p[1] << 16 | p[2] << 8 | p[3]; }
/* one track into the raw buffer: the gap, the sectors, two words more because the controller loses the last bits */
static ULONG encode(struct Unit1 *u, UWORD track, UBYTE *data, UBYTE *label)
{
    ULONG *o = (ULONG *)u->dev->raw, prev = 0, sync = (ULONG)SYNC << 16 | SYNC; int i, s, n = (u->secs == 22 ? 2 * GAP : GAP) / 4;
    while (--n >= 0) *o++ = 0xaaaaaaaa;
    for (s = 0; s < u->secs; s++, data += 512) {
        ULONG h = 0xff000000 | (ULONG)track << 16 | s << 8 | (u->secs - s), buf[4], x, *start = o, *p;
        o[0] = 0; o[1] = sync; x = spread(o + 2, &h, 1, 1);
        for (i = 0; i < 4; i++) buf[i] = label ? get4(label + (s << 4) + (i << 2)) : 0;
        x ^= spread(o + 4, buf, 4, 4); spread(o + 12, &x, 1, 1);
        if ((ULONG)data & 1) { x = 0; for (i = 0; i < 128; i++) { h = get4(data + (i << 2)); x ^= spread(o + 16 + i, &h, 1, 128); } } else x = spread(o + 16, (ULONG *)data, 128, 128);
        spread(o + 14, &x, 1, 1); o += 272;
        /* a clock bit between two zeros */
        for (p = start; p < o; p++) { ULONG v = *p, c; if (v == sync) { prev = 1; continue; } c = (v << 1 | v >> 1) ^ 0xaaaaaaaa; if (prev) c &= 0x7fffffff; *p = v | c; prev = v & 1; }
    }
    *o++ = prev ? 0x2aaaaaaa : 0xaaaaaaaa;
    return (UBYTE *)o - u->dev->raw;
}
/* the drive is ours: may it be written to? */
static UBYTE writable(struct Unit1 *u) { return pra & CIAF_DSKPROT ? 0 : TDERR_WriteProt; }
static UBYTE writetrack(struct Unit1 *u, UWORD track, UBYTE *data, UBYTE *label)
{
    UBYTE e; if (!(e = get(u)) && !(e = writable(u)) && !(e = buffers(u))) { motor(u, 1, 1); if (!(e = seek(u, track))) { ULONG n = encode(u, track, data, label); e = pra & CIAF_DSKCHANGE ? dma(u, u->dev->raw, n, 1, 0) : TDERR_DiskChanged; } }
    give(u); return e;
}
static UBYTE flush(struct Unit1 *u)
{
    UBYTE e; if (u->lost) { u->lost = 0; return TDERR_DiskChanged; }
    if (!u->dirty) return 0;
    if (!(e = writetrack(u, u->track, u->data, u->data + ((ULONG)u->secs << 9)))) u->dirty = 0;
    if (e == TDERR_DiskChanged) u->lost = 0;
    return e;
}

/* ---- requests ---- */
static void copylabel(UBYTE *to, const UBYTE *from) { int i; for (i = 0; i < 16; i++) *to++ = from ? *from++ : 0; }
static UBYTE transfer(struct Unit1 *u, struct IOExtTD *io, int writing)
{
    ULONG off = IO(io)->io_Offset, len = IO(io)->io_Length, total = (ULONG)u->tracks * u->secs; UBYTE *p = IO(io)->io_Data, *lab = IO(io)->io_Command & TDF_EXTCOM ? io->iotd_SecLabel : 0, e;
    IO(io)->io_Actual = 0; if ((off | len) & 511 || (off >>= 9) > total || (len >>= 9) > total - off) return IOERR_BADLENGTH;
    if (!u->in) return TDERR_DiskChanged;
    while (len) {
        UWORD track = (UWORD)off / u->secs, s = (UWORD)off % u->secs; int n = u->secs - s, i; ULONG mask; UBYTE *d, *l;
        if ((ULONG)n > len) n = len;
        mask = ((1UL << n) - 1) << s; e = 0;
        if (track != u->track) { if ((e = flush(u))) return e; forget(u); if (!u->data || u->datasize < (ULONG)u->secs * 528) { get(u); e = buffers(u); give(u); if (e) return e; } u->track = track; }
        if (writing) {
            if (!u->dirty) { if (!(e = get(u))) e = writable(u); give(u); if (e) return e; }
            if (mask != u->all && u->valid != u->all && (e = readtrack(u, u->all))) return e == TDERR_BadSecSum ? TDERR_NotSpecified : e;
        } else if (mask & ~u->valid) { e = readtrack(u, mask); if (e && !(u->valid >> s & 1)) return e; }
        d = u->data + ((ULONG)s << 9); l = u->data + ((ULONG)u->secs << 9) + (s << 4);
        if (e) { for (i = 0; i < n && u->valid >> (s + i) & 1; i++) ; n = i; }
        if (writing) CopyMem(p, d, (ULONG)n << 9); else CopyMem(d, p, (ULONG)n << 9);
        for (i = 0; i < n; i++, l += 16) { if (writing) { if (lab || !(u->valid >> (s + i) & 1)) copylabel(l, lab); } else if (lab) copylabel(lab, l); if (lab) lab += 16; }
        if (writing) { u->valid |= mask; u->dirty = 1; }
        p += (ULONG)n << 9; IO(io)->io_Actual += (ULONG)n << 9; off += n; len -= n; if (e) return e;
    }
    return 0;
}
static UBYTE format(struct Unit1 *u, struct IOExtTD *io)
{
    ULONG off = IO(io)->io_Offset, len = IO(io)->io_Length, total = (ULONG)u->tracks * u->secs; UBYTE *p = IO(io)->io_Data, *lab = IO(io)->io_Command & TDF_EXTCOM ? io->iotd_SecLabel : 0, e; UWORD t;
    if ((off | len) & 511 || (off >>= 9) >= total || (len >>= 9) > total - off || (UWORD)off % u->secs || (UWORD)len % u->secs) return IOERR_BADLENGTH;
    if (!u->in) return TDERR_DiskChanged;
    for (t = (UWORD)off / u->secs; len; len -= u->secs, t++) {
        if (t == u->track) forget(u); else if ((e = flush(u))) return e;
        if ((e = writetrack(u, t, p, lab))) return e;
        p += (ULONG)u->secs << 9; if (lab) lab += u->secs << 4;
    }
    return 0;
}
static UBYTE rawio(struct Unit1 *u, struct IOStdReq *io, int writing)
{
    ULONG len = io->io_Length & ~1; UBYTE *p = io->io_Data, *b = p, e;
    if (io->io_Offset >= u->tracks || io->io_Length > 32767) return IOERR_BADLENGTH;
    if (!u->in) return TDERR_DiskChanged;
    if ((e = flush(u))) return e;
    if (writing && io->io_Offset == u->track) forget(u);
    /* memory the controller cannot reach: 3.1 writes somewhere into chip memory then */
    if (len && ((ULONG)p & 1 || !(TypeOfMem(p) & MEMF_CHIP))) { if (!(b = AllocMem(len, MEMF_CHIP))) return TDERR_NoMem; if (writing) CopyMem(p, b, len); }
    if (!(e = get(u)) && (!writing || !(e = writable(u)))) { motor(u, 1, writing); if (!(e = seek(u, io->io_Offset))) e = dma(u, b, len, writing, io->io_Flags); }
    give(u); if (b != p) { if (!writing && !e) CopyMem(b, p, len); FreeMem(b, len); }
    return e;
}
static void geometry(struct Unit1 *u, struct DriveGeometry *g)
{
    UWORD c = u->tracks >> 1; g->dg_SectorSize = 512; g->dg_TotalSectors = (ULONG)u->tracks * u->secs; g->dg_Cylinders = c; g->dg_CylSectors = u->secs * 2; g->dg_Heads = 2; g->dg_TrackSectors = u->secs;
    g->dg_BufMemType = MEMF_PUBLIC; g->dg_DeviceType = DG_DIRECT_ACCESS; g->dg_Flags = DGF_REMOVABLE; g->dg_Reserved = 0;
}
static int atonce(struct Unit1 *u, struct IOExtTD *io);
static void reply(struct IOExtTD *io) { if (!(IO(io)->io_Flags & IOF_QUICK)) ReplyMsg((struct Message *)io); }
static int old(struct Unit1 *u, struct IOExtTD *io) { if (!(IO(io)->io_Command & TDF_EXTCOM) || io->iotd_Count >= P(u)->tdu_Counter) return 0; IO(io)->io_Error = TDERR_DiskChanged; return 1; }
static void perform(struct Unit1 *u, struct IOExtTD *io)
{
    UBYTE e = 0;
    if (!old(u, io)) {
        switch (IO(io)->io_Command & ~TDF_EXTCOM) {
        case TD_CHANGESTATE: case TD_CHANGENUM: atonce(u, io); reply(io); return;        /* came before this task had looked: the ROM's boot code is that quick */
        case CMD_READ: e = transfer(u, io, 0); break;
        case CMD_WRITE: e = transfer(u, io, 1); break;
        case CMD_UPDATE: e = flush(u); break;
        case CMD_CLEAR: forget(u); u->lost = 0; break;
        case CMD_STOP: u->stopped = 1; break;
        case TD_MOTOR: { int on = IO(io)->io_Length != 0, was = u->motor; if (on != was) { get(u); motor(u, on, 0); give(u); } IO(io)->io_Actual = was ? 0xff : 0; break; }
        case TD_SEEK: { ULONG o = IO(io)->io_Offset; if (o & 511 || (o >>= 9) > (ULONG)u->tracks * u->secs) e = IOERR_BADLENGTH; else { get(u); e = seek(u, (UWORD)o / u->secs); give(u); } break; }
        case TD_FORMAT: e = format(u, io); break;
        case TD_PROTSTATUS: if (!u->in) e = TDERR_DiskChanged; else { if (!(e = get(u))) IO(io)->io_Actual = writable(u) ? 0xff : 0; give(u); } break;
        case TD_RAWREAD: e = rawio(u, IO(io), 0); break;
        case TD_RAWWRITE: e = rawio(u, IO(io), 1); break;
        case TD_GETGEOMETRY: geometry(u, IO(io)->io_Data); break;
        default: e = IOERR_NOCMD;
        }
        IO(io)->io_Error = e;
    }
    reply(io);
}
/* what is answered at once, by the caller; also from an interrupt. 0: not one of these, 2: the request stays with us */
static int atonce(struct Unit1 *u, struct IOExtTD *io)
{
    UWORD c = IO(io)->io_Command & ~TDF_EXTCOM;
    switch (c) {
    case TD_CHANGESTATE: case TD_CHANGENUM: if (!u->started) return 0;         /* the task has not looked yet */
    case CMD_RESET: case CMD_FLUSH: case CMD_START: case TD_REMOVE: case TD_GETDRIVETYPE: case TD_GETNUMTRACKS: case TD_ADDCHANGEINT: case TD_REMCHANGEINT: break;
    default: return 0;
    }
    if (IO(io)->io_Flags & IOF_QUICK || c == TD_REMCHANGEINT) IO(io)->io_Flags |= 0x80;        /* 3.1 marks them so */
    if (old(u, io)) return 1;
    switch (c) {
    case CMD_START: u->stopped = 0; Signal(u->me, SF_UNIT); break;
    case TD_REMOVE: u->removeint = IO(io)->io_Data; break;
    case TD_CHANGENUM: IO(io)->io_Actual = P(u)->tdu_Counter; break;
    case TD_CHANGESTATE: IO(io)->io_Actual = u->in ? 0 : 0xff; break;
    case TD_GETDRIVETYPE: IO(io)->io_Actual = u->type; break;
    case TD_GETNUMTRACKS: IO(io)->io_Actual = u->tracks; break;
    case TD_ADDCHANGEINT: IO(io)->io_Flags &= ~IOF_QUICK; Disable(); AddTail(&u->ints, (struct Node *)io); Enable(); return 2;
    case TD_REMCHANGEINT: { struct Node *n; Disable(); for (n = u->ints.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == (struct Node *)io || (IO(io)->io_Data && ((struct IOStdReq *)n)->io_Data == IO(io)->io_Data)) { Remove(n); break; } Enable(); break; }
    default: IO(io)->io_Error = IOERR_NOCMD;
    }
    return 1;
}
void td_begin(register struct IOExtTD *io REG(a1))
{
    struct Unit1 *u = (struct Unit1 *)IO(io)->io_Unit; int r;
    IO(io)->io_Error = 0; IO(io)->io_Message.mn_Node.ln_Type = NT_MESSAGE;
    r = atonce(u, io); if (r == 2) return;
    if (r) { reply(io); return; }
    IO(io)->io_Flags &= ~IOF_QUICK; PutMsg((struct MsgPort *)u, (struct Message *)io);
}
void td_task(struct Unit1 *u)
{
    struct IOExtTD *io;
    get(u);
    /* DF0: is always said to be there, the drive inside an Amiga need not have a number. Without a drive no line is pulled low: that looks like a disk nobody can read (DF0:???? on the Workbench), but
     * the heads never get to track 0 either. Then it is a drive without a disk */
    if (u->in && calibrate(u)) { u->none = 1; u->in = 0; }
    if (u->in && !P(u)->tdu_Counter) identify(u); if (!u->in) look(u); give(u);
    u->started = 1; tsend(&u->poll, POLL);
    for (;;) {
        while (!u->stopped && (io = (APTR)GetMsg((struct MsgPort *)u))) perform(u, io);
        if (CheckIO((APTR)&u->poll)) { WaitIO((APTR)&u->poll); get(u); if (!u->in) look(u); give(u); tsend(&u->poll, POLL); }
        else Wait(SF_UNIT | SF_PRIV);
    }
}

static struct Unit1 *make(struct Dev *d, int n, ULONG id)
{
    struct Unit1 *u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR); struct TDU_PublicUnit *p = P(u); struct MsgPort *m = &u->priv; struct Task *t = &u->task; ULONG *sp;
    if (!u) return 0;
    u->dev = d; u->me = t; u->num = n; u->port = 0xff; u->in = 1; u->track = UNKNOWN; u->tracks = 160; u->secs = 11; u->type = DRIVE3_5;
    p->tdu_Comp01Track = 80; p->tdu_Comp10Track = p->tdu_Comp11Track = p->tdu_CurrTrk = UNKNOWN; p->tdu_StepDelay = 3000; p->tdu_SettleDelay = 15000; p->tdu_RetryCnt = 10; p->tdu_CalibrateDelay = 4000; p->tdu_PostWriteDelay = 3000; p->tdu_SideSelectDelay = 1500;
    if (id == DRT_37422D2S) { u->type = DRIVE5_25; u->tracks = 80; p->tdu_Comp01Track = 40; p->tdu_StepDelay = 6000; p->tdu_CalibrateDelay = 8000; }
    if (id == DRT_150RPM) { u->type = DRIVE3_5_150RPM; u->secs = 22; }
    u->all = (1UL << u->secs) - 1;
    p->tdu_Unit.unit_MsgPort.mp_Node.ln_Type = m->mp_Node.ln_Type = NT_MSGPORT; p->tdu_Unit.unit_MsgPort.mp_Node.ln_Name = (char *)td_name;
    p->tdu_Unit.unit_MsgPort.mp_SigTask = m->mp_SigTask = t; p->tdu_Unit.unit_MsgPort.mp_SigBit = 9; m->mp_SigBit = 8;
    newlist(&p->tdu_Unit.unit_MsgPort.mp_MsgList); newlist(&m->mp_MsgList); newlist(&u->ints);
    u->delay = d->micro; u->poll = d->vblank; u->delay.tr_node.io_Message.mn_ReplyPort = u->poll.tr_node.io_Message.mn_ReplyPort = u->dru.dru_Message.mn_ReplyPort = m;
    u->dru.dru_Message.mn_Node.ln_Name = (char *)td_name; u->dru.dru_DiscBlock.is_Data = t; u->dru.dru_DiscBlock.is_Code = td_block; u->dru.dru_DiscSync.is_Code = td_none; u->dru.dru_Index.is_Data = &u->lower; u->dru.dru_Index.is_Code = td_index;
    t->tc_Node.ln_Type = NT_TASK; t->tc_Node.ln_Pri = 5; t->tc_Node.ln_Name = (char *)td_name; t->tc_SPLower = u->stack; t->tc_SPUpper = u->stack + STACK / 4; newlist(&t->tc_MemEntry);
    sp = u->stack + STACK / 4; *--sp = (ULONG)u; t->tc_SPReg = sp; d->unit[n] = u;
    AddTask(t, td_start, 0); return u;
}
void td_open(register ULONG n REG(d0), register ULONG flags REG(d1), register struct IOExtTD *io REG(a1), register struct Dev *d REG(a6))
{
    struct Unit1 *u; ULONG id; BYTE e = TDERR_BadUnitNum;
    if (n > 3) goto bad;
    if (!(u = d->unit[n])) {
        id = rcall(d->disk, DR_GETUNITID, n, 0); e = TDERR_BadDriveType;
        if (id != DRT_AMIGA && id != DRT_150RPM && (id != DRT_37422D2S || !(flags & TDF_ALLOW_NON_3_5))) goto bad;
        e = TDERR_DriveInUse; if (!rcall(d->disk, DR_ALLOCUNIT, n, 0)) goto bad;
        e = TDERR_NoMem; if (!(u = make(d, n, id))) { rcall(d->disk, DR_FREEUNIT, n, 0); goto bad; }
    } else { e = TDERR_BadDriveType; if (u->type == DRIVE5_25 && !(flags & TDF_ALLOW_NON_3_5)) goto bad; }
    d->lib.lib_OpenCnt++; P(u)->tdu_Unit.unit_OpenCnt++; IO(io)->io_Unit = (struct Unit *)u; IO(io)->io_Error = 0; IO(io)->io_Message.mn_Node.ln_Type = NT_REPLYMSG; return;
bad: IO(io)->io_Error = e; IO(io)->io_Device = 0; IO(io)->io_Unit = (APTR)-1;
}
ULONG td_close(register struct IOExtTD *io REG(a1), register struct Dev *d REG(a6))
{
    IO(io)->io_Unit->unit_OpenCnt--; d->lib.lib_OpenCnt--; IO(io)->io_Device = (APTR)-1; IO(io)->io_Unit = (APTR)-1; return 0;
}
struct Dev *td_init(register struct Dev *d REG(d0))
{
    d->lib.lib_Node.ln_Type = NT_DEVICE; d->lib.lib_Node.ln_Name = (char *)td_name; d->lib.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED; d->lib.lib_Version = 40; d->lib.lib_Revision = 100; d->lib.lib_IdString = (APTR)td_id;
    d->disk = OpenResource(DISKNAME); d->cia = OpenResource("ciab.resource");
    if (!d->disk || !d->cia || OpenDevice("timer.device", UNIT_MICROHZ, (APTR)&d->micro, 0) || OpenDevice("timer.device", UNIT_VBLANK, (APTR)&d->vblank, 0)) return 0;
    return d;
}
