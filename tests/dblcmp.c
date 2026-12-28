/* SPDX-License-Identifier: MPL-2.0 */
/* dblcmp - the calls of a mathieeedoubbas.library: the first word is the library's name or path, "ours" the one linked in (src/doubbas), "fpu" its calls with an FPU, "cpu" those for a 68020
 *   LIB map SEED COUNT [FROM TO]   answers to Test:dbl.bin: op, a, b (2 longs each), result, condition codes and which registers changed, for dbltest.py
 *   LIB trans TRANSLIB             what a mathieeedoubtrans.library answers on top of LIB, and whether that uses LIB
 *   LIB speed                      clocks of a 7.09 MHz 68000 for each call */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
struct Call { APTR f, base; ULONG in[4], out[8], a[5]; UBYTE n, z, v, c; };
void docall(struct Call *c); void loopcall2(APTR f, struct Library *base, const ULONG *in, LONG times); void nothing(void);
enum { FIX, FLT, CMP, TST, ABS, NEG, ADD, SUB, MUL, DIV, FLOOR, CEIL, OPS };
static const char *names[] = { "Fix", "Flt", "Cmp", "Tst", "Abs", "Neg", "Add", "Sub", "Mul", "Div", "Floor", "Ceil" };
#ifdef OURS
extern const APTR ourcalls[], fpucalls[], cpucalls[];
#define LINKED (cpu ? cpucalls : fpu ? fpucalls : ourcalls)
#endif
static struct Library *lib; static ULONG seed; static BOOL ours, fpu, cpu;
static ULONG fpcr(LONG set) { register ULONG r __asm("d0") = set; __asm volatile(".chip 68030\n tst.l d0\n bmi 1f\n .short 0xF200,0x9000\n1: .short 0xF200,0xB000\n .chip 68000" : "+d"(r) : : "cc"); return r; }
static ULONG rnd(void) { ULONG x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return seed = x; }
static int rn(int n) { return (UWORD)(rnd() >> 7) % n; }
static const ULONG special[][2] = { { 0, 0 }, { 0x3FF00000, 0 }, { 0x3FE00000, 0 }, { 0x3FF00000, 1 }, { 0x3FEFFFFF, 0xFFFFFFFF }, { 0x40000000, 0 }, { 0x40080000, 0 }, { 0x3FF80000, 0 }, { 0x40040000, 0 }, { 0x7FEFFFFF, 0xFFFFFFFF }, { 0x7FF00000, 0 }, { 0x7FF80000, 0 },
    { 0x7FF00000, 1 }, { 0x7FFFFFFF, 0xFFFFFFFF }, { 0x00100000, 0 }, { 0x000FFFFF, 0xFFFFFFFF }, { 0, 1 }, { 0x00080000, 0 }, { 0x00200000, 0 }, { 0x41DFFFFF, 0xFFC00000 }, { 0x41DFFFFF, 0xFFE00000 }, { 0x41DFFFFF, 0xFFFFFFFF }, { 0x41E00000, 0 }, { 0x41E00000, 0x00200000 },
    { 0x41E00000, 0x00100000 }, { 0x41F00000, 0 }, { 0x43300000, 0 }, { 0x43300000, 1 }, { 0x43200000, 1 }, { 0x43400000, 0 }, { 0x3CA00000, 0 }, { 0x3CB00000, 0 }, { 0x3FD55555, 0x55555555 }, { 0x400921FB, 0x54442D18 }, { 0x3FF00000, 0x80000000 }, { 0x412E8480, 0 }, { 0x412E8481, 0 } };
#define NS (int)(sizeof(special) / sizeof(special[0]))
static void number(ULONG *q)
{
    int k = rn(16); if (k == 0) { k = rn(NS); q[0] = special[k][0]; q[1] = special[k][1]; if (rn(2)) q[0] |= 0x80000000; return; }
    q[0] = rnd(); q[1] = rnd(); if (k < 6) { int e = 0x3E0 + rn(0x60); q[0] = q[0] & 0x800FFFFF | (ULONG)e << 20; if (k < 3) q[1] = 0; if (k < 2) q[0] &= 0xFFFF0000; if (k == 5) q[1] |= 0xFFFF0000, q[0] |= 0xFFFF; }
}
static void one(struct Call *c, int op, const ULONG *a, const ULONG *b)
{
    c->base = lib; c->f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
    if (ours) c->f = LINKED[op];
#endif
    c->in[0] = a[0]; c->in[1] = a[1]; c->in[2] = b[0]; c->in[3] = b[1]; docall(c);
}
static ULONG state(struct Call *c)
{
    static const ULONG w[] = { 0x44444444, 0x55555555, 0x66666666, 0x77777777, 0x2a2a2a2a, 0x3a3a3a3a, 0x4a4a4a4a, 0x5a5a5a5a }; ULONG r = (c->n & 8) | (c->z & 4) | (c->v & 2) | (c->c & 1), *p = c->out + 4; int i;
    if (c->out[2] != c->in[2]) r |= 0x100; if (c->out[3] != c->in[3]) r |= 0x200; for (i = 0; i < 8; i++) if (p[i] != w[i]) r |= 0x400 << i; return r;
}
static ULONG clocks(APTR f, const ULONG *in)
{
    struct DateStamp d0, d; LONG t, n = 16; do { n <<= 1; DateStamp(&d0); do { DateStamp(&d); } while (d.ds_Tick == d0.ds_Tick); d0 = d; loopcall2(f, lib, in, n); DateStamp(&d); t = (d.ds_Minute - d0.ds_Minute) * 3000 + d.ds_Tick - d0.ds_Tick; } while (t < 20);
    return (ULONG)t * 14187 / (n / 10);
}
void __chkabort(void) { }
int main(int c, char **v)
{
    int i, op; ULONG cr = 0; BOOL has = (SysBase->AttnFlags & 0x70) != 0; if (c < 3) return 20; setvbuf(stdout, NULL, _IOLBF, 0); if (has) { cr = fpcr(-1); if (fpu) fpcr(0x80); } fpu = !strcmp(v[1], "fpu"); cpu = !strcmp(v[1], "cpu"); ours = fpu || cpu || !strcmp(v[1], "ours"); if (!(lib = OpenLibrary(ours ? "dos.library" : v[1], 0))) { printf("no %s\n", v[1]); return 20; }
    printf("%s", ours ? "ours\n" : (char *)lib->lib_IdString); printf("flags %04lx\n", (LONG)SysBase->AttnFlags);
    if (has) printf("FPCR %04lx, with the library open %04lx\n", cr, fpcr(-1));
    if (c > 4 && !strcmp(v[2], "map")) {
        LONG n = atol(v[4]), t; int from = c > 5 ? atol(v[5]) : 0, to = c > 6 ? atol(v[6]) : OPS; ULONG size = (n + NS * NS) * 32 * (to - from), *m = AllocMem(size, 0), *q = m; BPTR f; struct Call r; if (!m) { printf("no memory\n"); return 20; }
        for (op = from; op < to; op++) for (seed = atol(v[3]) * 7919 + 1 + op, t = 0; t < n + NS * NS; t++) { ULONG a[2], b[2]; BOOL two = op == CMP || op >= ADD && op <= DIV; if (!two && t == 2 * NS) t = NS * NS;
            if (t < NS * NS) { a[0] = special[t % NS][0]; a[1] = special[t % NS][1]; b[0] = special[t / NS][0]; b[1] = special[t / NS][1]; if (two ? rn(2) : t >= NS) a[0] |= 0x80000000; if (rn(2)) b[0] |= 0x80000000; }
            else { number(a); number(b); if (two && rn(2)) { ULONG e = (a[0] >> 20 & 0x7ff) + rn(120) - 60; b[0] = b[0] & 0x800fffff | (e & 0x7ff) << 20; if (!rn(8)) { b[0] = a[0] ^ (rn(2) << 31); if (rn(2)) b[1] = a[1] + rn(5) - 2; } }
                if (op == FIX || op >= FLOOR) if (rn(8)) a[0] = a[0] & 0x800fffff | (ULONG)(0x3fc + rn(56)) << 20; if (op == FLT) a[0] = (LONG)a[0] >> rn(32); }
            one(&r, op, a, b); q[0] = op; q[1] = a[0]; q[2] = a[1]; q[3] = b[0]; q[4] = b[1]; q[5] = r.out[0]; q[6] = r.out[1]; q[7] = state(&r); q += 8; }
        f = Open("Test:dbl.bin", MODE_NEWFILE); Write(f, m, (UBYTE *)q - (UBYTE *)m); Close(f); printf("%ld answers\n", (LONG)(q - m) / 8); FreeMem(m, size);
    }
    if (c > 3 && !strcmp(v[2], "trans")) {
        static const char *t[] = { "atan", "sin", "cos", "tan", 0, "sinh", "cosh", "tanh", "exp", "log", "pow", "sqrt", 0, 0, "asin", "acos", "log10" }; UWORD n = lib->lib_OpenCnt; struct Library *tl = OpenLibrary(v[3], 0); struct Call r; int k;
        if (!tl) { printf("no %s\nended\n", v[3]); return 20; } printf("%sopened %d times by it\n", (char *)tl->lib_IdString, lib->lib_OpenCnt - n);
        for (op = 0; op < 17; op++) if (t[op]) for (k = 1; k < NS; k++) { if (special[k][0] >= 0x40a00000 || special[k][0] < 0x3ca00000) continue; r.base = tl; r.f = (UBYTE *)tl - 30 - 6 * op; r.in[0] = special[k][0]; r.in[1] = special[k][1]; r.in[2] = 0x3FF80000; r.in[3] = 0; docall(&r); printf("%s %08lx%08lx %08lx%08lx\n", t[op], r.in[0], r.in[1], r.out[0], r.out[1]); }
        CloseLibrary(tl);
    }
    if (!strcmp(v[2], "speed")) {
        static const ULONG a[][4] = { { 0x400921FB, 0x54442D18, 0x3FF55555, 0x55555555 }, { 0x400921FB, 0x54442D18, 0xC005BF0A, 0x8B145769 }, { 0x40590000, 0, 0x401C0000, 0 }, }; ULONG none = clocks(nothing, a[0]);
        printf("clocks of 7.09 MHz: pi, 1.33; pi, -e; 100, 7\n");
        for (op = 0; op < OPS; op++) { APTR f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
            if (ours) f = LINKED[op];
#endif
            printf("%-6s", names[op]); for (i = 0; i < 3; i++) printf(" %6ld", (LONG)(clocks(f, a[i]) - none)); printf("\n"); }
    }
    if (has) cr = fpcr(-1); CloseLibrary(lib); if (has) printf("FPCR before closing %04lx, after %04lx\n", cr, fpcr(-1)); if (!ours) { APTR m = AllocMem(0x7ffffff0, 0); char *n = v[1] + strlen(v[1]); BOOL here; while (n > v[1] && n[-1] != ':' && n[-1] != '/') n--; Forbid(); here = FindName(&SysBase->LibList, n) != NULL; Permit(); printf("%s\n", here ? "still in memory" : "out of memory again"); if (m) FreeMem(m, 0x7ffffff0); }
    printf("ended\n"); return 0;
}
