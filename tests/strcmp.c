/* SPDX-License-Identifier: MPL-2.0 */
/* strcmp - the calls of a mathieeesingtrans.library, like dtrcmp: LIB map SEED COUNT [FROM TO [tell]] | LIB speed. LIB: the library, or "ours", "cpu", "fpu", "fpx", the ones linked in (src/singtrans).
 * Test:str.bin: 10 longs for each answer: op, x, 0, y, 0, result, 0, second result, 0, condition codes and changed registers */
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
extern const APTR str0[], str20[], strfpu[], strfpx[];
#ifdef NOFPU
#define LINKED (cpu ? str20 : str0)
#else
#define LINKED (fpx ? strfpx : fpu ? strfpu : cpu ? str20 : str0)
#endif
#endif
static struct Library *lib; static ULONG seed; static BOOL ours, cpu, fpu, fpx;
static ULONG fpcr(LONG set) { register ULONG r __asm("d0") = set; __asm volatile(".chip 68030\n tst.l d0\n bmi 1f\n .short 0xF200,0x9000\n1: .short 0xF200,0xB000\n .chip 68000" : "+d"(r) : : "cc"); return r; }
static ULONG rnd(void) { ULONG x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return seed = x; }
static int rn(int n) { return (UWORD)(rnd() >> 7) % n; }
static const ULONG special[] = { 0, 0x3F800000, 0x3F000000, 0x3F800001, 0x3F7FFFFF, 0x40000000, 0x40400000, 0x3FC00000, 0x40200000, 0x7F7FFFFF, 0x7F800000, 0x7FC00000, 0x7F800001, 0x00800000, 0x007FFFFF, 1, 0x33800000, 0x39800000, 0x3EAAAAAB, 0x40490FDB, 0x3FC90FDB, 0x3F490FDB, 0x4096CBE4, 0x49742400,
    0x42B17217, 0x42B17218, 0x42B2D4FC, 0x42B2D4FD, 0x42AEAC50, 0x42CFF1B5, 0x42CFF1B6, 0x42C80000, 0x41200000, 0x3F317218, 0x3DCCCCCD, 0x4B800000 };
#define NS (int)(sizeof(special) / sizeof(special[0]))
static void number(int op, ULONG *a, ULONG *b)
{
    int k = rn(10), e; *a = rnd(); *b = rnd();
    if (k == 0) return;                                     /* any exponent */
    e = 127 - 6 + rn(12);
    if (op == ASIN || op == ACOS) e = k < 3 ? 126 : 126 - rn(14);
    else if (op >= SINH && op <= EXP) e = k < 7 ? 127 - 4 + rn(11) : 127 - rn(28);
    else if (op == ATAN) e = 127 - 14 + rn(28);
    else if (op <= SINCOS) e = k < 6 ? 127 - 4 + rn(10) : k < 8 ? 127 - rn(16) : 127 + rn(128);
    else if (op == SQRT || op == TIEEE || op == FIEEE) e = rnd() & 0xff;
    else if (op == LOG || op == LOG10 || op == POW) { if (k < 3) e = 126 + rn(2); else if (k < 5) e = rnd() & 0xff; }
    *a = *a & 0x807fffff | (ULONG)e << 23;
    if ((op == LOG || op == LOG10) && k == 6) *a = rn(2) ? 0x3f800000 + (rnd() >> 9 + rn(23)) : 0x3f800000 - (rnd() >> 9 + rn(23));
    if (op == POW) { if (rn(8)) *a &= 0x7fffffff; e = 127 + 5 - rn(12); if (*a >= 0x3f000000 && *a < 0x40000000 && rn(2)) e += rn(4);
        *b = *b & 0x807fffff | (ULONG)e << 23; if (rn(4) == 0) { *a = (rn(2) ? 0x3f800000 : 0x3f400000) | *a & 0x1fffff; *b = *b & 0x807fffff | (ULONG)(127 + 5 + rn(7)) << 23; } else if (rn(5) == 0) *b = *b & 0x80000000 | (0x3f800000 + ((ULONG)rn(5) << 23)) | (rn(8) << 20); }
    if ((op == LOG || op == LOG10 || op == SQRT) && rn(16)) *a &= 0x7fffffff;
}
static void one(struct Call *c, int op, ULONG a, ULONG b, ULONG *second)
{
    c->base = lib; c->f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
    if (ours) c->f = LINKED[op];
#endif
    c->in[0] = a; c->in[1] = b; c->in[2] = 0x22222222; c->in[3] = 0x33333333; docall2(c, second);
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
    fpu = !strcmp(v[1], "fpu"); fpx = !strcmp(v[1], "fpx"); cpu = !strcmp(v[1], "cpu"); ours = cpu || fpu || fpx || !strcmp(v[1], "ours"); bas = ours ? NULL : OpenLibrary("Test:mathieeesingbas.library", 0);
    if (!(lib = OpenLibrary(ours ? "dos.library" : v[1], 0))) { printf("no %s\nended\n", v[1]); return 20; }
    printf("%s", ours ? "ours\n" : (char *)lib->lib_IdString); printf("flags %04lx\n", (LONG)SysBase->AttnFlags); if (has) printf("FPCR %04lx, with the library open %04lx\n", cr, fpcr(-1));
    if (c > 4 && !strcmp(v[2], "map")) {
        LONG n = atol(v[4]), t; int from = c > 5 ? atol(v[5]) : 0, to = c > 6 ? atol(v[6]) : OPS; ULONG size = 40 * ((n + 2 * NS) * (to - from) + 4 * NS * NS), *m = AllocMem(size, 0), *q = m; BPTR f; struct Call r; if (!m) { printf("no memory\nended\n"); return 20; }
        for (op = from; op < to; op++) for (seed = atol(v[3]) * 7919 + 1 + op, t = 0; t < n + (op == POW ? 4 * NS * NS : 2 * NS); t++) { ULONG a, b, second[2]; LONG s = t - n;
            if (s >= 0) { a = special[s % NS]; s /= NS; if (s & 1) a |= 0x80000000; s >>= 1; b = special[s % NS]; if (s >= NS) b |= 0x80000000; }
            else number(op, &a, &b);
            if (c > 7) printf("%s %08lx %08lx\n", names[op], a, b);
            second[0] = second[1] = 0; one(&r, op, a, b, second); q[0] = op; q[1] = a; q[2] = 0; q[3] = b; q[4] = 0; q[5] = r.out[0]; q[6] = 0; q[7] = second[0]; q[8] = 0; q[9] = state(&r); q += 10; }
        f = Open("Test:str.bin", MODE_NEWFILE); Write(f, m, (UBYTE *)q - (UBYTE *)m); Close(f); printf("%ld answers\n", (LONG)(q - m) / 10); FreeMem(m, size);
    }
    if (!strcmp(v[2], "speed")) {
        static const ULONG a[][4] = { { 0x3F1D70A4, 0x40400000 }, { 0x3FAAAAAB, 0x402DF854 }, { 0x3E47AE14, 0x3F000000 } }; ULONG none = clocks(nothing, a[0]);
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
