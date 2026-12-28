/* SPDX-License-Identifier: MPL-2.0 */
/* sptest - is a 68060 complete? Motorola's tests of their package, then checks of our own around it: results against C,
 * exceptions that must reach the program, FPU registers and FPCR of new and ended tasks, tc_Launch, tc_ExceptCode. */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <dos/dostags.h>

extern void itest(void), ftest(void), ftest_unimp(void), ftest_enabled(void), optrap();
extern ULONG runop(UWORD *code, ULONG *regs);
static char sbuf[1200]; static void ser(void) { char *p = sbuf; for (; *p; p++) { register LONG d0 __asm("d0") = *p; register struct ExecBase *a6 __asm("a6") = SysBase; __asm volatile("jsr -516(a6)" : "+r"(d0) : "r"(a6) : "d1","a0","a1","memory","cc"); } }
#define printf(...) (sprintf(sbuf, __VA_ARGS__), ser())
static LONG pass, fail;
static char all[2000]; static int len;

void put_string(char *s) { len += sprintf(all + len, "%.200s", s); }
void put_number(ULONG n) { len += sprintf(all + len, "%lu", n); }
static LONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static LONG t0;
static void check(const char *what, BOOL ok) { LONG t = now(); printf("[%s %d]\n", what, (int)ok); if (t - t0 > 100) printf("  (%ld s: %s)\n", (t - t0) / 50, what); t0 = t; if (ok) pass++; else { fail++; printf("FAIL: %s\n", what); } fflush(stdout); }

static void motorola(const char *what, void (*f)(void))
{
    char *p;
    len = 0; all[0] = 0;
    f();
    for (p = all; *p; p++) if (*p == '\r') *p = '\n';
    printf("%s", all);
    check(what, !strstr(all, "fail") && strstr(all, "passed"));
}

static ULONG rnd(void) { static ULONG x = 4711; x = x * 1103515245 + 12345; return x ^ (x >> 15); }

/* 64 bit mul and div with registers and memory, compared with C (which has its own way with -m68060) */
static void muldiv(void)
{
    static UWORD c[6]; ULONG r[9], bad = 0, k, v;
    for (k = 0; k < 2000; k++) {
        ULONG a = rnd(), b = rnd() >> (rnd() & 31), h; unsigned long long p;
        if (!b) b = 1;
        memset(r, 0, sizeof r); r[0] = a; r[1] = b;
        c[0] = 0x4C01; c[1] = 0x0402 | (k & 1 ? 0x0800 : 0); c[2] = 0x4E75;     /* mul(u|s).l d1,d2:d0 */
        if (!k || k == 1) CacheClearU(); else if (1) CacheClearU();
        v = runop(c, r);
        p = k & 1 ? (unsigned long long)((long long)(LONG)a * (LONG)b) : (unsigned long long)a * b;
        if (v || r[0] != (ULONG)p || r[2] != (ULONG)(p >> 32) || r[1] != b || !(r[8] & 8) != !(p >> 63)) bad++;
        h = rnd() % b;                                                          /* divu.l d1,d2:d0 */
        memset(r, 0, sizeof r); r[0] = a; r[1] = b; r[2] = h;
        p = ((unsigned long long)h << 32) | a;
        c[0] = 0x4C41; c[1] = 0x0402; CacheClearU();
        v = runop(c, r);
        if (v || r[0] != (ULONG)(p / b) || r[2] != (ULONG)(p % b) || r[1] != b) bad++;
    }
    printf("%lu wrong of 4000 64 bit operations\n", bad);
    check("mul and div", !bad);
    memset(r, 0, sizeof r); r[0] = 5;
    c[0] = 0x4C41; c[1] = 0x0402; CacheClearU();
    check("divide by zero reaches the program as 5", runop(c, r) == 5);
    memset(r, 0, sizeof r); r[1] = 7;                                           /* chk2.w bounds(pc),d1 */
    c[0] = 0x02FA; c[1] = 0x1800; c[2] = 4; c[3] = 0x4E75; c[4] = 1; c[5] = 5; CacheClearU();
    check("chk2 out of bounds reaches the program as 6", runop(c, r) == 6);
    r[1] = 3;
    check("chk2 within bounds", runop(c, r) == 0);
    c[0] = 0xF010; c[1] = 0x4200; c[2] = 0x4E75; CacheClearU();                 /* a 68030's pmove */
    check("a foreign F-line instruction reaches the program", runop(c, r) == 11 || runop(c, r) == 8);
}

/* ---- FPU exceptions a program has switched on: they must arrive with their own numbers */
extern ULONG trappc, hasfpu, ntrace, tracepc[]; extern void tracerun(UWORD *, ULONG *), tracetrap();
static ULONG tryfp(ULONG enable, const UWORD *op, int n)
{
    static UWORD c[24]; ULONG r[9]; int k = 0; ULONG v;
    c[k++] = 0xF23C; c[k++] = 0x9000; c[k++] = enable >> 16; c[k++] = enable;       /* fmove.l #enable,fpcr */
    memcpy(c + k, op, n * 2); k += n;
    c[k++] = 0xF280; c[k++] = 0;                                                    /* fnop: now at the latest */
    c[k++] = 0xF23C; c[k++] = 0x9000; c[k++] = 0; c[k++] = 0; c[k++] = 0x4E75;
    CacheClearU();
    memset(r, 0, sizeof r);
    v = runop(c, r);
    __asm volatile(".word 0xF23C,0x9000,0,0");
    return v;
}
static void traps(void)
{
    /* source operands as #single; fp0 = the first */
#define FP(op, h) 0xF23C, 0x4400 | (op), h, 0
    static const UWORD dz[] = { FP(0, 0x3F80), FP(0x20, 0) }, operr[] = { FP(4, 0xBF80) },         /* 1/0; sqrt -1 */
        snan[] = { 0xF23C, 0x4400, 0x7F81, 0 }, inex[] = { FP(0, 0x3F80), FP(0x20, 0x4040) },       /* a signalling NaN; 1/3 */
        ovfl[] = { 0xF23C, 0x4800, 0x7FFE, 0, 0xC000, 0, 0, 0, 0xF200, 0x0023 },                    /* huge * huge */
        unfl[] = { 0xF23C, 0x4800, 0x0001, 0, 0xC000, 0, 0, 0, 0xF200, 0x0023 },                    /* tiny * tiny */
        ln0[] = { FP(0x14, 0) }, sininf[] = { FP(0x0E, 0x7F80) },                                   /* emulated: log 0, sin infinity */
        trapt[] = { 0xF27C, 0x000F }, trapf[] = { 0xF27C, 0 },                                      /* ftrapt, ftrapf */
        bsun[] = { 0xF23C, 0x4400, 0x7FC0, 0, 0xF292, 2 };                                          /* a NaN; fbgt */
    static const struct { char *n; ULONG en, want; const UWORD *op; int len; } T[] = {
#define T_(n, en, want, op) { n, en, want, op, sizeof op / 2 }
        T_("divide by zero", 0x400, 50, dz), T_("divide by zero, off", 0, 0, dz), T_("operand error", 0x2000, 52, operr), T_("operand error, off", 0, 0, operr),
        T_("signalling NaN", 0x4000, 54, snan), T_("signalling NaN, off", 0, 0, snan), T_("inexact", 0x200, 49, inex), T_("inexact, off", 0, 0, inex),
        T_("overflow", 0x1000, 53, ovfl), T_("overflow, off", 0, 0, ovfl), T_("underflow", 0x800, 51, unfl), T_("underflow, off", 0, 0, unfl),
        T_("log 0", 0x400, 50, ln0), T_("log 0, off", 0, 0, ln0), T_("sin infinity", 0x2000, 52, sininf), T_("sin infinity, off", 0, 0, sininf),
        T_("ftrapt", 0, 7, trapt), T_("ftrapf", 0, 0, trapf), T_("compare with a NaN", 0x8000, 48, bsun), T_("compare with a NaN, off", 0, 0, bsun) };
    int k; char b[80];
    for (k = 0; k < sizeof T / sizeof T[0]; k++) {
        ULONG v = tryfp(T[k].en, T[k].op, T[k].len);
        sprintf(b, "FPU trap: %s", T[k].n);
        if (v != T[k].want) printf("%s: %ld, not %ld\n", T[k].n, v, T[k].want);
        check(b, v == T[k].want);
    }
}

/* emulated functions with the operand as a constant, in memory and in a register, in each format: the results must be the same */
static void constants(void)
{
    static UWORD c[64]; static ULONG mem[3]; int f, k, m, i, n, bad;
    static const UWORD fn[] = { 0x14, 0x0E, 0x10, 0x0A, 0x02, 0x0D, 0x21, 0x25, 0x01, 0x03 };       /* logn sin etox atan sinh atanh mod rem int intrz */
    static const struct { char *n; int fmt, words; UWORD v[8][6]; } F[] = {
        { "single", 1, 2, { { 0 }, { 0x8000 }, { 0x7F80 }, { 0x3F00 }, { 0x4000 }, { 0x7FC0 }, { 0x3DCC, 0xCCCD }, { 0, 1 } } },
        { "double", 5, 4, { { 0 }, { 0x8000 }, { 0x7FF0 }, { 0x3FE0 }, { 0x4000 }, { 0x7FF8 }, { 0x3FB9, 0x9999, 0x9999, 0x999A }, { 0, 0, 0, 1 } } },
        { "extended", 2, 6, { { 0 }, { 0x8000 }, { 0x7FFF }, { 0x3FFE, 0, 0x8000 }, { 0x4000, 0, 0x8000 }, { 0x7FFF, 0, 0xC000 }, { 0x3FFB, 0, 0xCCCC, 0xCCCC, 0xCCCC, 0xCCCD }, { 0, 0, 0, 0, 0, 1 } } },
        { "packed", 3, 6, { { 0 }, { 0x8000 }, { 0x7FFF }, { 0x4001, 5 }, { 0, 2 }, { 0, 1, 0x5000 }, { 0x4001, 1 }, { 0x4003, 7, 0x1234, 0x5678, 0x9012, 0x3456 } } },
        { "long", 0, 2, { { 0 }, { 0, 1 }, { 0xFFFF, 0xFFFF }, { 0, 2 }, { 1, 0 }, { 0, 3 }, { 0, 100 }, { 0xFFFF, 0xFFFE } } },
        { "word", 4, 1, { { 0 }, { 1 }, { 0xFFFF }, { 2 }, { 3 }, { 100 }, { 0xFFFE }, { 7 } } },
        { "byte", 6, 1, { { 0 }, { 1 }, { 0xFF }, { 2 }, { 3 }, { 100 }, { 0xFE }, { 7 } } } };
    for (i = 0; i < 7; i++) {
        for (bad = f = 0; f < sizeof fn / 2; f++) for (k = 0; k < 8; k++) {
            ULONG res[3][4], r[9]; UWORD op = 0x4000 | F[i].fmt << 10;
            for (m = 0; m < 3; m++) {
                n = 0;
                c[n++] = 0xF23C; c[n++] = 0x4400; c[n++] = 0x40A0; c[n++] = 0;                          /* fmove.s #5,fp0 */
                c[n++] = 0x41F9; c[n++] = (ULONG)mem >> 16; c[n++] = (ULONG)mem;                        /* lea mem,a0 */
                memcpy(mem, F[i].v[k], F[i].words * 2);
                if (F[i].fmt == 6) *(UBYTE *)mem = F[i].v[k][0];
                c[n++] = 0xF210; c[n++] = op | 0x80;                                                    /* fmove (a0),fp1 */
                c[n++] = 0xF23C; c[n++] = 0x9000; c[n++] = 0; c[n++] = 0;
                if (m == 0) { c[n++] = 0xF23C; c[n++] = op | fn[f]; memcpy(c + n, F[i].v[k], F[i].words * 2); n += F[i].words; }
                if (m == 1) { c[n++] = 0xF210; c[n++] = op | fn[f]; }
                if (m == 2) { c[n++] = 0xF200; c[n++] = 0x0400 | fn[f]; }
                c[n++] = 0xF200; c[n++] = 0xA800;                                                       /* fmove.l fpsr,d0 */
                c[n++] = 0x41F9; c[n++] = (ULONG)res[m] >> 16; c[n++] = (ULONG)res[m];
                c[n++] = 0xF210; c[n++] = 0x6800; c[n++] = 0x4E75;                                      /* fmove.x fp0,(a0) */
                CacheClearU(); memset(r, 0, sizeof r); memset(res[m], 0, 16);
                runop(c, r); res[m][3] = r[0] & 0xFF00FF00;
            }
            if (memcmp(res[0], res[1], 16) || memcmp(res[0], res[2], 12)) {
                if (!bad++) printf("%s, function $%02x, value %ld: %08lx %08lx fpsr %08lx, in memory %08lx %08lx %08lx, in a register %08lx %08lx\n", F[i].n, fn[f], (LONG)k,
                                   res[0][0], res[0][1], res[0][3], res[1][0], res[1][1], res[1][3], res[2][0], res[2][1]);
            }
        }
        { char b[60]; sprintf(b, "constant operands: %s", F[i].n); if (bad) printf("%ld of 80 wrong\n", (LONG)bad); check(b, !bad); }
    }
}

/* a debugger's single step over emulated instructions: one trace trap behind each */
static void trace(BOOL fpu)
{
    static UWORD c[8]; ULONG r[9], k, hits = 0; APTR old = FindTask(0)->tc_TrapCode;
    c[0] = 0x4C01; c[1] = 0x0402;                                       /* mulu.l d1,d2:d0 */
    c[2] = fpu ? 0xF200 : 0x4E71; c[3] = fpu ? 0x000E : 0x4E71;         /* fsin fp0 */
    c[4] = 0x4E71; c[5] = 0x4E75; CacheClearU();
    memset(r, 0, sizeof r); r[0] = 0x10000; r[1] = 0x50000;
    ntrace = 0;
    FindTask(0)->tc_TrapCode = (APTR)tracetrap;
    tracerun(c, r);
    FindTask(0)->tc_TrapCode = old;
    for (k = 0; k < ntrace; k++) hits += tracepc[k] == (ULONG)(c + 2) || tracepc[k] == (ULONG)(c + 4) || tracepc[k] == (ULONG)(c + 5);
    if (hits != 3) for (k = 0; k < ntrace; k++) printf(" %08lx%s", tracepc[k], k + 1 == ntrace ? "\n" : "");
    check("single step over emulated instructions", hits == 3 && r[0] == 0 && r[2] == 5);
}

/* ---- tasks and the FPU */
static ULONG fpcr(void) { register ULONG r __asm("d0"); __asm volatile(".word 0xF200,0xB000" : "=d"(r)); return r; }
static void setfpcr(ULONG v) { register ULONG r __asm("d0") = v; __asm volatile(".word 0xF200,0x9000" :: "d"(r)); }
static LONG get0(void) { register LONG r __asm("d0"); __asm volatile("fmove.l fp0,d0" : "=d"(r) :: "cc"); return r; }
static void set0(LONG v) { register LONG r __asm("d0") = v; __asm volatile("fmove.l d0,fp0" :: "d"(r) : "cc"); }

static struct Task *mainTask; static volatile ULONG seen, launched, order, stop, sinBad, sinDone, sinRounds, excs;
static void leaves(void) { setfpcr(0x30); set0(99); Forbid(); Signal(mainTask, SIGBREAKF_CTRL_E); }
static void looks(void) { seen = fpcr(); Forbid(); Signal(mainTask, SIGBREAKF_CTRL_E); }
static void run(void (*f)(void))
{
    if (CreateNewProcTags(NP_Entry, (ULONG)f, NP_Name, (ULONG)"sptest child", NP_StackSize, 8192, NP_Priority, 1, TAG_END)) Wait(SIGBREAKF_CTRL_E);
}
/* as exec calls it: supervisor mode, all registers kept */
extern void golaunch();
__asm(".text\n_golaunch: addq.l #1,_launched\n rts\n");
static ULONG __attribute__((used)) excc(void) { excs++; set0(4321); setfpcr(0x20); return 1UL << 20; }
extern void goexc();
__asm(".text\n_goexc: move.l d0,-(sp)\n jsr _excc\n move.l (sp)+,d0\n rts\n");

static void sigs(void) { order = 0; Forbid(); Signal(mainTask, 1UL << 20); Signal(mainTask, SIGBREAKF_CTRL_E); }

/* emulated instructions (fsin, fetox, fatan, a denormalized number) in several tasks at once: always the same bits */
extern ULONG mix(LONG n);
__asm(".text\n_mix: fmovem.x fp2-fp4,-(sp)\n fmove.l 40(sp),fp0\n fdiv.w #100,fp0\n .word 0xF200,0x010E\n .word 0xF200,0x0190\n .word 0xF200,0x020A\n"
      " fadd.x fp3,fp2\n fadd.x fp4,fp2\n fadd.x tiny,fp2\n fmove.d fp2,-(sp)\n move.l (sp)+,d0\n move.l (sp)+,d1\n eor.l d1,d0\n fmovem.x (sp)+,fp2-fp4\n rts\n"
      " .even\ntiny: .long 0,0x00001234,0\n");
static ULONG want[16];
static void sines(void)
{
    ULONG k = (ULONG)FindTask(0) >> 4;
    while (!stop) { k++; if (mix(k & 15) != want[k & 15]) sinBad++; sinRounds++; }
    Forbid(); sinDone++; Signal(mainTask, SIGBREAKF_CTRL_E);
}

static void many(void)
{
    int k, n = 0; LONG t;
    for (k = 0; k < 16; k++) want[k] = mix(k);
    printf("mix: %08lx %08lx %08lx %08lx\n", want[0], want[1], want[7], want[15]);
    for (k = 0; k < 4; k++) n += CreateNewProcTags(NP_Entry, (ULONG)sines, NP_Name, (ULONG)"sptest sines", NP_StackSize, 8192, NP_Priority, -1, TAG_END) != 0;
    t = now();
    for (k = 0; k < 100; k++) { set0(k); Delay(2); if (get0() != k || mix(k & 15) != want[k & 15]) sinBad++; }
    t = now() - t;
    stop = 1;
    while (sinDone < n) Wait(SIGBREAKF_CTRL_E);
    printf("%lu rounds of emulated functions in %d tasks, %lu wrong\n", sinRounds, n, sinBad);
    printf("100 x Delay(2) beside them: %ld ms\n", t * 20);
    check("other tasks get the CPU in time", t < 350);
    check("emulated instructions in several tasks", n == 4 && !sinBad);
}

static void tasks(void)
{
    struct Task *me = mainTask = FindTask(0);
    APTR oldL = me->tc_Launch, oldE = me->tc_ExceptCode; UBYTE f = me->tc_Flags; int k, bad = 0;
    setfpcr(0x20); set0(1234);
    for (k = 0; k < 50; k++) { run(leaves); seen = 0xFFFF; run(looks); if (seen) bad++; }
    if (bad) printf("%d of 50 new tasks began with FPCR $%lx\n", bad, seen);
    check("a new task has a fresh FPU", !bad);
    check("our own FPU is as it was", fpcr() == 0x20 && get0() == 1234);
    check("tc_Flags and tc_Launch are as they were", me->tc_Flags == f && me->tc_Launch == oldL);
    Forbid(); me->tc_Launch = (APTR)golaunch; me->tc_Flags |= TF_LAUNCH; Permit();
    launched = 0;
    for (k = 0; k < 10; k++) { set0(k); Delay(1); if (get0() != k) bad++; }
    check("a program's own tc_Launch is called too", launched >= 10 && me->tc_Launch == (APTR)golaunch && (me->tc_Flags & TF_LAUNCH));
    Forbid(); me->tc_Launch = oldL; me->tc_Flags = f; Permit();
    check("FPU over Delay()", !bad);
    setfpcr(0);
    /* a task exception that uses the FPU, taken while we wait: what is left of ours? printed, exec's own way is the measure */
    me->tc_ExceptCode = (APTR)goexc;
    AllocSignal(20);
    SetExcept(1UL << 20, 1UL << 20);
    set0(777);
    run(sigs);
    k = get0();
    check("an exception leaves the FPU alone", excs == 1 && k == 777 && !fpcr() && me->tc_Flags == f);
    for (k = 0; k < 200; k++) { set0(k); run(sigs); if (get0() != k || fpcr()) bad++; }
    Signal(me, 1UL << 20);                              /* our own signal: at once */
    check("200 exceptions, and one by ourselves", !bad && excs == 202 && get0() == 199);
    SetExcept(0, 1UL << 20);
    FreeSignal(20);
    me->tc_ExceptCode = oldE;
    setfpcr(0);
}

int main(int argc, char **argv)
{
    struct Task *me = FindTask(0); APTR old = me->tc_TrapCode; UWORD at = SysBase->AttnFlags;
    BOOL fpu = (at & AFF_FPU40) != 0;
    printf("AttnFlags $%04x\n", at); fflush(stdout);
    hasfpu = (at & (AFF_68881 | AFF_FPU40)) != 0;
    if (argc > 1 && argv[1][0] == 'a') { t0 = now(); me->tc_TrapCode = (APTR)optrap; traps(); constants(); me->tc_TrapCode = old; tasks(); many(); printf("sptest: %ld PASS, %ld FAIL\n", pass, fail); return 0; }     /* only what every CPU with FPU can do */
    if (!(at & 0x80)) { printf("sptest: no 68060 with its package\n"); return 0; }
    me->tc_TrapCode = (APTR)optrap;
    t0 = now();
    motorola("Motorola: integer", itest);
    muldiv();
    if (fpu) {
        traps(); if (argc < 2) constants();        /* it hangs in Copperline's 68060 FPU */
        motorola("Motorola: FPU", ftest);
        motorola("Motorola: FPU, missing instructions", ftest_unimp);
        tasks();
        many();
    }
    if (argc < 2) trace(fpu);
    me->tc_TrapCode = old;
    printf("sptest: %ld PASS, %ld FAIL\n", pass, fail);
    return fail ? 10 : 0;
}
