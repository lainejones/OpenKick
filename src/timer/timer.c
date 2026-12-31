/* SPDX-License-Identifier: MPL-2.0 */
/* timer.device for OpenKick. Written from the NDK headers, the autodocs, the hardware manual's chapter on the 8520 and tests against the original; docs/timer.md.
 *
 * Timer B of CIA-A runs all the time and is the clock: it counts E clock ticks down, gives an interrupt below zero and starts again from its latch, 65536 ticks (92 ms).
 * One such run is called a span here. The time is the time at the start of the span and what was counted since. If a request is due before the span ends, a shorter
 * one is started that ends just then; the latch is back at 65536 at once, so that interrupts may stay off for 92 ms at any moment without the clock losing
 * time. The ticks between the last look at the counter and its new start are known, so starting anew does not make the clock drift.
 *
 * Interrupts are never off for long: a serial port at 115200 baud wants its byte fetched within 87 us. So one request at a time, and no arithmetic with system time
 * in there: system time is kept for some moment in the past (base), and what came since is added outside. tests/irqlat.c measures it. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <devices/timer.h>
#include <hardware/custom.h>
#include <hardware/cia.h>
#include <hardware/intbits.h>
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define cia ((volatile struct CIA *)0xbfe001)
#define hw ((volatile struct Custom *)0xdff000)
#define LONGEST 65536
#define NEAR 100                        /* ticks: closer to the end of a span nothing is changed any more */
#define LEAST 40                        /* a span is not made shorter: its latch must be back at 65536 before it ends */

typedef struct { ULONG hi, lo; } T64;
struct Dev {
    struct Library lib;
    UWORD set;                          /* system time was set */
    struct ExecBase *sys;
    struct Library *res;                /* ciaa.resource */
    struct Interrupt tb, vb, held;      /* held: the alarm, see t_init */
    struct MinList ticks;               /* requests by E clock: tr_time holds the moment */
    struct MinList pictures;            /* the same, answered at a vertical blank */
    struct MinList until;               /* UNIT_WAITUNTIL: tr_time is system time */
    T64 now;                            /* E clock at the start of the span */
    struct timeval time;                /* system time at base */
    ULONG loadtime;                     /* twice the ticks from the last look at the counter to its new start, less the pace: measured, chips differ */
    ULONG part;                         /* and what is less than a microsecond, in 1/2^32 */
    struct timeval last;                /* what GetSysTime gave last: never the same twice */
    ULONG span;                         /* ticks in the present span; the next one has LONGEST */
    UBYTE probe, tod;                   /* 50 or 60 Hz: still to be found out; the mains clock at the start */
    ULONG seen;                         /* the most that passed() has given in this span */
    ULONG freq;
    ULONG us;                           /* a tick is 1 + us/2^32 microseconds */
    ULONG tick;                         /* a microsecond is tick/2^32 ticks */
    T64 base;                           /* E clock when it was time; at most some seconds ago */
    ULONG gen;                          /* how often system time was set */
    UWORD quiet;                        /* vertical blanks since the clock's last interrupt */
};
__asm("DEVSIZE = 214\n");
const char size_check[sizeof(struct Dev) == 214 ? 1 : -1] __attribute__((unused, section(".text")));

#define SysBase d->sys
extern const char t_name[], t_id[];
extern void t_vbserver(void);

#define T(io) (*(T64 *)&(io)->tr_time)
#define NODE(io) ((struct Node *)(io))
static void newlist(struct MinList *l) { l->mlh_Head = (APTR)&l->mlh_Tail; l->mlh_Tail = 0; l->mlh_TailPred = (APTR)l; }
static struct timerequest *first(struct MinList *l) { return l->mlh_Head->mln_Succ ? (struct timerequest *)l->mlh_Head : 0; }

/* cia.resource, called by hand: AbleICR -18, SetICR -24, AddICRVector -6 */
static UBYTE seticr(struct Dev *d, UBYTE mask)
{
    register ULONG d0 REG(d0) = mask; register APTR a6 REG(a6) = d->res;
    __asm volatile("jsr a6@(-24:W)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory");
    return d0;
}
static UBYTE ableicr(struct Dev *d, UBYTE mask)
{
    register ULONG d0 REG(d0) = mask; register APTR a6 REG(a6) = d->res;
    __asm volatile("jsr a6@(-18:W)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory");
    return d0;
}
static struct Interrupt *addicr(struct Dev *d, int bit, struct Interrupt *irq)
{
    register ULONG d0 REG(d0) = bit; register APTR a1 REG(a1) = irq; register APTR a6 REG(a6) = d->res;
    __asm volatile("jsr a6@(-6:W)" : "+r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory");
    return (struct Interrupt *)d0;
}

static void remicr(struct Dev *d, int bit, struct Interrupt *irq)
{
    register ULONG d0 REG(d0) = bit; register APTR a1 REG(a1) = irq; register APTR a6 REG(a6) = d->res;
    __asm volatile("jsr a6@(-12:W)" : "+r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory");
}

/* ---- numbers. Only 16 bit multiplications: the 68000 has no others, and the 68060 has no 64 bit results */

static void add64(T64 *a, ULONG hi, ULONG lo) { a->lo += lo; if (a->lo < lo) a->hi++; a->hi += hi; }
static ULONG mulu(UWORD a, UWORD b) { ULONG r = a; __asm("mulu.w %1,%0" : "+d"(r) : "d"(b) : "cc"); return r; }
static T64 mul(ULONG a, ULONG b)
{
    UWORD ah = a >> 16, al = a, bh = b >> 16, bl = b; T64 r; ULONG m1 = mulu(ah, bl), m2 = mulu(al, bh);
    r.hi = mulu(ah, bh); r.lo = mulu(al, bl);
    add64(&r, m1 >> 16, m1 << 16); add64(&r, m2 >> 16, m2 << 16);
    return r;
}
static int less(const T64 *a, const T64 *b) { return a->hi < b->hi || (a->hi == b->hi && a->lo < b->lo); }        /* struct timeval as well */
/* (rest * 2^32) / by, rest < by */
static ULONG fraction(ULONG rest, ULONG by)
{
    ULONG q = 0; int i;
    for (i = 0; i < 32; i++) { rest <<= 1; q <<= 1; if (rest >= by) { rest -= by; q |= 1; } }
    return q;
}
/* t + n ticks; n at most a few spans */
static void later(struct Dev *d, struct timeval *t, ULONG *part, ULONG n)
{
    T64 r;
    if (n >> 16) r = mul(n, d->us);
    else { ULONG m = mulu(n, d->us >> 16), l = mulu(n, d->us); r.lo = (m << 16) + l; r.hi = (m >> 16) + (r.lo < l); }
    *part += r.lo; if (*part < r.lo) r.hi++;
    t->tv_micro += n + r.hi;
    while (t->tv_micro >= 1000000) { t->tv_micro -= 1000000; t->tv_secs++; }
}

/* Enable(), and time for what has waited: Paula needs a moment to say so, and a Disable() directly after it would be sooner. Two reads of a chip register are enough */
static void gap(struct Dev *d) { Enable(); (void)hw->vposr; (void)hw->vposr; }

/* ---- the timer. With interrupts off: count to passed, done, restart */

static UWORD count(void)
{
    UBYTE h, l;
    do { h = cia->ciatbhi; l = cia->ciatblo; } while (h != cia->ciatbhi);
    return h << 8 | l;
}
static int over(struct Dev *d) { return seticr(d, 0) & CIAICRF_TB; }
/* ticks since the start of the span. It may have ended already, with the interrupt still to come: cia.resource knows that, except in the short time when it
 * has begun to answer and has not called t_tick yet. Then the count is above one seen before. */
static ULONG passed(struct Dev *d)
{
    ULONG c = count(), n;
    /* directly after the end the chip has not told Paula yet: look twice */
    if (c + 8 > d->span) c = count();
    if (c < d->span && (!(hw->intreqr & INTF_PORTS) || !over(d))) {     /* the first is quick, and nearly always enough */
        n = d->span - 1 - c;
        if (n >= d->seen) return d->seen = n;
    }
    return d->span + LONGEST - 1 - count();
}
/* system time now; answers how often it had been set by then */
static ULONG clock(struct Dev *d, struct timeval *t)
{
    ULONG part, n, gen;
    Disable(); n = d->now.lo + passed(d) - d->base.lo; *t = d->time; part = d->part; gen = d->gen; Enable();
    later(d, t, &part, n);
    return gen;
}

static void done(struct Dev *d, struct timerequest *io)
{
    Remove(NODE(io));
    io->tr_time.tv_secs = io->tr_time.tv_micro = 0; io->tr_node.io_Error = 0;
    ReplyMsg((struct Message *)io);
}
/* entry.S: the last look at the counter and the load strobe. Low byte: the counter. High byte: the pace, how many ticks look, write and look take just now */
extern ULONG t_strobe(register ULONG cr REG(d0), register volatile UBYTE *lo REG(a0), register volatile UBYTE *crb REG(a1));
#define strobe(cr) t_strobe(cr, &cia->ciatblo, &cia->ciacrb)
/* both low bytes, always the same number of ticks apart; B minus A. One function and twice, to be the same from the cache or without: two copies of it were a tick apart on a 68EC020 */
static __attribute__((noinline)) UBYTE apart(void)
{
    UBYTE x, y; WORD n = 1;
    __asm volatile("1: move.b (%3),%0\n	move.b (%4),%1\n	dbra %2,1b" : "=&d"(x), "=&d"(y), "+d"(n) : "a"(&cia->ciatalo), "a"(&cia->ciatblo) : "cc", "memory");
    return y - x;
}
/* how many ticks does a new start take? Timer A, which nobody has yet, runs beside B; B is started anew, and what it is off by then says it */
static ULONG measure(struct Dev *d)
{
    UBYTE cra = cia->ciacra & 0xc0, crb = (cia->ciacrb & 0x80) | CIACRBF_START, best = 24; int i; ULONG was, l;
    if (addicr(d, CIAICRB_TA, &d->vb)) return 4;                        /* it is taken: the usual value */
    seticr(d, CIAICRF_TA);                                 /* and it does not get to its end in here */
    cia->ciatalo = cia->ciatahi = cia->ciatblo = cia->ciatbhi = 255;
    cia->ciacra = cra | CIACRAF_LOAD | CIACRAF_START; cia->ciacrb = crb | CIACRBF_LOAD;
    for (i = 0; i < 4; i++) {
        UBYTE n;
        count(); was = apart(); l = strobe(crb | CIACRBF_LOAD);         /* B was at l; without the strobe it would still be was ahead of A */
        n = 2 * (UBYTE)(apart() - was - (UBYTE)(255 - l)) - (l >> 8);                           /* started anew at 255 instead: that much ahead, and the time it took */
        if (n && n < best) best = n;                                    /* something may come between, but never less than it takes */
    }
    cia->ciacra = cra;
    remicr(d, CIAICRB_TA, &d->vb);
    seticr(d, CIAICRF_TA);
    return best;
}
/* a new span from now on, wait ticks long; gone of the present one are over, counted just now (less than 256 ticks ago, and its end is far) */
static void restart(struct Dev *d, ULONG gone, ULONG wait)
{
    UWORD c, c2 = d->span - 1 - gone; UBYTE cr; ULONG l;
    if (wait < LEAST) wait = LEAST;
    cr = (cia->ciacrb & 0x80) | CIACRBF_LOAD | CIACRBF_START;
    cia->ciatblo = wait - 1; cia->ciatbhi = (wait - 1) >> 8;            /* used at the next start only */
    l = strobe(cr);
    cia->ciatblo = 255; cia->ciatbhi = 255;             /* the next start is with 65536 again */
    c = (c2 & 0xff00) | (UBYTE)l; if (c > c2) c -= 256;
    l = d->span - 1 - c + ((d->loadtime + (l >> 8) + 1) >> 1);
    if ((d->now.lo += l) < l) d->now.hi++;
    d->span = wait; d->seen = 0;
}
/* answers what is due, and sees to it that there is an interrupt for the next one. Any time, from anywhere */
static void look(struct Dev *d)
{
    struct timerequest *io; ULONG gone, hi, lo; int more;
    do {
        Disable();
        more = 0;
        if ((io = first(&d->ticks))) {
            lo = T(io).lo - d->now.lo; hi = T(io).hi - d->now.hi - (T(io).lo < d->now.lo);      /* from the start of the span */
            gone = passed(d);
            if ((LONG)hi < 0 || (!hi && lo <= gone)) { done(d, io); more = 1; }
            else if (!hi && gone + NEAR < d->span && lo < d->span - NEAR) restart(d, gone, lo - gone);      /* near the end: the interrupt looks again */
        }
        gap(d);
    } while (more);
}
static void t_held(void) { }
static void t_tick(register struct Dev *d REG(a1))
{
    ULONG n, part, gen; struct timeval t;
    Disable();
    seticr(d, CIAICRF_TB);                              /* the resource still has it on its list */
    add64(&d->now, 0, d->span);
    d->span = LONGEST; d->seen = 0; d->quiet = 0;
    gap(d);
    look(d);
    if (d->probe && d->now.lo > d->freq) {              /* a good second after the start: is the mains clock 50 or 60 Hz? */
        n = (UBYTE)(cia->ciatodlow - d->tod);           /* in d->now.lo ticks */
        d->probe = 0;
        if (n > 40) SysBase->PowerSupplyFrequency = mulu(n, d->freq >> 5) > mulu(55, d->now.lo >> 5) ? 60 : 50;
    }
    Disable(); n = d->now.lo - d->base.lo; t = d->time; part = d->part; gen = d->gen; Enable();
    if (n >> 20) {                                      /* base comes along, every 1.5 s */
        later(d, &t, &part, n);
        Disable();
        if (gen == d->gen) { d->time = t; d->part = part; add64(&d->base, 0, n); }
        Enable();
    }
}
void t_vblank(register struct Dev *d REG(a1))
{
    struct timerequest *io; T64 now; struct timeval t; ULONG gen; int more;
    if (++d->quiet > 12) {                              /* one comes every 92 ms at least. The chip has lost it: a game had the machine, see t_init. What the resource says is on is on again */
        d->quiet = 0;
        Disable();
        if (!(cia->ciacrb & CIACRBF_START)) cia->ciacrb = (cia->ciacrb & 0x80) | CIACRBF_START;
        ableicr(d, 0x80 | ableicr(d, 0));
        Enable();
    }
    if (first(&d->pictures)) {
        Disable(); now = d->now; add64(&now, 0, passed(d)); gap(d);
        do {
            Disable();
            if ((more = (io = first(&d->pictures)) && !less(&now, &T(io)))) done(d, io);
            gap(d);
        } while (more);
    }
    if (first(&d->until)) {
        gen = clock(d, &t);
        do {
            Disable();
            if ((more = (io = first(&d->until)) && gen == d->gen && !less((T64 *)&t, &T(io)))) done(d, io);
            gap(d);
        } while (more);
    }
}

/* ---- the device */

struct Library *t_init(register struct Dev *d REG(d0), register struct ExecBase *sys REG(a6))
{
    struct Library *res;
    d->sys = sys;
    if (!(res = OpenResource("ciaa.resource"))) return 0;
    d->res = res;
    d->lib.lib_Node.ln_Type = NT_DEVICE; d->lib.lib_Node.ln_Name = (char *)t_name; d->lib.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    d->lib.lib_Version = 40; d->lib.lib_Revision = 103; d->lib.lib_IdString = (APTR)t_id;
    newlist(&d->ticks); newlist(&d->pictures); newlist(&d->until);
    /* Agnus and Alice say whether they are for NTSC; the A1000's says nothing, and graphics has counted its lines by now */
    d->freq = hw->vposr & 0x1000 || (!(hw->vposr & 0x2000) && SysBase->VBlankFrequency == 60) ? 715909 : 709379;
    sys->ex_EClockFrequency = d->freq;
    d->us = fraction(1000000 - d->freq, d->freq); d->tick = fraction(d->freq, 1000000);
    d->tb.is_Node.ln_Type = d->vb.is_Node.ln_Type = NT_INTERRUPT;
    d->tb.is_Node.ln_Name = d->vb.is_Node.ln_Name = (char *)t_name;
    d->tb.is_Data = d->vb.is_Data = d; d->tb.is_Code = (APTR)t_tick; d->vb.is_Code = t_vbserver;
    Disable();
    cia->ciacrb &= 0x80;                                /* stands still */
    if (addicr(d, CIAICRB_TB, &d->tb)) { Enable(); return 0; }
#ifdef NOW                                             /* test: the low half of the clock is about to be full */
    d->now.lo = NOW;
#endif
    d->loadtime = measure(d);
    cia->ciacrb &= 0x80;
    d->span = LONGEST; cia->ciatblo = cia->ciatbhi = 255;
    seticr(d, CIAICRF_TB);
    cia->ciacrb = (cia->ciacrb & 0x80) | CIACRBF_LOAD | CIACRBF_START;
    Enable();
    /* 3.1 holds the alarm, too, and has timer A's interrupt switched on, though anybody can have it; and that must be so: WHDLoad gives the chip its interrupts back as it finds them in
     * cia.resource, with two writes, the ones that are on and then the ones that are off. A real 8520 may forget the first of two writes that close together (tests/icrmask.c), but
     * less often with 8f and 10, which is what these two make of it. If it does, t_vblank helps */
    d->held.is_Data = d; d->held.is_Code = (APTR)t_held; d->held.is_Node = d->tb.is_Node;
    addicr(d, CIAICRB_ALRM, &d->held); ableicr(d, 0x80 | CIAICRF_TA);
    /* the counter of the mains clock stands still after a reset until its lowest byte is written. 3.1 starts it, too; the driver of the M-Tec AT 500 waits for it */
    Disable(); cia->ciacrb &= 0x7f; cia->ciatodhi = 0; cia->ciatodmid = 0; cia->ciatodlow = 0; Enable();
    d->probe = 1; d->tod = cia->ciatodlow; sys->PowerSupplyFrequency = d->freq == 709379 ? 50 : 60;
    AddIntServer(INTB_VERTB, &d->vb);
    return &d->lib;
}

static void setsystime(struct Dev *d, struct timeval *t);
/* the time from the battery clock, as soon as there is one */
static void battclock(struct Dev *d)
{
    register APTR a6 REG(a6) = OpenResource("battclock.resource"); register ULONG d0 REG(d0); struct timeval t;
    if (!a6) return;
    d->set = 1;
    __asm volatile("jsr a6@(-12:W)" : "=r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory");       /* ReadBattClock */
    if (!(t.tv_secs = d0)) return;
    t.tv_micro = 0;
    setsystime(d, &t);
}
LONG t_open(register ULONG unit REG(d0), register struct timerequest *io REG(a1), register struct Dev *d REG(a6))
{
    if (unit > UNIT_WAITECLOCK) { io->tr_node.io_Error = IOERR_OPENFAIL; return IOERR_OPENFAIL; }
    d->lib.lib_OpenCnt++;
    if (!d->set) battclock(d);
    io->tr_node.io_Device = (struct Device *)d; io->tr_node.io_Unit = (APTR)unit; io->tr_node.io_Error = 0;
    return 0;
}
ULONG t_close(register struct timerequest *io REG(a1), register struct Dev *d REG(a6))
{
    io->tr_node.io_Device = (APTR)-1; io->tr_node.io_Unit = (APTR)-1; d->lib.lib_OpenCnt--;
    return 0;
}

/* gives the time, and never the same twice */
void t_GetSysTime(register struct timeval *t REG(a0), register struct Dev *d REG(a6))
{
    struct timeval v; ULONG gen;
    for (;;) {
        gen = clock(d, &v);
        Disable();
        if (gen == d->gen) break;
        Enable();                                       /* set just now */
    }
    if (!less((T64 *)&d->last, (T64 *)&v)) { v = d->last; if (++v.tv_micro >= 1000000) { v.tv_micro = 0; v.tv_secs++; } }
    d->last = v;
    Enable();
    *t = v;
}
ULONG t_eclock(register T64 *e REG(a0), register struct Dev *d REG(a6))
{
    T64 v;
    Disable(); v = d->now; add64(&v, 0, passed(d)); Enable();
    *e = v;
    return d->freq;
}
__asm("	.text\n	.globl _t_ReadEClock\n_t_ReadEClock:\n	move.l a0,-(sp)\n	jsr _t_eclock\n	move.l (sp)+,a0\n	rts\n");

static void setsystime(struct Dev *d, struct timeval *t)
{
    struct timeval v = *t;
    while (v.tv_micro >= 1000000) { v.tv_micro -= 1000000; v.tv_secs++; }
    Disable();
    d->base = d->now; add64(&d->base, 0, passed(d));
    d->time = v; d->part = 0; d->last.tv_secs = d->last.tv_micro = 0; d->gen++;
    Enable();
}
static void insert(struct Dev *d, struct MinList *l, struct timerequest *io)
{
    struct MinNode *n = l->mlh_TailPred;                /* from behind: mostly the last */
    while (n->mln_Pred && less(&T(io), &T((struct timerequest *)n))) n = n->mln_Pred;
    Insert((struct List *)l, NODE(io), (struct Node *)n);
}

static int unlink(struct Dev *d, struct MinList *l, struct timerequest *io)
{
    struct MinNode *n;
    for (n = l->mlh_Head; n->mln_Succ; n = n->mln_Succ) if (n == (struct MinNode *)io) { Remove(NODE(io)); return 1; }
    return 0;
}
/* takes a request back that waits here; 0 if it does not */
static int takeout(struct Dev *d, struct timerequest *io)
{
    int r; struct MinList *l = &d->ticks;                      /* the three lists follow each other */
    do { Disable(); r = unlink(d, l, io); Enable(); } while (!r && l++ != &d->until);
    if (r) { io->tr_time.tv_secs = io->tr_time.tv_micro = 0; io->tr_node.io_Error = IOERR_ABORTED; }
    return r;
}

void t_beginio(register struct timerequest *io REG(a1), register struct Dev *d REG(a6))
{
    ULONG unit = (ULONG)io->tr_node.io_Unit; UBYTE quick = io->tr_node.io_Flags & IOF_QUICK, type = NODE(io)->ln_Type; T64 v; struct MsgPort *port = io->tr_node.io_Message.mn_ReplyPort; int next;
    /* sent again while it still waits here (pfs3aio 19.2 does that): it comes back as aborted, whatever the command is, and is not queued anew. As 3.1's.
     * Linked in twice, it would take others out of the list. A new request may say NT_MESSAGE as well, so this has to look */
    if (type == NT_MESSAGE && takeout(d, io)) { if (!quick) ReplyMsg((struct Message *)io); return; }
    NODE(io)->ln_Type = NT_MESSAGE; io->tr_node.io_Error = 0;
    switch (io->tr_node.io_Command) {
    case TR_ADDREQUEST:
        io->tr_node.io_Flags &= ~IOF_QUICK;
        /* finished, but its owner has not fetched it from the port and sends it again (pfs3aio 19.2 again): out of there first, or the port's list and ours become one, and
         * the owner's next GetMsg takes somebody else's request. 3.1's has this fault */
        if (type == NT_REPLYMSG && port) { Disable(); unlink(d, (struct MinList *)&port->mp_MsgList, io); Enable(); }
        if (unit == UNIT_WAITUNTIL) { Disable(); insert(d, &d->until, io); Enable(); return; }
        if (unit <= UNIT_VBLANK) {                      /* seconds and microseconds: ticks, never too few */
            T64 u = mul(io->tr_time.tv_micro, d->tick);
            v = mul(io->tr_time.tv_secs, d->freq);
            add64(&v, 0, u.hi); add64(&v, 0, 1);
        } else v = T(io);
        Disable();
        if (unit != UNIT_WAITECLOCK) { add64(&v, 0, passed(d)); add64(&v, d->now.hi, d->now.lo); }
        T(io) = v;
        if (unit == UNIT_VBLANK) insert(d, &d->pictures, io);
        else insert(d, &d->ticks, io);
        next = unit != UNIT_VBLANK && first(&d->ticks) == io;
        gap(d);
        if (next) look(d);
        return;
    case TR_GETSYSTIME: t_GetSysTime(&io->tr_time, d); break;
    case TR_SETSYSTIME: d->set = 1; setsystime(d, &io->tr_time); break;
    default: io->tr_node.io_Error = IOERR_NOCMD; io->tr_time.tv_secs = io->tr_time.tv_micro = 0;
    }
    if (!quick) ReplyMsg((struct Message *)io);
}

LONG t_abortio(register struct timerequest *io REG(a1), register struct Dev *d REG(a6))
{
    if (!takeout(d, io)) return -1;
    ReplyMsg((struct Message *)io);
    return 0;
}
