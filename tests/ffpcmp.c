/* SPDX-License-Identifier: MPL-2.0 */
/* ffpcmp - 3.1's mathffp.library and ours (src/mathffp), call by call: results and condition codes
 *   map SEED COUNT [ours]   answers for COUNT pairs of each call to the file Test:ffp.bin (op, a, b, result, flags), for ffptest.py
 *   rnd FROM TO     the same calls to both, compared; first all pairs of special numbers
 *   speed           clocks of a 7.09 MHz 68000 for each call */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/libraries.h>
#include <proto/exec.h>
#include <proto/dos.h>
struct Call { APTR f, base; ULONG in[4], out[8], a[5]; UBYTE n, z, v, c; };
void docall(struct Call *c);
static const char *names[] = { "Fix", "Flt", "Cmp", "Tst", "Abs", "Neg", "Add", "Sub", "Mul", "Div", "Floor", "Ceil" };
#ifdef OURS
extern const APTR ourcalls[];
#endif
static struct Library *lib; static ULONG seed;
static ULONG rnd(void) { ULONG x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return seed = x; }
static int rn(int n) { return (UWORD)(rnd() >> 7) % n; }
static const ULONG special[] = { 0, 0x80000041, 0x800000C1, 0x80000040, 0x80000042, 0xFFFFFF7F, 0xFFFFFFFF, 0x80000001, 0x80000081, 0x80000000, 0x80000080, 0xFFFFFF40, 0xFFFFFFC0, 0xC0000041, 0xC0000042, 0xC00000C1, 0x80000058, 0x80000158,
    0xFFFFFF58, 0xFFFFFF57, 0x80000059, 0x8000005F, 0x800000DF, 0x80000060, 0x800000E0, 0xFFFFFF5F, 0xFFFFFFDF, 0x80000141, 0xFFFFFF41, 0xAAAAAB3F, 0xC90FDB42, 0x8000003F, 0x80000028, 0x80000029, 0x80000027, 0xFFFFFF28 };
#define NS (int)(sizeof(special) / sizeof(special[0]))
static ULONG number(void) { ULONG x = rnd(); int k = rn(8); if (k == 0) return special[rn(NS)]; if (k == 1) x = rn(2000) << 20 | rn(8) << 8; if (k == 2) x |= 0xffff0000; x |= 0x80000000; x = x & 0xffffff80 & ~255 | (rnd() & 0x80); return x | (k < 4 ? rn(128) : 0x30 + rn(0x34)); }
static void one(struct Call *c, int op, ULONG a, ULONG b, BOOL ours)
{
    c->base = lib; c->f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
    if (ours) c->f = ourcalls[op];
#endif
    c->in[0] = a; c->in[1] = b; c->in[2] = 0x22222222; c->in[3] = 0x33333333; docall(c);
}
static ULONG flags(struct Call *c) { return (c->n & 8) | (c->z & 4) | (c->v & 2) | (c->c & 1); }
static LONG bad, looks, known, last;
static void both(int op, ULONG a, ULONG b)
{
    static LONG told[12]; struct Call r, o; if (op == 3) b = a; if (op == 9 && (!(b >> 8) || !(UBYTE)b)) return;        /* 3.1 divides by 0 */ one(&r, op, a, b, FALSE); one(&o, op, a, b, TRUE); looks++;
    if (r.out[0] != o.out[0] || (flags(&r) ^ flags(&o)) & (op ? 15 : 12)) {
        BOOL odd = op != 1 && (a && !(a & 127) || op != 3 && op > 1 && op < 10 && b && !(b & 127)),      /* an exponent of 0 with a mantissa: no number */
             edge = op > 5 && op < 10 && (flags(&r) & 2 || !(r.out[0] & 127)),                          /* too large (3.1: now and then the wrong sign, or too early) or too small (a number that is none) */
             fix = !op && a & 128 && r.out[0] == 0x80000000;                                             /* the condition codes of 0 with too large a negative number */
        if (op == 9 && !((r.out[0] ^ o.out[0]) & 255) && (r.out[0] - o.out[0] == 256 || o.out[0] - r.out[0] == 256)) { last++; return; } /* 3.1's last bit: ffptest.py says who is right */
        if (odd || edge || fix) { known++; return; } bad++; if (told[op]++ < 12) printf("%s %08lx %08lx: rom %08lx flags %lx, ours %08lx flags %lx\n", names[op], a, b, r.out[0], flags(&r), o.out[0], flags(&o)); }
    if (memcmp(&r.out[2], &o.out[2], 44)) { bad++; printf("%s %08lx %08lx: registers changed\n", names[op], a, b); }
}
void loopcall(APTR f, struct Library *base, ULONG a, ULONG b, LONG times); void nothing(void);
static ULONG clocks(APTR f, ULONG a, ULONG b, LONG n)
{
    struct DateStamp d0, d; LONG t; n >>= 3; do { n <<= 1; DateStamp(&d0); do { DateStamp(&d); } while (d.ds_Tick == d0.ds_Tick); d0 = d; loopcall(f, lib, a, b, n); DateStamp(&d); t = (d.ds_Minute - d0.ds_Minute) * 3000 + d.ds_Tick - d0.ds_Tick; } while (t < 25);
    return (ULONG)t * 14187 / (n / 10);
}
void __chkabort(void) { }
int main(int c, char **v)
{
    int i, j, op; setvbuf(stdout, NULL, _IOLBF, 0); if (!(lib = OpenLibrary("mathffp.library", 0))) return 20;
    printf("%s", (char *)lib->lib_IdString);
    if (c > 3 && !strcmp(v[1], "map")) {
        LONG n = atol(v[3]); ULONG *m = AllocMem((n + NS * NS) * 20 * 12, 0), *q = m; BPTR f; LONG t; BOOL ours = c > 4; struct Call r; seed = atol(v[2]) * 7919 + 1; if (!m) return 20;
        for (t = 0; t < n + NS * NS; t++) { ULONG a = t < NS * NS ? special[t / NS] : number(), b = t < NS * NS ? special[t % NS] : number(); if (t >= NS * NS && rn(2)) b = b & ~127 | (a + rn(60) - 30 & 127);
            for (op = 0; op < 12; op++) { if (op == 9 && !ours && lib->lib_Revision < 100 && (!(b >> 8) || !(UBYTE)b)) continue; one(&r, op, op == 1 && t & 1 ? rnd() >> (b & 31) : a, op == 3 ? a : b, ours); q[0] = op; q[1] = r.in[0]; q[2] = r.in[1]; q[3] = r.out[0]; q[4] = flags(&r); q += 5; } }
        f = Open("Test:ffp.bin", MODE_NEWFILE); Write(f, m, (UBYTE *)q - (UBYTE *)m); Close(f); printf("%ld answers\n", (LONG)(q - m) / 5);
    }
    if (c > 3 && !strcmp(v[1], "rnd")) {
        LONG t; struct DateStamp d0, d; DateStamp(&d0); for (i = 0; i < NS; i++) for (j = 0; j < NS; j++) for (op = 0; op < 12; op++) both(op, special[i], special[j]);
        for (t = atol(v[2]); t < atol(v[3]); t++) { ULONG a, b; seed = t * 7919 + 1; rnd(); rnd(); a = number(); b = number(); if (rn(2)) b = b & ~127 | (a + rn(60) - 30 & 127); for (op = 0; op < 12; op++) both(op, op == 1 && rn(2) ? rnd() >> rn(32) : a, b);
            if (!(t & 255)) { DateStamp(&d); if ((d.ds_Minute - d0.ds_Minute) * 3000 + d.ds_Tick - d0.ds_Tick > 1900) break; } }
        printf("%ld differences, %ld known ones, %ld last bits of Div, %ld looks\n", bad, known, last, looks);
    }
    if (c > 1 && !strcmp(v[1], "speed")) {
        static const ULONG a[][2] = { { 0xC90FDB42, 0xAAAAAB41 }, { 0xC90FDB42, 0xADF854C2 }, { 0xC8000047, 0xE0000043 } }; ULONG none = clocks(nothing, 0, 0, 40000); static struct { UWORD jmp; APTR to; } way; CacheClearU();
        printf("clocks of 7.09 MHz: pi, 1.33; pi, -e; whole numbers 100, 7\n");
        for (op = 0; op < 12; op++) { printf("%-6s", names[op]); for (i = 0; i < 3; i++) for (j = 0; j < 2; j++) { APTR f = (UBYTE *)lib - 30 - 6 * op;
#ifdef OURS
                if (j) { way.jmp = 0x4ef9; way.to = ourcalls[op]; CacheClearU(); f = &way; }
#endif
                printf(j ? " %4ld " : "  %4ld", (LONG)(clocks(f, op == 1 ? (i ? 100 : 1234567) : a[i][0], a[i][1], 20000) - none)); } printf("\n"); } }
    printf("ended\n"); return 0;
}
