/* SPDX-License-Identifier: MPL-2.0 */
/* timcmp [SEED [odd]] - all that can be seen of timer.device, for comparing two ROMs (tests/timtest.py). Lines that begin with "~" hold measured times and are
   for reading. "odd": also units and commands that do not exist; not on a real machine with 3.1's. About 25 seconds. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <hardware/cia.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Device *TimerBase; static struct MsgPort *port; static struct timerequest *t[24]; static ULONG seed = 1, freq, bad;
static struct Unit *unit[5];
static ULONG R(ULONG n) { seed = seed * 1103515245UL + 12345; return (seed >> 12) % n; }
static ULONG us(void) { struct EClockVal e; ULONG f = ReadEClock(&e); return (ULONG)((((unsigned long long)e.ev_hi << 32 | e.ev_lo) * 1000000ULL) / f); }
static void beginio(APTR io)
{
    register struct IORequest *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = TimerBase;
    __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory");
}
static LONG abortio(APTR io)
{
    register struct IORequest *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = TimerBase; register LONG d0 __asm("d0");
    __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory");
    return d0;
}
/* cia.resource: AddICRVector -6, RemICRVector -12 */
static struct Interrupt *icr(int off, struct Library *r, int bit, struct Interrupt *irq)
{
    register int d0 __asm("d0") = bit; register int d1 __asm("d1") = off; register APTR a1 __asm("a1") = irq; register APTR a6 __asm("a6") = r;
    __asm volatile("jsr a6@(0,d1:l)" : "+r"(d0), "+r"(d1), "+r"(a1) : "r"(a6) : "a0", "cc", "memory");
    return (struct Interrupt *)d0;
}
static void set(int i, int u, UWORD cmd, UBYTE fl, ULONG a, ULONG b)
{
    t[i]->tr_node.io_Device = TimerBase; t[i]->tr_node.io_Unit = unit[u]; t[i]->tr_node.io_Command = cmd; t[i]->tr_node.io_Flags = fl; t[i]->tr_node.io_Error = 77; t[i]->tr_time.tv_secs = a; t[i]->tr_time.tv_micro = b;
    t[i]->tr_node.io_Message.mn_Node.ln_Type = NT_MESSAGE; t[i]->tr_node.io_Message.mn_Node.ln_Name = (char *)(ULONG)i;
}
static int got(ULONG ms) { struct Message *m; ULONG s = us(); while (!(m = GetMsg(port))) if (us() - s > ms * 1000) return -1; return (int)m->mn_Node.ln_Name; }
static void show(int i) { printf(" err %d fl %x type %d time %lx %lx", t[i]->tr_node.io_Error, t[i]->tr_node.io_Flags, t[i]->tr_node.io_Message.mn_Node.ln_Type, t[i]->tr_time.tv_secs, t[i]->tr_time.tv_micro); }
static void timeadd(struct timeval *v, ULONG u) { v->tv_micro += u; while (v->tv_micro >= 1000000) { v->tv_micro -= 1000000; v->tv_secs++; } }
static void ecadd(struct EClockVal *e, ULONG u) { ULONG o = e->ev_lo; e->ev_lo += u; if (e->ev_lo < o) e->ev_hi++; }

static ULONG __attribute__((used)) count; static struct Interrupt irq;
/* the registers a function gives back: a0 and a1 are promised for all, d0 where there is a result */
static ULONG call(int off, APTR a, APTR b, int *kept)
{
    register APTR a0 __asm("a0") = a; register APTR a1 __asm("a1") = b; register struct Device *a6 __asm("a6") = TimerBase; register ULONG d0 __asm("d0") = 0x1234;
    register ULONG d1 __asm("d1") = off;
    __asm volatile("jsr a6@(0,d1:l)" : "+r"(a0), "+r"(a1), "+r"(d0), "+r"(d1) : "r"(a6) : "cc", "memory");
    *kept = (a0 == a) | (a1 == b) << 1; return d0;
}

int main(int argc, char **argv)
{
    int i, j, k, n, r, odd = argc > 2; struct timeval a, b, c; struct EClockVal e, e2; ULONG s, d; struct Library *res[2]; static const char *cn[2] = { "ciaa.resource", "ciab.resource" };
    if (argc > 1) seed = atoi(argv[1]);
    setvbuf(stdout, NULL, _IOLBF, 1024);
    port = CreateMsgPort(); for (i = 0; i < 24; i++) t[i] = (APTR)CreateIORequest(port, sizeof(struct timerequest));
    for (i = 0; i < 5; i++) { r = OpenDevice("timer.device", i, (APTR)t[0], 0); unit[i] = t[0]->tr_node.io_Unit; TimerBase = t[0]->tr_node.io_Device; printf("open unit %d: %d err %d\n", i, r, t[0]->tr_node.io_Error); }
    { struct Library *l = &TimerBase->dd_Library; printf("lib type %d pri %d flags %x neg %d name %s\n~ version %d.%d pos %d %s", l->lib_Node.ln_Type, l->lib_Node.ln_Pri, l->lib_Flags, l->lib_NegSize, l->lib_Node.ln_Name, l->lib_Version, l->lib_Revision, l->lib_PosSize, (char *)l->lib_IdString); }
    freq = ReadEClock(&e); printf("eclock %ld exec says %ld, pictures %d, power %d\n", freq, SysBase->ex_EClockFrequency, SysBase->VBlankFrequency, SysBase->PowerSupplyFrequency);
    if (odd && !strcmp(argv[2], "drift")) {     /* timcmp 1 drift: 5 times 250 pictures in peace and 250 with a request every 300 microseconds, by the pictures' own clock */
        volatile UBYTE *tod = (UBYTE *)0xbfe801; ULONG l[2];
        for (i = 0; i < 10; i++) { int c0 = *tod; k = i & 1; n = 0; while (*tod == c0) ; ReadEClock(&e); c0 = *tod; if (k) { set(0, 0, TR_ADDREQUEST, 0, 0, 300); beginio(t[0]); }
            while ((UBYTE)(*tod - c0) < 250) if (k && (r = got(0)) >= 0) { set(0, 0, TR_ADDREQUEST, 0, 0, 300); beginio(t[0]); n++; }
            ReadEClock(&e2); l[k] = e2.ev_lo - e.ev_lo; if (k) { got(100); printf("250 pictures: %ld ticks, with %d requests %+ld\n", l[0], n, l[1] - l[0]); } }
        printf("ended\n"); return 0;
    }
    for (k = 0; k < 2; k++) if ((res[k] = OpenResource((char *)cn[k]))) for (i = 0; i < 5; i++) {
        static struct Interrupt mine; struct Interrupt *o; 
        /* only a look: one of mine goes away again at once */
        Disable(); mine.is_Node.ln_Name = "timcmp"; mine.is_Code = (APTR)abort; o = icr(-6, res[k], i, &mine); if (!o) icr(-12, res[k], i, &mine); Enable();
        printf("%s bit %d: %s\n", cn[k], i, o ? o->is_Node.ln_Name ? o->is_Node.ln_Name : "(no name)" : "free");
    }
    { struct Node *q; printf("vertical blank servers:"); Forbid(); for (q = ((struct List *)SysBase->IntVects[INTB_VERTB].iv_Data)->lh_Head; q->ln_Succ; q = q->ln_Succ) printf(" %s/%d", q->ln_Name ? q->ln_Name : "?", q->ln_Pri); Permit(); printf("\n"); }

    /* 1: arithmetic, tidy values and others */
    for (i = 0; i < 400; i++) {
        static const ULONG v[] = { 0, 1, 999999, 1000000, 1000001, 1999999, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 2000000, 500000 }; int w = i >= 200, k1, k2, k3; LONG c1; ULONG x, y;
        a.tv_secs = R(3) ? R(5) : v[R(11)]; b.tv_secs = R(3) ? R(5) : v[R(11)]; a.tv_micro = w ? v[R(11)] : R(1000000); b.tv_micro = w ? v[R(11)] : R(4) ? R(1000000) : a.tv_micro;
        c = a; call(-42, &c, &b, &k1); x = c.tv_secs; y = c.tv_micro; c = a; call(-48, &c, &b, &k2); c1 = call(-54, &a, &b, &k3);
        printf("%s %lx:%lx %lx:%lx + %lx:%lx - %lx:%lx cmp %ld kept %d %d %d\n", w ? "untidy" : "tidy", a.tv_secs, a.tv_micro, b.tv_secs, b.tv_micro, x, y, c.tv_secs, c.tv_micro, c1, k1, k2, k3);
    }
    d = call(-60, &e, &e2, &k); printf("ReadEClock kept %d result %ld\n", k & 1, d); call(-66, &a, &b, &k); printf("GetSysTime kept %d\n~ clock at the start %lx, battery clock follows by hand\n", k & 1, a.tv_secs);

    /* 2: clocks run forward, and system time is never the same twice */
    GetSysTime(&a); ReadEClock(&e);
    for (i = r = n = 0; i < 20000; i++) { GetSysTime(&b); if (b.tv_micro > 999999 || b.tv_secs < a.tv_secs || (b.tv_secs == a.tv_secs && b.tv_micro <= a.tv_micro)) r++; a = b; ReadEClock(&e2); if (e2.ev_hi < e.ev_hi || (e2.ev_hi == e.ev_hi && e2.ev_lo < e.ev_lo)) n++; e = e2; }
    printf("system time not forward %d, eclock backward %d\n", r, n);
    s = us(); for (i = 0; i < 5000; i++) ReadEClock(&e); d = us() - s; s = us(); for (i = 0; i < 5000; i++) GetSysTime(&b); printf("~ ReadEClock %ld ns, GetSysTime %ld ns\n", d / 5, (us() - s) / 5);
    GetSysTime(&a); s = us(); while (us() - s < 1500000) ; GetSysTime(&b); d = us() - s; SubTime(&b, &a); r = (LONG)(b.tv_secs * 1000000 + b.tv_micro - d); printf("~ system time against eclock over 1.5 s: %d us\n", r); if (r < -25000 || r > 25000) { printf("clocks disagree\n"); bad++; }

    /* 3: the plain commands */
    for (k = 0; k < 5; k++) for (j = 0; j < 2; j++) {
        set(0, k, TR_GETSYSTIME, j, 5, 6); beginio(t[0]); GetSysTime(&a); r = j && (t[0]->tr_node.io_Flags & 1) ? 0 : got(100) + 1; b = t[0]->tr_time; SubTime(&a, &b);
        printf("getsystime unit %d quick %d: msg %d err %d fl %x type %d near %d\n", k, j, r, t[0]->tr_node.io_Error, t[0]->tr_node.io_Flags, t[0]->tr_node.io_Message.mn_Node.ln_Type, a.tv_secs == 0 && a.tv_micro < 60000); }
    /* 4: waits: how each unit answers; short, zero, past, untidy */
    for (k = 0; k < 5; k++) for (j = 0; j < 10; j++) {
        static const ULONG w[] = { 0, 1, 50, 1000, 20000, 60000, 250000 }; ULONG want = j < 7 ? w[j] : 0, x = 0, y = want; int fl = j & 1;
        if (k == UNIT_VBLANK || k == UNIT_WAITUNTIL) { set(1, UNIT_VBLANK, TR_ADDREQUEST, 0, 0, 1); DoIO((APTR)t[1]); }        /* begin just after a vertical blank */
        if (k == UNIT_ECLOCK) y = (ULONG)((unsigned long long)want * freq / 1000000);
        if (k == UNIT_WAITUNTIL) { GetSysTime(&a); timeadd(&a, want); x = a.tv_secs; y = a.tv_micro; if (j == 7) x -= 5; if (j == 8) x = y = 0; if (j == 9) { want = 100000; x = a.tv_secs - 1; y = a.tv_micro + 1100000; } }
        else if (k == UNIT_WAITECLOCK) { ReadEClock(&e); ecadd(&e, (ULONG)((unsigned long long)want * freq / 1000000)); x = e.ev_hi; y = e.ev_lo; if (j == 7) y -= freq; if (j == 8) x = y = 0; if (j == 9) continue; }
        else if (k == UNIT_ECLOCK) { if (j == 7) y = freq / 4, want = 250000; if (j >= 8) continue; }
        else { if (j == 7) { y = 1200000; want = 1200000; } if (j == 8) { x = 1; y = 100000; want = 1100000; } if (j == 9) continue; }
        set(0, k, TR_ADDREQUEST, fl, x, y); s = us(); beginio(t[0]); i = t[0]->tr_node.io_Flags & 1; r = got(3000); d = us() - s;
        printf("wait unit %d case %d: msg %d quick after BeginIO %d", k, j, r, i); show(0); n = (LONG)(d - want); r = k == UNIT_VBLANK || k == UNIT_WAITUNTIL ? 45000 : 1500; printf("\n~ %d us late\n", n);
        if (j != 9 && (n < -40 || n > r)) { printf("unit %d case %d: %d us late\n", k, j, n); bad++; }
    }
    /* 5: many at once, some taken back: each comes once, in the right order */
    for (n = 0; n < 6; n++) {
        ULONG due[24], now, last = 0; char st[24]; int left = 0, ab = 0, order = 0; ULONG worst = 0;
        for (i = 0; i < 24; i++) { k = n < 5 ? n : R(3); d = 2000 + R(300) * 1000; due[i] = us() + d; st[i] = 1; left++;
            if (k == 2) set(i, k, TR_ADDREQUEST, 0, 0, (ULONG)((unsigned long long)d * freq / 1000000)); else if (k == 3) { GetSysTime(&a); timeadd(&a, d); set(i, k, TR_ADDREQUEST, 0, a.tv_secs, a.tv_micro); }
            else if (k == 4) { ReadEClock(&e); ecadd(&e, (ULONG)((unsigned long long)d * freq / 1000000)); set(i, k, TR_ADDREQUEST, 0, e.ev_hi, e.ev_lo); } else set(i, k, TR_ADDREQUEST, 0, 0, d);
            beginio(t[i]); }
        for (i = 0; i < 6; i++) { j = R(24); if (st[j] == 1 && !CheckIO((APTR)t[j]) && (LONG)(due[j] - us()) > 50000) { r = abortio(t[j]); if (r) ab += 100; st[j] = 2; ab++; if (abortio(t[j]) == 0) ab += 1000; } }
        while (left) { r = got(1500); now = us(); if (r < 0) break; left--; if (st[r] == 2) { if (t[r]->tr_node.io_Error != IOERR_ABORTED) order += 1000; } else { LONG l = now - due[r]; if (l < -100) order += 100; if (l > 0 && (ULONG)l > worst) worst = l; if (n < 5 && last && (LONG)(due[r] - last) < (n == 1 || n == 3 ? -25000 : -200)) order++; last = due[r]; } st[r] = 0; }
        printf("many %d: lost %d taken back ok %d out of order %d%s\n~ worst %ld us late\n", n, left, ab < 100, order, worst > (n == 1 || n == 3 || n == 5 ? 60000 : 8000) ? " LATE" : "", worst);
    }
    /* 6: AbortIO on something finished, twice, and what the request looks like */
    set(0, 0, TR_ADDREQUEST, 0, 5, 5); beginio(t[0]); r = abortio(t[0]); printf("abort %d", r); i = got(100); show(0); r = abortio(t[0]); printf(" msg %d again %d", i, r); show(0); printf(" msg %d\n", got(20));
    set(0, 1, TR_ADDREQUEST, 0, 5, 5); beginio(t[0]); r = abortio(t[0]); printf("abort vblank %d", r); i = got(100); show(0); printf(" msg %d\n", i);
    set(0, 0, TR_ADDREQUEST, 0, 0, 0); beginio(t[0]); i = got(100); printf("abort finished %ld", abortio(t[0])); show(0); printf(" msg %d\n", got(20));
    /* 7: the clock is set while others wait: waits for a length of time must not care, waits for a moment do */
    GetSysTime(&a); s = us();
    set(0, 0, TR_ADDREQUEST, 0, 0, 200000); set(1, 1, TR_ADDREQUEST, 0, 0, 200000); GetSysTime(&b); b.tv_secs += 100; set(2, 3, TR_ADDREQUEST, 0, b.tv_secs, b.tv_micro); b.tv_secs += 1000; set(3, 3, TR_ADDREQUEST, 0, b.tv_secs, b.tv_micro);
    for (i = 0; i < 4; i++) beginio(t[i]);
    c = a; c.tv_secs += 500; set(4, 0, TR_SETSYSTIME, 0, c.tv_secs, c.tv_micro); beginio(t[4]); printf("set: msg %d", got(1)); printf(" err %d fl %x type %d", t[4]->tr_node.io_Error, t[4]->tr_node.io_Flags, t[4]->tr_node.io_Message.mn_Node.ln_Type);
    GetSysTime(&b); SubTime(&b, &c); printf(" now near %d\n", b.tv_secs == 0 && b.tv_micro < 100000);
    for (i = 0; i < 3; i++) { r = got(400); d = us() - s; printf("after setting forward: msg %d in %s\n~ %ld\n", r, d < 60000 ? "60 ms" : d > 190000 && d < 260000 ? "200 ms" : "another time", d); }
    a.tv_secs += (us() - s) / 1000000; set(4, 0, TR_SETSYSTIME, 1, a.tv_secs, a.tv_micro); beginio(t[4]); printf("set back quick: fl %x err %d", t[4]->tr_node.io_Flags, t[4]->tr_node.io_Error); printf(" msg %d", t[4]->tr_node.io_Flags & 1 ? 0 : got(50));
    GetSysTime(&b); SubTime(&b, &a); printf(" near %d\n", b.tv_secs == 0 && b.tv_micro < 700000); r = abortio(t[3]); printf("the alarm that is far away: abort %d msg %d\n", r, got(100));
    c.tv_secs = 7; c.tv_micro = 3500000; set(4, 0, TR_SETSYSTIME, 1, 7, 3500000); beginio(t[4]); GetSysTime(&b); printf("set untidy 7:3500000 gives %ld:%s\n", b.tv_secs, b.tv_micro > 999999 ? "untidy" : "tidy"); a.tv_secs += 1; set(4, 0, TR_SETSYSTIME, 1, a.tv_secs, a.tv_micro); beginio(t[4]);
    /* 8: from an interrupt */
    set(0, 0, TR_ADDREQUEST, 0, 0, 3000); irq.is_Code = (APTR)beginio; Disable(); beginio(t[0]); s = us(); while (us() - s < 6000) ; printf("eclock runs in Disable %d", us() - s >= 6000); Enable(); printf(" msg %d\n", got(50));
    /* long Disable: does the clock lose time? */
    GetSysTime(&a); ReadEClock(&e); Disable(); { volatile UBYTE *lo = (UBYTE *)0xbfe801; int c0 = *lo, n1 = 0; while (n1 < 3) { int x = *lo; if (x != c0) { c0 = x; n1++; } } } Enable(); GetSysTime(&b); ReadEClock(&e2); SubTime(&b, &a); printf("~ 3 pictures of Disable: system time %ld us, eclock %ld us\n", b.tv_micro, (ULONG)((unsigned long long)(e2.ev_lo - e.ev_lo) * 1000000 / freq));
    /* 9: does the clock keep time? 60 pictures long, once in peace and once with a request every half millisecond */
    { ULONG l[2]; volatile UBYTE *tod = (UBYTE *)0xbfe801; for (k = 0; k < 2; k++) { int c0 = *tod; while (*tod == c0) ; ReadEClock(&e); c0 = *tod; n = 0; if (k) { set(0, 0, TR_ADDREQUEST, 0, 0, 500); beginio(t[0]); }
        while ((UBYTE)(*tod - c0) < 60) if (k && (r = got(0)) >= 0) { set(0, 0, TR_ADDREQUEST, 0, 0, 500); beginio(t[0]); n++; }
        ReadEClock(&e2); l[k] = e2.ev_lo - e.ev_lo; if (k) got(100); } j = l[1] - l[0]; printf("~ 60 pictures: %ld ticks, with %d requests %+d\n", l[0], n, j); if (j < -1000 || j > 1000) /* coarse; tests/timdrift.c is exact */ { printf("the clock drifts: %d of %ld\n", j, l[0]); bad++; } }
    if (odd) for (i = 0; i < 9; i++) {
        static const UWORD x[] = { CMD_INVALID, CMD_RESET, CMD_READ, CMD_WRITE, CMD_FLUSH, 12, 13, 100, 0x8009 };
        printf("command %x:", x[i]); fflush(stdout); set(0, 0, x[i], IOF_QUICK, 0, 1000); beginio(t[0]); r = t[0]->tr_node.io_Flags & 1 ? 0 : got(100) + 1; printf(" msg %d", r); show(0); printf("\n"); }
    if (odd) for (i = 5; i < 9; i++) { struct timerequest *q = t[5]; printf("unit %d:", i); fflush(stdout); r = OpenDevice("timer.device", i == 8 ? 0xFFFFFFFF : i, (APTR)q, 0); printf(" %d err %d\n", r, q->tr_node.io_Error); if (!r) CloseDevice((APTR)q); }
    ReadEClock(&e); printf("~ eclock at the end %lx %lx\n", e.ev_hi, e.ev_lo);
    printf("%ld outside the limits\nended\n", bad);
    return 0;
}
