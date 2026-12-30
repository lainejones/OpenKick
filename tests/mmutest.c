/* SPDX-License-Identifier: MPL-2.0 */
/* mmutest LIBRARY [seconds] - calls everything in okmmu.library and looks at what the CPU then does.
 * The last line is "mmutest: n PASS, n FAIL" or "mmutest: no MMU, n PASS, n FAIL" */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include "../include/okmmu.h"

static struct Library *M;
static const struct OkMMUInfo *MInfo(void)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0");
  __asm volatile("jsr a6@(-30)" : "=r"(r) : "r"(b) : "d1", "a0", "a1", "cc", "memory"); return (APTR)r; }
static ULONG Get(ULONG va, ULONG *ph)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0"); register ULONG x __asm("a0") = va; register ULONG *y __asm("a1") = ph;
  __asm volatile("jsr a6@(-36)" : "=r"(r), "+r"(x), "+r"(y) : "r"(b) : "d1", "cc", "memory"); return r; }
static LONG Set(ULONG va, ULONG ph, ULONG len, ULONG mode)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0") = len; register ULONG m __asm("d1") = mode;
  register ULONG x __asm("a0") = va; register ULONG y __asm("a1") = ph;
  __asm volatile("jsr a6@(-42)" : "+r"(r), "+r"(m), "+r"(x), "+r"(y) : "r"(b) : "cc", "memory"); return r; }
static LONG Enable_(void)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0");
  __asm volatile("jsr a6@(-48)" : "=r"(r) : "r"(b) : "d1", "a0", "a1", "cc", "memory"); return r; }
static LONG Disable_(void)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0");
  __asm volatile("jsr a6@(-54)" : "=r"(r) : "r"(b) : "d1", "a0", "a1", "cc", "memory"); return r; }
static LONG Rom(LONG on)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0") = on;
  __asm volatile("jsr a6@(-60)" : "+r"(r) : "r"(b) : "d1", "a0", "a1", "cc", "memory"); return r; }

static LONG Copyback(void)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0");
  __asm volatile("jsr a6@(-66)" : "=r"(r) : "r"(b) : "d1", "a0", "a1", "cc", "memory"); return r; }

extern void cr_get();
extern LONG ok_super(void (*f)(), APTR arg);
extern void ok_peek(), ok_probe();
static struct { ULONG pcr, tc, a, b, tt[4]; UBYTE has60, hastc, fpu, pad; ULONG vec[256]; } R;
static struct { ULONG addr, value, write, fault, vec[256]; } P;
static int pass, fail;

static void check(const char *what, int ok)
{
    if (ok) pass++; else { fail++; printf("FAIL %s\n", what); fflush(stdout); }
}
static BOOL rd(ULONG a, ULONG *v) { P.addr = a; P.write = 0; P.value = 0; ok_super(ok_peek, &P); *v = P.value; return !P.fault; }
static BOOL wr(ULONG a, ULONG v) { P.addr = a; P.write = 1; P.value = v; ok_super(ok_peek, &P); return !P.fault; }
static volatile ULONG sink;
static ULONG sum(volatile ULONG *p, ULONG n) { ULONG s = 0; while (n--) s = (s << 1 | s >> 31) ^ *p++; return s; }
static ULONG rnd(void) { static ULONG x = 12345; x = x * 1103515245 + 12345; return x >> 8; }
static ULONG tick(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }

/* PCR and CACR of a 68060: 1 = all fast modes on, 0 = none, -1 = some */
#define FASTBITS 0x20800000UL
static int fastmodes(UWORD rev)
{
    static ULONG r[3];
    static int noted;
    ULONG p = rev < 6 ? 0x21 : 1;
    r[2] = 1;
    ok_super(cr_get, r);
    if ((r[0] & 1) && (r[1] & FASTBITS) == FASTBITS) {
        if ((r[0] & p) != p && !noted++) puts("  NOTE: this CPU does not keep PCR bit 5 (an emulator? a real revision 5 needs it)");
        return 1;
    }
    if (r[0] & 1) printf("  (PCR $%08lx CACR $%08lx)\n", r[0], r[1]);
    return (r[0] & 1) || (r[1] & FASTBITS) ? -1 : 0;
}

/* code written, CacheClearU, run: a stale line or branch gives an old answer */
static int newcode(UBYTE *at)
{
    UWORD *c = (UWORD *)at;
    int n, bad = 0;
    for (n = 0; n < 400; n++) {
        int far_ = n & 1;
        c[0] = 0x6000; c[1] = far_ ? 0x40 - 2 : 0x20 - 2;       /* bra to one of two places */
        c[0x10] = 0x7000 | (n & 63); c[0x11] = 0x4E75;          /* moveq #n,d0; rts */
        c[0x20] = 0x7040 | (n & 63); c[0x21] = 0x4E75;
        CacheClearU();
        if (((ULONG (*)(void))c)() != (ULONG)((n & 63) + (far_ ? 64 : 0))) bad++;
    }
    return bad;
}

#define N 64
static struct { ULONG phys, mode; } model[N];

static ULONG rom0;
static int moved;
static ULONG soft(void)                 /* this Kickstart was started by SoftKick: where its image is, or 0 */
{
    const UWORD *p = (const UWORD *)0xF80000;
    int i;
    for (i = 0; i < 0x4000; i++) if (p[i] == 0x4EF9 && *(const ULONG *)(p + i + 3) == 0x4F4B534BUL) return *(const ULONG *)(p + i + 5);
    return 0;
}

static ULONG tables(void)               /* and its MMU tables, right below the image or, with FASTMEM, in chip RAM */
{
    const UWORD *p = (const UWORD *)0xF80000;
    int i;
    for (i = 0; i < 0x4000; i++) if (p[i] == 0x4EF9 && *(const ULONG *)(p + i + 3) == 0x4F4B534BUL) return *(const ULONG *)(p + i + 7);
    return 0;
}

int main(int argc, char **argv)
{
    static const char *st[] = { "none", "off", "ours", "foreign" }, *fp[] = { "none", "68881", "68882" };
    const struct OkMMUInfo *i;
    ULONG v, ph, m, a, c, base, s0, n, n0, t0, t1, k, secs = argc > 2 ? atoi(argv[2]) : 3, avail;
    UBYTE *mem;
    BOOL small;

    if (argc < 2 || !(M = OpenLibrary(argv[1], 1))) { printf("mmutest: cannot open the library\n"); return 20; }
    i = MInfo();
    printf("CPU 680%d rev %d, FPU %s, MMU %s, state %s, %ld KB of tables\n", i->cpu, i->revision,
           i->fpu < 3 ? fp[i->fpu] : "built in", i->mmu ? "yes" : "no", st[i->state], i->tableMem >> 10);
    ok_super(ok_probe, &R);
    printf("PCR $%08lx, TC $%08lx, TT $%08lx $%08lx $%08lx $%08lx, FPU answers: %s\n", R.pcr, R.tc, R.tt[0], R.tt[1], R.tt[2], R.tt[3], R.fpu ? "yes" : "no");
    if (i->state == OKS_NONE || i->state == OKS_FOREIGN) {
        LONG want = i->state == OKS_NONE ? OKE_NOMMU : OKE_FOREIGN;
        check("Enable refuses", Enable_() == want);
        check("Disable refuses", Disable_() == want);
        check("SetMap refuses", Set(0x200000, 0x200000, 4096, 0) == want);
        check("RomToFast refuses", Rom(1) == want);
        if (i->state == OKS_NONE) check("no tables", i->tableMem == 0);        /* foreign: it may have come after us */
        if (i->state == OKS_FOREIGN)
            for (a = 0; a < 5; a++) {
                static ULONG at[5] = { 0x1000, 0xDFF000, 0xF80000, 0 };
                at[3] = (ULONG)SysBase; at[4] = FindTask(0) ? (ULONG)FindTask(0) : 0;
                m = Get(at[a], &ph);
                printf("  $%08lx -> $%08lx mode %ld\n", at[a], ph, m);
            }
        printf("mmutest: %s, %d PASS, %d FAIL\n", i->state == OKS_NONE ? "no MMU" : "foreign", pass, fail);
        return fail ? 10 : 0;
    }
    fflush(stdout);
    small = i->cpu >= 40;
    if (!(mem = AllocMem((N + 1) * 4096, MEMF_FAST | MEMF_CLEAR))) { printf("mmutest: no memory\n"); return 20; }
    base = ((ULONG)mem + 4095) & ~4095UL;
    n0 = i->state == OKS_OURS;          /* found in use (boards behind it!): left in use */
    if (n0) Disable_();
    check("state off", MInfo()->state == OKS_OFF);
    check("Disable when off", Disable_() == OKE_OFF);
    check("Enable", Enable_() == OKE_OK);
    check("state ours", MInfo()->state == OKS_OURS);
    check("Enable twice", Enable_() == OKE_OK);
    if (i->cpu == 60) {
        check("fast modes on", fastmodes(i->revision) == 1 && (MInfo()->speed & 7) == 7);
        CacheControl(0, 0); CacheControl(0, CACRF_EnableD); CacheControl(CACRF_EnableD, CACRF_EnableD);
        check("still on after CacheControl", fastmodes(i->revision) == 1);
        c = CacheControl(0, CACRF_EnableI); check("no branch cache without the code cache", fastmodes(i->revision) == -1);
        CacheControl(CACRF_EnableI, CACRF_EnableI); check("both back", fastmodes(i->revision) == 1);
        check("CacheControl still answers", (c & (CACRF_EnableI | CACRF_EnableD)) == (CACRF_EnableI | CACRF_EnableD));
        Disable_(); check("fast modes off", fastmodes(i->revision) == 0);
        CacheControl(0, 0); check("and stay off", fastmodes(i->revision) == 0);
        Enable_(); check("on again", fastmodes(i->revision) == 1);
    } else check("no fast modes", !(MInfo()->speed & 7));

    m = Get(0x1234, &ph); check("chip RAM not cached, 1:1", m == OKM_NOCACHE && ph == 0x1234);
    m = Get(0xDFF006, &ph); check("custom chips", m == OKM_NOCACHE && ph == 0xDFF006);
    m = Get(base + 12, &ph); check("fast RAM", m == (i->speed & OKF_COPYBACK ? OKM_COPYBACK : OKM_THROUGH) && ph == base + 12);
    m = Get(0xF80010, &rom0);
    moved = m == (OKM_THROUGH | OKM_PROTECT) && rom0 != (soft() ? soft() + 0x10 : 0xF80010);     /* OkMMU ON was here first: back for the test */
    if (moved) { Rom(0); m = Get(0xF80010, &rom0); }
    check("ROM", soft() ? m == (OKM_THROUGH | OKM_PROTECT) && rom0 == soft() + 0x10 : m == OKM_THROUGH && rom0 == 0xF80010);
    if (soft()) check("SoftKick's part stays", Set(soft(), soft(), 4096, OKM_BLANK) == OKE_UNSAFE && Set(tables(), tables(), 4096, OKM_INVALID) == OKE_UNSAFE);
    m = Get(0x70000000, &ph); check("empty space", small ? m == OKM_BLANK : m == OKM_NOCACHE && ph == 0x70000000);
    if (small) { check("empty space can be read", rd(0x70000000, &v)); check("and written", wr(0x70000000, 1)); }

    a = base; c = base + 4096;
    *(ULONG *)a = 0xAAAA0001; *(ULONG *)c = 0xCCCC0001;
    check("remap", Set(a, c, 4096, OKM_THROUGH) == OKE_OK);
    check("read goes there", rd(a, &v) && v == 0xCCCC0001);
    m = Get(a + 4, &ph); check("GetMap says so", m == OKM_THROUGH && ph == c + 4);
    check("write", wr(a, 0xCCCC0002));
    check("map back", Set(a, a, 4096, OKM_THROUGH) == OKE_OK);
    check("the write went there", *(volatile ULONG *)c == 0xCCCC0002 && *(volatile ULONG *)a == 0xAAAA0001);

    check("protect", Set(a, a, 4096, OKM_THROUGH | OKM_PROTECT) == OKE_OK);
    check("read is fine", rd(a, &v) && v == 0xAAAA0001);
    check("write faults", !wr(a, 1));
    check("next page does not", wr(c, 0xCCCC0003));
    check("GetMap: protected", Get(a, 0) == (OKM_THROUGH | OKM_PROTECT));
    check("invalid", Set(a, a, 4096, OKM_INVALID) == OKE_OK);
    check("read faults", !rd(a, &v)); check("write faults too", !wr(a, 1));
    check("GetMap: invalid", Get(a, 0) == OKM_INVALID);
    check("blank", Set(a, a, 4096, OKM_BLANK) == OKE_OK);
    check("blank read", rd(a, &v)); check("blank write", wr(a, 0x12345678));
    check("GetMap: blank", Get(a, 0) == OKM_BLANK);
    check("normal again", Set(a, a, 4096, OKM_THROUGH) == OKE_OK && rd(a, &v));
    check("nothing was lost", v == 0xAAAA0001);

    check("copyback", Set(a, a, 4096, OKM_COPYBACK) == OKE_OK);
    m = Get(a, 0); check("GetMap: copyback", m == (small ? OKM_COPYBACK : OKM_THROUGH));
    for (k = 0; k < 1024; k++) ((volatile ULONG *)a)[k] = k * 7;
    Set(c, a, 4096, OKM_NOCACHE);               /* flushes; a second, uncached view */
    for (v = k = 0; k < 1024; k++) v += ((volatile ULONG *)c)[k] != k * 7;
    check("copyback data gets to memory", v == 0);
    Set(c, c, 4096, OKM_THROUGH); Set(a, a, 4096, OKM_THROUGH);

    check("bad address", Set(a + 4, a, 4096, 0) == OKE_BADARGS);
    check("bad length", Set(a, a, 100, 0) == OKE_BADARGS && Set(a, a, 0, 0) == OKE_BADARGS);
    check("bad mode", Set(a, a, 4096, 64) == OKE_BADARGS);
    check("past the end", Set(0xFFFFF000, 0xFFFFF000, 8192, 0) == OKE_BADARGS);
    check("page 0 stays", Set(0, 0, 4096, OKM_INVALID) == OKE_UNSAFE);
    check("ExecBase stays", Set((ULONG)SysBase & ~4095, (ULONG)SysBase & ~4095, 4096, OKM_PROTECT) == OKE_UNSAFE);
    check("the library stays", Set((ULONG)M & ~4095, a, 4096, 0) == OKE_UNSAFE);
    check("the ROM stays", Set(0xF80000, 0xF80000, 4096, OKM_BLANK) == OKE_UNSAFE);

    /* random changes to a block of pages, compared with a list of what it should be */
    Set(base, base, N * 4096, OKM_THROUGH);     /* they are copyback if the machine runs that way */
    for (k = 0; k < N; k++) { model[k].phys = base + k * 4096; model[k].mode = OKM_THROUGH; *(ULONG *)(base + k * 4096) = k; }
    for (n = v = 0; n < 300; n++) {
        static const ULONG modes[] = { OKM_NOCACHE, OKM_THROUGH, OKM_THROUGH, OKM_NOCACHE | OKM_PROTECT, OKM_THROUGH | OKM_PROTECT, OKM_INVALID, OKM_NOCACHE_NS & 0, OKM_THROUGH };
        ULONG f = rnd() % N, l = 1 + rnd() % (N - f), to = rnd() % (N - l + 1), mo = modes[rnd() & 7], val;
        if (Set(base + f * 4096, base + to * 4096, l * 4096, mo)) v++;
        for (k = 0; k < l; k++) { model[f + k].phys = base + (to + k) * 4096; model[f + k].mode = mo; }
        for (k = 0; k < 6; k++) {
            f = rnd() % N;
            m = Get(base + f * 4096, &ph);
            if (m != model[f].mode || (m != OKM_INVALID && ph != model[f].phys)) v++;
            if (rd(base + f * 4096, &val) != (model[f].mode != OKM_INVALID)) v++;
            else if (model[f].mode != OKM_INVALID && val != (model[f].phys - base) / 4096) v++;
        }
    }
    check("300 random changes", v == 0);
    if (v) printf("  %ld wrong\n", v);
    Set(base, base, N * 4096, OKM_THROUGH);
    for (v = k = 0; k < N; k++) v += *(ULONG *)(base + k * 4096) != k;
    check("memory in order afterwards", v == 0);

    /* the ROM in fast RAM */
    s0 = sum((ULONG *)0xF80000, 0x20000);
    t0 = tick(); for (k = 0; k < 4; k++) sink = sum((ULONG *)0xF80000, 0x20000); t0 = tick() - t0;
    avail = AvailMem(MEMF_ANY);
    check("RomToFast", Rom(1) == OKE_OK && Rom(1) == OKE_OK);
    m = Get(0xF80010, &ph); check("the ROM is elsewhere", ph != rom0 && m == (OKM_THROUGH | OKM_PROTECT));
    check("same contents", sum((ULONG *)0xF80000, 0x20000) == s0);
    t1 = tick(); for (k = 0; k < 4; k++) sink = sum((ULONG *)0xF80000, 0x20000); t1 = tick() - t1;
    check("write to it faults", !wr(0xF80010, 1));
    printf("reading 2 MB of ROM: %ld ticks, from fast RAM %ld\n", t0, t1);
    Delay(secs * 50);
    check("back to the ROM", Rom(0) == OKE_OK && (Get(0xF80010, &ph), ph == rom0));
    check("memory given back", AvailMem(MEMF_ANY) >= avail - 70000);

    for (k = v = 0; k < 20; k++) { v += Disable_() != OKE_OK; v += Enable_() != OKE_OK; }
    check("off and on 20 times", v == 0 && MInfo()->state == OKS_OURS);
    check("new code runs", newcode((UBYTE *)base) == 0);

    /* all fast RAM written back later */
    check("Copyback", Copyback() == OKE_OK && Copyback() == OKE_OK);
    m = Get(base, 0); check("GetMap says so", m == (small ? OKM_COPYBACK : OKM_THROUGH));
    m = Get((ULONG)SysBase, 0); check("exec too", m == (small && (ULONG)SysBase > 0x200000 ? OKM_COPYBACK : (ULONG)SysBase > 0x200000 ? OKM_THROUGH : OKM_NOCACHE));
    m = Get(0x1234, 0); check("chip RAM not", m == OKM_NOCACHE);
    m = Get(0xF80010, 0); check("the ROM not", (m & ~OKM_PROTECT) == OKM_THROUGH);
    check("new code runs with it", newcode((UBYTE *)base) == 0);
    for (k = 0; k < N * 1024; k++) ((volatile ULONG *)base)[k] = k * 3;
    check("off", Disable_() == OKE_OK);
    for (v = k = 0; k < N * 1024; k++) v += ((volatile ULONG *)base)[k] != k * 3;
    check("nothing is lost", v == 0);
    for (k = 0; k < N * 1024; k++) ((volatile ULONG *)base)[k] = k * 5;
    check("on", Enable_() == OKE_OK);
    for (v = k = 0; k < N * 1024; k++) v += ((volatile ULONG *)base)[k] != k * 5;
    check("nor that way", v == 0);
    for (k = 0; k < 1024; k++) ((volatile ULONG *)base)[k] = k * 7;
    Set(base + 4096, base, 4096, OKM_NOCACHE);  /* a second, uncached view */
    for (v = k = 0; k < 1024; k++) v += ((volatile ULONG *)(base + 4096))[k] != k * 7;
    check("SetMap writes it back", v == 0);
    Set(base + 4096, base + 4096, 4096, OKM_COPYBACK);
    check("RomToFast with it", Rom(1) == OKE_OK && sum((ULONG *)0xF80000, 0x20000) == s0 && Rom(0) == OKE_OK && sum((ULONG *)0xF80000, 0x20000) == s0);
    m = Get(base, 0); check("still so", m == (small ? OKM_COPYBACK : OKM_THROUGH));
    if (argc < 4 && !n0) check("off", Disable_() == OKE_OK && MInfo()->state == OKS_OFF);
    if (moved) Rom(1);
    FreeMem(mem, (N + 1) * 4096);
    printf("mmutest: %d PASS, %d FAIL\n", pass, fail);
    CloseLibrary(M);
    return fail ? 10 : 0;
}
