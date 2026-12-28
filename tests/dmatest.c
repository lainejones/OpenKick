/* SPDX-License-Identifier: MPL-2.0 */
/* dmatest LIBRARY [keep] - CachePreDMA() and CachePostDMA() with okmmu.library, fast RAM in copyback mode. The device is
 * t_dma (dmahw.S). First the same without the calls: does this machine have a cache that shows? See docs/mmu.md.
 * keep: leaves the MMU as it found it. Last line: "dmatest: n PASS, n FAIL, cache: seen|not seen" */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include "../include/okmmu.h"

static struct Library *M;
static ULONG call(int off, ULONG d0, ULONG d1, ULONG a0, ULONG a1)
{ register struct Library *b __asm("a6") = M; register ULONG r __asm("d0") = d0; register ULONG m __asm("d1") = d1;
  register ULONG x __asm("a0") = a0; register ULONG y __asm("a1") = a1; register ULONG f __asm("a2") = (ULONG)M + off;
  __asm volatile("jsr a2@" : "+r"(r), "+r"(m), "+r"(x), "+r"(y) : "r"(b), "r"(f) : "cc", "memory"); return r; }
#define Get(va, ph)       call(-36, 0, 0, va, (ULONG)(ph))
#define Set(va, ph, l, m) call(-42, l, m, va, ph)
#define OkInfo()            ((const struct OkMMUInfo *)call(-30, 0, 0, 0, 0))

extern LONG ok_super(void (*f)(), APTR arg);
extern void t_dma();
static struct { UBYTE *mem, *buf; ULONG len, write, cacr; } D;
static UBYTE *chip;
static int pass, fail;
static void check(const char *w, ULONG bad)
{ if (!bad) pass++; else { fail++; printf("FAIL %s (%lu)\n", w, bad); } fflush(stdout); }
static ULONG rnd(void) { static ULONG x = 4711; x = x * 1103515245 + 12345; return x >> 8; }
static void out_(UBYTE *mem, ULONG len) { D.mem = mem; D.buf = chip; D.len = len; D.write = 0; ok_super(t_dma, &D); }       /* memory -> device */
static void in_(UBYTE *mem, UBYTE *from, ULONG len) { D.mem = mem; D.buf = from; D.len = len; D.write = 1; ok_super(t_dma, &D); }
static UBYTE *other;
static volatile ULONG sink;
static void evict(void) { ULONG i, s = 0; for (i = 0; i < 32768; i += 4) s += *(volatile ULONG *)(other + i); sink = s; }  /* everything else out of the cache */

#define SIZE 0x10000UL
static UBYTE *m, model[SIZE + 64];

/* one transfer into memory, with the CPU busy next to it. calls = 0: without CachePreDMA/PostDMA */
static ULONG into(ULONG o, ULONG n, int calls, ULONG *lost)
{
    ULONG i, l = n, p, bad = 0, half = n / 2, a = o & ~15UL, e = (o + n + 15) & ~15UL;
    for (i = a; i < e; i++) m[i] = model[i] = rnd();            /* the lines are dirty */
    for (i = 0; i < n; i++) chip[i] = model[o + i] = rnd();
    p = (ULONG)m + o;
    if (calls) { p = (ULONG)CachePreDMA(m + o, (LONG *)&l, 0); if (p != (ULONG)m + o || l != n) return 9999999; }
    for (i = a; i < o; i++) m[i] = model[i] = rnd();            /* neighbours in the same line */
    in_((UBYTE *)p, chip, half);
    for (i = o + n; i < e; i++) m[i] = model[i] = rnd();
    for (i = a; i < e; i += 4) sink += *(volatile ULONG *)(m + i);       /* somebody reads too early */
    if (rnd() & 1) evict();
    in_((UBYTE *)p + half, chip + half, n - half);
    for (i = a; i < o; i++) m[i] = model[i] = rnd();
    if (calls) { l = n; CachePostDMA(m + o, (LONG *)&l, 0); }
    for (i = o; i < o + n; i++) bad += m[i] != model[i];
    for (i = a; i < o; i++) *lost += m[i] != model[i];
    for (i = o + n; i < e; i++) *lost += m[i] != model[i];
    evict();                                                    /* and in memory, when the lines have left */
    for (i = a; i < e; i++) bad += m[i] != model[i];
    return bad;
}

/* into memory that the CPU has just read. Small and compared with chip RAM only: the 68030's cache has 256 bytes, and any other
 * cached memory touched on the way would push the old contents out before they are noticed */
static ULONG little(int calls)
{
    ULONG o = rnd() % 4000, n = 4 + rnd() % 125, l = n, i, s = 0, bad = 0;
    UBYTE *a = m + o;
    volatile UBYTE *v = a, *c = chip;
    for (i = 0; i < n; i++) { v[i] = rnd(); chip[i] = ~v[i]; }
    if (calls) CachePreDMA(a, (LONG *)&l, 0);
    for (i = 0; i < n; i++) s += v[i];
    in_(a, chip, n);
    if (calls) CachePostDMA(a, (LONG *)&l, 0);
    for (i = 0; i < n; i++) bad += v[i] != c[i];
    sink = s;
    return bad;
}

static ULONG from(ULONG o, ULONG n, int calls)
{
    ULONG i, l = n, bad = 0; UBYTE *p = m + o;
    for (i = o; i < o + n; i++) m[i] = model[i] = rnd();
    if (calls) p = CachePreDMA(m + o, (LONG *)&l, DMA_ReadFromRAM);
    out_(p, n);
    for (i = 0; i < n; i++) bad += chip[i] != model[o + i];
    if (calls) CachePostDMA(m + o, (LONG *)&l, DMA_ReadFromRAM);
    return bad;
}

static ULONG modes(ULONG want) { ULONG i, v = 0; for (i = 0; i < SIZE; i += 4096) v += Get((ULONG)m + i, 0) != want; return v; }

static volatile ULONG ibad, idone;
static ULONG intcode(void)
{
    LONG l = 100; APTR p = CachePreDMA(m + 20, &l, 0);
    ibad = p != m + 20 || l != 100; CachePostDMA(m + 20, &l, 0); idone = 1; return 0;
}
static ULONG tick(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }

int main(int argc, char **argv)
{
    const struct OkMMUInfo *i;
    ULONG cacr = CacheControl(CACRF_EnableD, CACRF_EnableD);    /* 3.1 leaves the data cache off until SetPatch */
    ULONG mem, cb, k, v, x, n, l, ph, was, seen = 0;
    static ULONG len[70];
    static struct Interrupt si;
    if (argc < 2 || !(M = OpenLibrary(argv[1], 1))) { puts("dmatest: cannot open the library"); return 20; }
    i = OkInfo(); was = i->state;
    printf("CPU 680%d, okmmu.library %d.%d\n", i->cpu, M->lib_Version, M->lib_Revision);
    if (was != OKS_OFF && was != OKS_OURS) { puts("dmatest: no MMU for us, 0 PASS, 0 FAIL"); return 0; }
    chip = AllocMem(SIZE, MEMF_CHIP); mem = (ULONG)AllocMem(SIZE + 4096, MEMF_FAST); other = AllocMem(32768, MEMF_FAST | MEMF_CLEAR);
    if (!chip || !mem || !other) { puts("dmatest: no memory"); return 20; }
    m = (UBYTE *)((mem + 4095) & ~4095UL);
    call(-66, 0, 0, 0, 0); check("Copyback, Enable", call(-48, 0, 0, 0, 0));
    cb = i->cpu < 40 ? OKM_THROUGH : OKM_COPYBACK;
    check("copyback", modes(cb));

    for (v = k = 0; k < 20; k++) v += from(rnd() % 4000, 1 + rnd() % 2000, 0);
    for (x = l = k = 0; k < 20; k++) x += into(rnd() % 4000, 1 + rnd() % 2000, 0, &l);
    printf("without the calls: %lu bytes wrong on the way out, %lu on the way in, %lu lost beside it\n", v, x, l);
    for (n = k = 0; k < 50; k++) n += little(0);
    printf("small ones: %lu bytes wrong\n", n);
    seen = v || x || l || n;
    for (n = k = 0; k < 500; k++) n += little(1);
    check("small ones, just read", n);

    for (v = k = 0; k < 200; k++) v += from(rnd() % 8000, 1 + rnd() % (k & 7 ? 600 : 9000), 1);
    check("memory to device", v);
    for (v = l = k = 0; k < 200; k++) v += into(rnd() % 8000, 1 + rnd() % (k & 7 ? 600 : 9000), 1, &l);
    check("device to memory", v); check("the neighbours", l);
    for (v = l = k = 0; k < 60; k++) v += into((rnd() % 500) * 16, 512 << (k % 5), 1, &l);
    check("whole lines", v + l);
    check("pages as before", modes(cb));

    /* many at once, all in the same few pages, ended in another order */
    for (k = 0; k < 60; k++) { len[k] = 90; CachePreDMA(m + k * 100 + 3, (LONG *)&len[k], 0); }
    if (cb == OKM_COPYBACK) check("held", Get((ULONG)m, 0) != OKM_NOCACHE_NS || Get((ULONG)m + 4096, 0) != OKM_NOCACHE_NS);
    for (k = 0; k < 60; k++) if (k != 7) { n = (k * 7) % 60; if (n != 49) CachePostDMA(m + n * 100 + 3, (LONG *)&len[n], 0); }
    k = 49; CachePostDMA(m + 49 * 100 + 3, (LONG *)&len[49], 0);
    check("60 at once: pages as before", modes(cb));
    l = 90; CachePreDMA(m + 3, (LONG *)&l, 0); CachePreDMA(m + 3, (LONG *)&l, 0);
    CachePostDMA(m + 3, (LONG *)&l, 0); v = Get((ULONG)m, 0);
    CachePostDMA(m + 3, (LONG *)&l, 0); if (cb == OKM_COPYBACK) check("counted", v != OKM_NOCACHE_NS || Get((ULONG)m, 0) != cb);
    l = 90; CachePreDMA(m + 3, (LONG *)&l, 0); l = 0; CachePostDMA(m + 3, (LONG *)&l, 0);
    check("ended with another length", modes(cb));
    l = 90; CachePreDMA(m + 3, (LONG *)&l, 0); CachePostDMA(m + 200, (LONG *)&l, 0); CachePostDMA(m + 3, (LONG *)&l, DMA_ReadFromRAM);
    if (cb == OKM_COPYBACK) check("somebody else's end changes nothing", Get((ULONG)m, 0) != OKM_NOCACHE_NS);
    Set((ULONG)m, (ULONG)m, 4096, OKM_COPYBACK);
    if (cb == OKM_COPYBACK) check("SetMap leaves it held", Get((ULONG)m, 0) != OKM_NOCACHE_NS);
    CachePostDMA(m + 3, (LONG *)&l, DMA_NoModify); check("NoModify ends it", modes(cb));
    l = 90; CachePreDMA(m + 3, (LONG *)&l, 0); Set((ULONG)m, (ULONG)m, 4096, OKM_THROUGH); CachePostDMA(m + 3, (LONG *)&l, 0);
    check("a new mode stays", Get((ULONG)m, 0) != OKM_THROUGH);
    for (v = l = k = 0; k < 40; k++) v += into(rnd() % 3000, 1 + rnd() % 600, 1, &l);
    if (v + l) printf("  (%lu in the buffer, %lu beside it)\n", v, l);
    check("written through", v + l);
    for (v = l = k = 0; k < 40; k++) v += into((rnd() % 750) * 4, 4 + (rnd() % 150) * 4, 1, &l);
    check("written through, whole longs", v + l);
    Set((ULONG)m, (ULONG)m, 4096, OKM_COPYBACK);

    /* moved pages */
    Set((ULONG)m + 0x1000, (ULONG)m + 0x5000, 4096, OKM_COPYBACK); Set((ULONG)m + 0x2000, (ULONG)m + 0x6000, 4096, OKM_COPYBACK);
    for (k = 0; k < 0x3000; k++) m[k] = k * 7 + (k >> 8);
    l = 0x2100; ph = (ULONG)CachePreDMA(m + 0xF10, (LONG *)&l, DMA_ReadFromRAM);
    check("ends where the memory jumps", ph != (ULONG)m + 0xF10 || l != 0xF0);
    out_((UBYTE *)ph, l); for (v = k = 0; k < l; k++) v += chip[k] != (UBYTE)((0xF10 + k) * 7 + ((0xF10 + k) >> 8));
    l = 0x2010; ph = (ULONG)CachePreDMA(m + 0x1000, (LONG *)&l, DMA_ReadFromRAM | DMA_Continue);
    check("the next piece", ph != (ULONG)m + 0x5000 || l != 0x2000);
    out_((UBYTE *)ph, l); for (k = 0; k < l; k++) v += chip[k] != (UBYTE)((0x1000 + k) * 7 + ((0x1000 + k) >> 8));
    check("its contents", v);
    for (k = 0; k < 0x2000; k++) chip[k] = k * 5;
    l = 0x1001; ph = (ULONG)CachePreDMA(m + 0xFF1, (LONG *)&l, 0); n = l; in_((UBYTE *)ph, chip, l);
    l = 0x1001 - n; ph = (ULONG)CachePreDMA(m + 0xFF1 + n, (LONG *)&l, DMA_Continue); in_((UBYTE *)ph, chip + n, l);
    check("in two pieces", n + l != 0x1001);
    l = 0x1001; CachePostDMA(m + 0xFF1, (LONG *)&l, 0);
    for (v = k = 0; k < 0x1001; k++) v += m[0xFF1 + k] != (UBYTE)(k * 5);
    check("arrived", v); check("both ends given back", modes(cb));
    Set((ULONG)m + 0x1000, (ULONG)m + 0x1000, 0x2000, OKM_COPYBACK);

    l = 1000; check("chip RAM", CachePreDMA(chip + 1, (LONG *)&l, 0) != chip + 1 || l != 1000 || Get((ULONG)chip, 0) != OKM_NOCACHE);
    CachePostDMA(chip + 1, (LONG *)&l, 0);
    l = 0; check("nothing", CachePreDMA(m + 1, (LONG *)&l, 0) != m + 1 || l); CachePostDMA(m + 1, (LONG *)&l, 0);
    si.is_Node.ln_Type = NT_INTERRUPT; si.is_Code = (void (*)())intcode; Cause(&si); Delay(2);
    check("from an interrupt", !idone || ibad || modes(cb));

    for (k = 0; k < 4; k++) {                                   /* what it costs */
        static const ULONG sz[4] = { 512, 516, 4096, 65536 - 512 };
        ULONG t = tick();
        for (n = 0; n < 5000; n++) { l = sz[k]; CachePreDMA(m, (LONG *)&l, 0); l = sz[k]; CachePostDMA(m, (LONG *)&l, 0); }
        t = tick() - t; printf("%5lu bytes: %lu us for both calls\n", sz[k], t * 4);
    }
    /* more than there is room for: slow, never wrong */
    for (k = 0; k < 70; k++) { len[k] = 90; CachePreDMA(m + k * 100 + 3, (LONG *)&len[k], 0); }
    for (k = 0; k < 70; k++) CachePostDMA(m + k * 100 + 3, (LONG *)&len[k], 0);
    if (cb == OKM_COPYBACK) check("too many: not cached for good", Get((ULONG)m + 6500, 0) != OKM_NOCACHE_NS);
    Set((ULONG)m, (ULONG)m, SIZE, OKM_COPYBACK); check("SetMap mends that", modes(cb));
    if (was == OKS_OFF) {
        call(-54, 0, 0, 0, 0); l = 100; check("off: exec's own", CachePreDMA(m, (LONG *)&l, 0) != m || l != 100); CachePostDMA(m, (LONG *)&l, 0);
        if (argc < 3) call(-48, 0, 0, 0, 0);
    }
    CacheControl(cacr, CACRF_EnableD);
    FreeMem((APTR)mem, SIZE + 4096); FreeMem(chip, SIZE); FreeMem(other, 32768);
    printf("dmatest: %d PASS, %d FAIL, cache: %s\n", pass, fail, seen ? "seen" : "not seen");
    return fail ? 10 : 0;
}
