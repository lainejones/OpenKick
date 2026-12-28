/* SPDX-License-Identifier: MPL-2.0 */
/* icondec LIST - runs on the PC: decodes every file of the list with src/okicon/decode.c; prints kind of answer and a checksum of the pixels (A R G B).
   Built with the address sanitizer by icondec.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/okicon/decode.h"
static void *got[4000]; static int ngot;
void *d_alloc(void *ctx, ULONG size) { void *p; if (ngot >= 4000 || size > 4000000) return 0; p = malloc(size ? size : 1); memset(p, 0xA5, size); return got[ngot++] = p; }
static ULONG be(const UBYTE *p) { return GET32(p); }
/* where the old icon ends, and its tool types */
static long classic(UBYTE *x, long n, char **tt)
{
    long o = 78; int i; char **t = tt; *tt = 0;
    if (n < 78) return -1;
    if (be(x + 66)) o += 56;
    for (i = 22; i <= 26; i += 4) if (be(x + i)) { if (o + 20 > n) return -1; { long s = 0; if (be(x + o + 10)) s = (long)((GET16(x + o + 4) + 15) >> 4) * 2 * GET16(x + o + 6) * GET16(x + o + 8); o += 20 + s; } }
#define TEXT(to) { long l; if (o < 0 || o + 4 > n) return -1; l = be(x + o); if (l > n - o - 4) return -1; to = d_alloc(0, l + 1); memcpy(to, x + o + 4, l); to[l] = 0; o += 4 + l; }
    { char *s; if (be(x + 50)) TEXT(s) if (be(x + 54)) { long c; if (o < 0 || o + 4 > n) return -1; c = (be(x + o) + 3) / 4 - 1; o += 4; if (c > 2000) return -1; while (c-- > 0) { TEXT(s) *t++ = s; } *t = 0; } if (be(x + 70)) TEXT(s) }
    if (be(x + 66) && x[47] == 1) o += 6;
    return o > n ? -1 : o;
}
int main(int argc, char **argv)
{
    static char name[2000]; FILE *l = fopen(argv[1], "r"); static char *tt[2100]; int fuzz = argc > 2 ? atoi(argv[2]) : 0; long done = 0;
    while (fgets(name, sizeof(name), l)) {
        FILE *f; UBYTE *x, *y; long n, o; struct Pic p[2]; int k, i, round;
        name[strcspn(name, "\n")] = 0; if (!(f = fopen(name, "rb"))) { printf("open %s\n", name); continue; }
        x = malloc(400000); n = fread(x, 1, 400000, f); fclose(f);
        for (round = 0; round <= fuzz; round++) {
            long m = n; y = malloc(n + 1); memcpy(y, x, n);
            if (round) { int c = 1 + rand() % 6; while (c--) y[rand() % n] = rand(); if (rand() % 4 == 0) m = rand() % n; y = realloc(y, m + 1); }
            o = n > 8 && y[0] == 0x89 ? 0 : classic(y, m, tt);
            if (o < 0) k = 0; else { UBYTE *z = malloc(m - o + 0 ? m - o : 1); memcpy(z, y + o, m - o); k = d_decode(0, z, m - o, y[0] == 0x89 ? 0 : tt, p); if (!round) { printf("%d", k); for (i = 0; i < k; i++) { ULONG c = 0, a = (ULONG)p[i].w * p[i].h, j; for (j = 0; j < a; j++) c = c * 31 + be(p[i].pal ? p[i].pal + 4 * p[i].pix[j] : p[i].pix + 4 * j); printf(" %dx%d %08x", p[i].w, p[i].h, c); } puts(""); }
                else { volatile ULONG c = 0; for (i = 0; i < k; i++) { ULONG a = (ULONG)p[i].w * p[i].h, j; for (j = 0; j < a; j++) c += be(p[i].pal ? p[i].pal + 4 * p[i].pix[j] : p[i].pix + 4 * j); } } free(z); }
            if (!round && o < 0) puts("0");
            while (ngot) free(got[--ngot]);
            free(y); done++;
        }
        free(x);
    }
    fprintf(stderr, "%ld decoded\n", done);
    return 0;
}
