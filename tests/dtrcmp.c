/* SPDX-License-Identifier: MPL-2.0 */
/* dtrcmp - the calls of a mathieeedoubtrans.library: the first word is the library's name or path; "ours", "cpu", "fpu" and "fpx" are the ones linked in (src/doubtrans): integer for a 68000, for a 68020 to 68040, 68881/68882, 68040/68060
 *   LIB map SEED COUNT [FROM TO [tell]]   answers to Test:dtr.bin: op, a, b (2 longs each), result, second result (2 longs each), condition codes and which registers changed, for dtrtest.py
 *   LIB speed                      clocks of a 7.09 MHz 68000 for each call
 * opens mathieeedoubbas.library in Test: first if it is there */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
struct Call { APTR f, base; ULONG in[4], out[8], a[5]; UBYTE n, z, v, c; };
void docall2(struct Call *c, ULONG *second); void loopcall3(APTR f, struct Library *base, const ULONG *in, LONG times, ULONG *second); void nothing(void);
enum { ATAN, SIN, COS, TAN, SINCOS, SINH, COSH, TANH, EXP, LOG, POW, SQRT, TIEEE, FIEEE, ASIN, ACOS, LOG10, OPS };
static const char *names[] = { "Atan", "Sin", "Cos", "Tan", "Sincos", "Sinh", "Cosh", "Tanh", "Exp", "Log", "Pow", "Sqrt", "Tieee", "Fieee", "Asin", "Acos", "Log10" };
#ifdef OURS
extern const APTR dtr0[], dtr20[], dtrfpu[], dtrfpx[];
#ifdef NOFPU
#define LINKED (cpu ? dtr20 : dtr0)
#else
#define LINKED (fpx ? dtrfpx : fpu ? dtrfpu : cpu ? dtr20 : dtr0)
#endif
#endif
static struct Library *lib; static ULONG seed; static BOOL ours, cpu, fpu, fpx;
static ULONG fpcr(LONG set) { register ULONG r __asm("d0") = set; __asm volatile(".chip 68030\n tst.l d0\n bmi 1f\n .short 0xF200,0x9000\n1: .short 0xF200,0xB000\n .chip 68000" : "+d"(r) : : "cc"); return r; }
static ULONG rnd(void) { ULONG x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return seed = x; }
static int rn(int n) { return (UWORD)(rnd() >> 7) % n; }
static const ULONG special[][2] = { { 0, 0 }, { 0x3FF00000, 0 }, { 0x3FE00000, 0 }, { 0x3FF00000, 1 }, { 0x3FEFFFFF, 0xFFFFFFFF }, { 0x40000000, 0 }, { 0x40080000, 0 }, { 0x3FF80000, 0 }, { 0x40040000, 0 }, { 0x7FEFFFFF, 0xFFFFFFFF }, { 0x7FF00000, 0 }, { 0x7FF80000, 0 },
    { 0x7FF00000, 1 }, { 0x00100000, 0 }, { 0x000FFFFF, 0xFFFFFFFF }, { 0, 1 }, { 0x3CA00000, 0 }, { 0x3E400000, 0 }, { 0x3FD55555, 0x55555555 }, { 0x400921FB, 0x54442D18 }, { 0x3FF921FB, 0x54442D18 }, { 0x3FE921FB, 0x54442D18 }, { 0x4012D97C, 0x7F3321D2 }, { 0x412E8480, 0 },
    { 0x44B52D02, 0xC7E14AF6 }, { 0x40862E42, 0xFEFA39EF }, { 0x40862E42, 0xFEFA39F0 }, { 0x40874910, 0xD52D3051 }, { 0x40874910, 0xD52D3053 }, { 0x4086232B, 0xDD7ABCD2 }, { 0x408633CE, 0x8FB9F87D }, { 0x408633CE, 0x8FB9F87E }, { 0x40590000, 0 }, { 0x40240000, 0 }, { 0x3FE62E42, 0xFEFA39EF }, { 0x3FB99999, 0x9999999A } };
#define NS (int)(sizeof(special) / sizeof(special[0]))
static void number(int op, ULONG *a, ULONG *b)
{
    int k = rn(10), e; a[0] = rnd(); a[1] = rnd(); b[0] = rnd(); b[1] = rnd();
    if (k == 0) return;                                     /* any exponent */
    e = 1023 - 6 + rn(12);
    if (op == ASIN || op == ACOS) e = k < 3 ? 1022 : 1022 - rn(28);
    else if (op >= SINH && op <= EXP) e = k < 7 ? 1023 - 4 + rn(14) : 1023 - rn(56);
    else if (op == ATAN) e = 1023 - 28 + rn(56);
    else if (op <= SINCOS) e = k < 6 ? 1023 - 4 + rn(10) : k < 8 ? 1023 - rn(30) : 1023 + rn(64);
    else if (op == SQRT) e = rnd() & 0x7ff;
    else if (op == TIEEE) e = 1023 - 160 + rn(320);
    else if (op == LOG || op == LOG10 || op == POW) { if (k < 3) e = 1022 + rn(2); else if (k < 5) e = rnd() & 0x7ff; }
    a[0] = a[0] & 0x800fffff | (ULONG)e << 20;
    if ((op == LOG || op == LOG10) && k == 6) { a[0] = 0x3ff00000; a[1] = 0; b[1] = rnd(); if (rn(2)) { a[0] = 0x3fefffff; a[1] = ~(b[1] >> rn(32)); } else { a[1] = b[1] >> rn(32); a[0] |= rn(2) ? rn(256) : 0; } }
    if (op == POW) { if (rn(8)) a[0] &= 0x7fffffff; e = 1023 + 8 - rn(16); if (a[0] >= 0x3fe00000 && a[0] < 0x40000000 && rn(2)) e += rn(6); b[0] = b[0] & 0x800fffff | (ULONG)e << 20; if (rn(4) == 0) { a[0] = (rn(2) ? 0x3ff00000 : 0x3fe80000) | a[0] & 0x3ffff; b[0] = b[0] & 0x800fffff | (ULONG)(1023 + 8 + rn(8)) << 20; } else if (rn(5) == 0) { b[1] = 0; b[0] = b[0] & 0x80000000 | (0x3ff00000 + ((ULONG)rn(5) << 20)) | (rn(8) << 17); } }
    if ((op == LOG || op == LOG10 || op == SQRT) && rn(16)) a[0] &= 0x7fffffff;
}
static void one(struct Call *c, int op, const ULONG *a, const ULONG *b, ULONG *second)
{
    c->base = lib; c->f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
    if (ours) c->f = LINKED[op];
#endif
    c->in[0] = a[0]; c->in[1] = a[1]; c->in[2] = b[0]; c->in[3] = b[1]; docall2(c, second);
}
static ULONG state(struct Call *c)
{
    static const ULONG w[] = { 0x44444444, 0x55555555, 0x66666666, 0x77777777, 0x2a2a2a2a, 0x3a3a3a3a, 0x4a4a4a4a, 0x5a5a5a5a }; ULONG r = (c->n & 8) | (c->z & 4) | (c->v & 2) | (c->c & 1), *p = c->out + 4; int i;
    if (c->out[2] != c->in[2]) r |= 0x100; if (c->out[3] != c->in[3]) r |= 0x200; for (i = 0; i < 8; i++) if (p[i] != w[i]) r |= 0x400 << i; return r;
}
static ULONG clocks(APTR f, const ULONG *in)
{
    static ULONG second[2]; struct DateStamp d0, d; LONG t, n = 4; do { n <<= 1; DateStamp(&d0); do { DateStamp(&d); } while (d.ds_Tick == d0.ds_Tick); d0 = d; loopcall3(f, lib, in, n, second); DateStamp(&d); t = (d.ds_Minute - d0.ds_Minute) * 3000 + d.ds_Tick - d0.ds_Tick; } while (t < 12);
    return (ULONG)t * 141870 / n;
}
void __chkabort(void) { }
int main(int c, char **v)
{
    int i, op; ULONG cr = 0; struct Library *bas; BOOL has = (SysBase->AttnFlags & 0x70) != 0; if (c < 3) return 20; setvbuf(stdout, NULL, _IOLBF, 0); if (has) cr = fpcr(-1);
    fpu = !strcmp(v[1], "fpu"); fpx = !strcmp(v[1], "fpx"); cpu = !strcmp(v[1], "cpu"); ours = cpu || fpu || fpx || !strcmp(v[1], "ours"); bas = ours ? NULL : OpenLibrary("Test:mathieeedoubbas.library", 0);
    if (!(lib = OpenLibrary(ours ? "dos.library" : v[1], 0))) { printf("no %s\nended\n", v[1]); return 20; }
    printf("%s", ours ? "ours\n" : (char *)lib->lib_IdString); printf("flags %04lx\n", (LONG)SysBase->AttnFlags); if (has) printf("FPCR %04lx, with the library open %04lx\n", cr, fpcr(-1));
    if (c > 4 && !strcmp(v[2], "map")) {
        LONG n = atol(v[4]), t; int from = c > 5 ? atol(v[5]) : 0, to = c > 6 ? atol(v[6]) : OPS; ULONG size = 40 * ((n + 2 * NS) * (to - from) + 4 * NS * NS), *m = AllocMem(size, 0), *q = m; BPTR f; struct Call r; if (!m) { printf("no memory\nended\n"); return 20; }
        for (op = from; op < to; op++) for (seed = atol(v[3]) * 7919 + 1 + op, t = 0; t < n + (op == POW ? 4 * NS * NS : 2 * NS); t++) { ULONG a[2], b[2], second[2]; LONG s = t - n;
            if (s >= 0) { a[0] = special[s % NS][0]; a[1] = special[s % NS][1]; s /= NS; if (s & 1) a[0] |= 0x80000000; s >>= 1; b[0] = special[s % NS][0]; b[1] = special[s % NS][1]; if (s >= NS) b[0] |= 0x80000000; }
            else number(op, a, b);
            if (c > 7) printf("%s %08lx%08lx %08lx%08lx\n", names[op], a[0], a[1], b[0], b[1]);
            second[0] = second[1] = 0; one(&r, op, a, b, second); q[0] = op; q[1] = a[0]; q[2] = a[1]; q[3] = b[0]; q[4] = b[1]; q[5] = r.out[0]; q[6] = r.out[1]; q[7] = second[0]; q[8] = second[1]; q[9] = state(&r); q += 10; }
        f = Open("Test:dtr.bin", MODE_NEWFILE); Write(f, m, (UBYTE *)q - (UBYTE *)m); Close(f); printf("%ld answers\n", (LONG)(q - m) / 10); FreeMem(m, size);
    }
    if (!strcmp(v[2], "speed")) {
        static const ULONG a[][4] = { { 0x3FE3AE14, 0x7AE147AE, 0x40080000, 0 }, { 0x3FF55555, 0x55555555, 0x4005BF0A, 0x8B145769 }, { 0x3FC8F5C2, 0x8F5C28F6, 0x3FE00000, 0 } }; ULONG none = clocks(nothing, a[0]);
        printf("clocks of 7.09 MHz: 0.615, 1.333 (to the power of 3, 2.718), 0.195\n");
        for (op = 0; op < OPS; op++) { APTR f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
            if (ours) f = LINKED[op];
#endif
            printf("%-6s", names[op]); for (i = 0; i < 3; i++) printf(" %6ld", (LONG)(clocks(f, a[i]) - none)); printf("\n"); }
    }
    if (has) cr = fpcr(-1); CloseLibrary(lib); if (bas) CloseLibrary(bas); if (has) printf("FPCR before closing %04lx, after %04lx\n", cr, fpcr(-1));
    if (!ours) { APTR m = AllocMem(0x7ffffff0, 0); char *n = v[1] + strlen(v[1]); BOOL here; while (n > v[1] && n[-1] != ':' && n[-1] != '/') n--; Forbid(); here = FindName(&SysBase->LibList, n) != NULL; Permit(); printf("%s\n", here ? "still in memory" : "out of memory again"); if (m) FreeMem(m, 0x7ffffff0); }
    printf("ended\n"); return 0;
}
