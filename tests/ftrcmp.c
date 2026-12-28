/* SPDX-License-Identifier: MPL-2.0 */
/* ftrcmp - the calls of a mathtrans.library: the first word is the library's name or path, "ours" for the one linked in (src/mathtrans), "fpu" for its calls with a 68881
 *   LIB map SEED COUNT [FROM TO [tell]]   answers for COUNT numbers to each call, to the file Test:ftr.bin (op, a, b, result, condition codes, second result), for ftrtest.py
 *   LIB speed            clocks of a 7.09 MHz 68000 for each call */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
struct Call { APTR f, base; ULONG in[4], out[8], a[5]; UBYTE n, z, v, c; };
void docall(struct Call *c); void loopcall(APTR f, struct Library *base, ULONG a, ULONG b, LONG times); void nothing(void);
enum { ATAN, SIN, COS, TAN, SINCOS, SINH, COSH, TANH, EXP, LOG, POW, SQRT, TIEEE, FIEEE, ASIN, ACOS, LOG10, OPS };
static const char *names[] = { "Atan", "Sin", "Cos", "Tan", "Sincos", "Sinh", "Cosh", "Tanh", "Exp", "Log", "Pow", "Sqrt", "Tieee", "Fieee", "Asin", "Acos", "Log10" };
#ifdef OURS
extern const APTR ourcalls[], fpucalls[];
#endif
static struct Library *lib; static ULONG seed, second; static BOOL ours, fpu;
static ULONG rnd(void) { ULONG x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return seed = x; }
static int rn(int n) { return (UWORD)(rnd() >> 7) % n; }
static const ULONG special[] = { 0, 0x80000041, 0x800000C1, 0x80000040, 0x800000C0, 0x80000042, 0x800000C2, 0xC0000042, 0xFFFFFF7F, 0xFFFFFFFF, 0x80000001, 0x80000081, 0xFFFFFF40, 0xFFFFFFC0, 0x80000141, 0x800001C1, 0xC90FDB41, 0xC90FDBC1, 0xC90FDB42, 0xC90FDBC2,
    0xC90FDB40, 0xADF85442, 0xADF854C2, 0xA0000044, 0xC8000047, 0xB1721840, 0xB17218C0, 0xB504F341, 0xB504F340, 0xAE000047, 0xAE0000C7, 0xB1721747, 0xB1721847, 0xB17217C7, 0xB0000047, 0xB20000C7, 0x80000058, 0x80000158, 0x8000005F, 0x80000028, 0x800000A8, 0x80000033, 0x800000B3, 0xC90FDA41, 0xC90FDC41, 0x96CBE443, 0x90000044 };
#define NS (int)(sizeof(special) / sizeof(special[0]))
/* a number of the size the call is made for, now and then any other */
static ULONG number(int op)
{
    static const UBYTE lo[] = { 0x34, 0x30, 0x30, 0x30, 0x30, 0x34, 0x34, 0x34, 0x30, 0x3f, 0x3c, 1, 1, 1, 0x34, 0x34, 0x3f }, hi[] = { 0x4e, 0x46, 0x46, 0x46, 0x46, 0x47, 0x47, 0x44, 0x47, 0x43, 0x47, 0x7f, 0x7f, 0x7f, 0x40, 0x40, 0x43 };
    ULONG x = rnd() & ~255 | 0x80000000; int k = rn(16); if (op == FIEEE) { x = rnd(); return k == 0 ? x & 0x807fffff : k == 1 ? x | 0x7f800000 : k == 2 ? (x & 0x80000000) | 0x7f800000 : k == 3 ? x & 0x80000000 : k < 8 ? x : x & 0x803fffff | rn(256) << 22 | 0x30000000; }
    if (k == 1) x = (rn(256) | 0x80) << 24; if (k == 2) x = 0xffff0000 | x; if (op != LOG && op != LOG10 && op != SQRT || k == 3) x |= rnd() & 0x80;
    return x | (k == 0 ? rn(128) : lo[op] + rn(hi[op] - lo[op] + 1));
}
static void one(struct Call *c, int op, ULONG a, ULONG b)
{
    c->base = lib; c->f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
    if (ours) c->f = fpu ? fpucalls[op] : ourcalls[op];
#endif
    c->in[0] = a; c->in[1] = op == SINCOS ? (ULONG)&second : b; c->in[2] = 0x22222222; c->in[3] = 0x33333333; second = 0; docall(c);
}
static ULONG flags(struct Call *c) { return (c->n & 8) | (c->z & 4) | (c->v & 2) | (c->c & 1); }
static ULONG clocks(APTR f, ULONG a, ULONG b)
{
    struct DateStamp d0, d; LONG t, n = 4; do { n <<= 1; DateStamp(&d0); do { DateStamp(&d); } while (d.ds_Tick == d0.ds_Tick); d0 = d; loopcall(f, lib, a, b, n); DateStamp(&d); t = (d.ds_Minute - d0.ds_Minute) * 3000 + d.ds_Tick - d0.ds_Tick; } while (t < 20);
    return n >= 50 ? (ULONG)t * 14187 / (n / 10) : (ULONG)t * 141870 / n;
}
void __chkabort(void) { }
int main(int c, char **v)
{
    int i, op; if (c < 3) return 20; setvbuf(stdout, NULL, _IOLBF, 0); fpu = !strcmp(v[1], "fpu"); ours = fpu || !strcmp(v[1], "ours"); if (!(lib = OpenLibrary(ours ? "dos.library" : v[1], 0))) { printf("no %s\n", v[1]); return 20; }
    printf("%s", ours ? "ours\n" : (char *)lib->lib_IdString);
    if (c > 4 && !strcmp(v[2], "map")) {
        LONG n = atol(v[4]), t; int from = c > 5 ? atol(v[5]) : 0, to = c > 6 ? atol(v[6]) : OPS; ULONG *m = AllocMem((n + NS) * 24 * OPS, 0), *q = m; BPTR f; struct Call r; if (!m) { printf("no memory\n"); return 20; }
        for (op = from; op < to; op++) for (printf("%s\n", names[op]), seed = atol(v[3]) * 7919 + 1 + op, t = 0; t < n + NS; t++) { ULONG a = t < NS ? special[t] : number(op), b = t < NS ? special[rn(NS)] : number(op); if (op == POW && rn(2)) b = (rn(8) + 1) * 0x20000000 >> 0; if (op == POW && b && !(b & 255)) { LONG e = 0x44; b = rn(15) + 1; while (!(b >> 31)) { b <<= 1; e--; } b |= e + 28 | (rnd() & 0x80); }
            if (c > 7) printf("%08lx %08lx\n", a, b); one(&r, op, a, b); q[0] = op; q[1] = a; q[2] = b; q[3] = r.out[0]; q[4] = flags(&r); q[5] = second; q += 6;
            for (i = 0; i < 11; i++) { static const ULONG w[] = { 0x22222222, 0x33333333, 0x44444444, 0x55555555, 0x66666666, 0x77777777, 0x2a2a2a2a, 0x3a3a3a3a, 0x4a4a4a4a, 0x5a5a5a5a }; if (i < 10 && ((ULONG *)r.out)[2 + i] != w[i]) { static int told; if (told++ < 10) printf("%s %08lx %08lx: register %d changed\n", names[op], a, b, i); } } }
        f = Open("Test:ftr.bin", MODE_NEWFILE); Write(f, m, (UBYTE *)q - (UBYTE *)m); Close(f); printf("%ld answers\n", (LONG)(q - m) / 6);
    }
    if (!strcmp(v[2], "speed")) {
        static const ULONG a[][2] = { { 0x9D70A440, 0 }, { 0xAAAAAB41, 0xADF85442 }, { 0xC90FDB3E, 0x80000041 } }; ULONG none = clocks(nothing, 0, 0);
        printf("clocks of 7.09 MHz: 0.615, 1.333 (to the power of 2.718), 0.196\n");
        for (op = 0; op < OPS; op++) { APTR f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
            if (ours) f = fpu ? fpucalls[op] : ourcalls[op];
#endif
            printf("%-7s", names[op]); for (i = 0; i < 3; i++) if (i == 1 && (op == ASIN || op == ACOS)) printf("      -"); else printf(" %6ld", (LONG)(clocks(f, a[i][0], op == SINCOS ? (ULONG)&second : i ? a[i][1] : 0xC0000042) - none)); printf("\n"); }
    }
    CloseLibrary(lib); if (!ours) { APTR m = AllocMem(0x7ffffff0, 0); char *n = v[1] + strlen(v[1]); BOOL here; while (n > v[1] && n[-1] != ':' && n[-1] != '/') n--; Forbid(); here = FindName(&SysBase->LibList, n) != NULL; Permit(); printf("%s\n", here ? "still in memory" : "out of memory again"); if (m) FreeMem(m, 0x7ffffff0); }
    printf("ended\n"); return 0;
}
