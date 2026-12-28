/* SPDX-License-Identifier: MPL-2.0 */
/* cpuregs [PCR=hex] [CACR=hex] [BENCH] - the 68040's and 68060's control registers: shows them, writes them, shows what is
 * left after exec's own cache calls, and times a few loops (1/50 s ticks; less is faster). For experiments only: what it
 * writes stays until the reset. A 68060's PCR: bit 0 superscalar, 1 FPU off, 5 no store/load bypass.
 * CACR: 31 data cache, 29 store buffer, 27 half data cache, 23 branch cache, 15 code cache. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/memory.h>
#include <exec/execbase.h>

extern LONG ok_super(void (*f)(), APTR arg);
extern void ok_probe(), cr_get(), cr_set();
static struct { ULONG pcr, tc, a, b, tt[4]; UBYTE has60, hastc, fpu, pad; ULONG vec[256]; } R;
static ULONG r[3];

static void show(const char *what) { ok_super(cr_get, r); printf("%-24s PCR $%08lx CACR $%08lx\n", what, r[0], r[1]); fflush(stdout); }
static ULONG tick(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static volatile ULONG sink;

static ULONG calc(ULONG n) { ULONG a = 1, b = 2, c = 3, d = 4; while (n--) { a += b; c ^= d; b += 7; d += c; a ^= n; c += 3; } return a ^ b ^ c ^ d; }
static ULONG jumps(ULONG n) { ULONG a = 0; while (n--) { if (n & 1) a += 3; else a ^= n; if (n & 2) a -= 5; if (n & 4) a += n; } return a; }
static ULONG reads(ULONG *p, ULONG n, ULONG k) { ULONG s = 0, i; while (k--) for (i = 0; i < n; i++) s += p[i]; return s; }
static void writes(volatile ULONG *p, ULONG n, ULONG k) { ULONG i; while (k--) for (i = 0; i < n; i++) { p[i] = k + i; } }
/* the same address written and read back at once: the store/load bypass */
static ULONG bypass(volatile ULONG *p, ULONG n) { ULONG s = 0; while (n--) { p[n & 63] = n; s += p[n & 63]; } return s; }

int main(int argc, char **argv)
{
    int i, bench = 0, set = 0;
    ULONG t, *big, *small;

    if (!(SysBase->AttnFlags & AFF_68040)) { puts("cpuregs: for the 68040 and 68060"); return 20; }
    ok_super(ok_probe, &R);
    r[2] = R.has60;
    show("now");
    for (i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "PCR=", 4)) { r[0] = strtoul(argv[i] + 4, 0, 16); set = 1; }
        else if (!strncmp(argv[i], "CACR=", 5)) { r[1] = strtoul(argv[i] + 5, 0, 16); set = 1; }
        else if (!strcmp(argv[i], "BENCH")) bench = 1;
        else { puts("Usage: cpuregs [PCR=hex] [CACR=hex] [BENCH]"); return 20; }
    }
    if (set) { ok_super(cr_set, r); show("written"); }
    CacheClearU(); show("after CacheClearU");
    CacheControl(0, 0); show("after CacheControl(0,0)");
    CacheControl(0, CACRF_EnableD); CacheControl(CACRF_EnableD, CACRF_EnableD); show("data cache off and on");
    if (!bench) return 0;
    if (!(big = AllocMem(1 << 20, MEMF_FAST)) || !(small = AllocMem(4096, MEMF_FAST))) return 20;
#define T(name, x) t = tick(); x; t = tick() - t; printf("%s %ld  ", name, t); fflush(stdout)
    T("calc", sink = calc(6000000));
    T("jumps", sink = jumps(5000000));
    T("read-cached", sink = reads(small, 1024, 5000));
    T("read-1MB", sink = reads(big, 1 << 18, 12));
    T("write-4KB", writes(small, 1024, 4000));
    T("write-1MB", writes(big, 1 << 18, 12));
    T("bypass", sink = bypass(small, 5000000));
    puts("");
    FreeMem(big, 1 << 20); FreeMem(small, 4096);
    return 0;
}