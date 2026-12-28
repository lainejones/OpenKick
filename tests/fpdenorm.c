/* SPDX-License-Identifier: MPL-2.0 */
/* fpdenorm - extremely small numbers through the FPU, step by step: load, calculate, store, in each format; the same line on every CPU */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
extern ULONG runop(UWORD *, ULONG *); extern ULONG hasfpu;
void put_string(char *s) {} void put_number(ULONG n) {}
int main(void)
{
    static UWORD c[40]; static ULONG in[3], out[3]; ULONG r[9]; int i, k, o, n;
    static const struct { char *n; int fmt; ULONG v[3]; } V[] = {
        { "4e-310 double", 5, { 0x000049A2, 0xD0B8EF25 } }, { "smallest double", 5, { 0, 1 } }, { "1e-300 double", 5, { 0x01A56E1F, 0xC2F8F359 } },
        { "1e-40 single", 1, { 0x000116C2 } }, { "small extended", 2, { 0, 0x00001234, 0x56789ABC } }, { "unnormal extended", 2, { 0x40000000, 0x00001234, 0x56789ABC } } };
    static const struct { char *n; UWORD w[4]; int len; } O[] = {
        { "load", { 0 }, 0 }, { "*0.75", { 0xF23C, 0x4423, 0x3F40, 0 }, 4 }, { "/3", { 0xF23C, 0x4420, 0x4040, 0 }, 4 }, { "+0", { 0xF23C, 0x4422, 0, 0 }, 4 }, { "sqrt", { 0xF200, 0x0004 }, 2 } };
    static const struct { char *n; UWORD op; int l; } S[] = { { "x", 0x6800, 3 }, { "d", 0x7400, 2 }, { "s", 0x6400, 1 } };
    hasfpu = 1;
    for (i = 0; i < 6; i++) for (o = 0; o < 5; o++) {
        printf("%s %s:", V[i].n, O[o].n);
        for (k = 0; k < 3; k++) {
            n = 0; memcpy(in, V[i].v, 12); memset(out, 0xEE, 12);
            c[n++] = 0xF23C; c[n++] = 0x9000; c[n++] = 0; c[n++] = 0; c[n++] = 0xF23C; c[n++] = 0x8800; c[n++] = 0; c[n++] = 0;   /* fpcr, fpsr = 0 */
            c[n++] = 0x41F9; c[n++] = (ULONG)in >> 16; c[n++] = (ULONG)in; c[n++] = 0xF210; c[n++] = 0x4000 | V[i].fmt << 10;       /* fmove (a0),fp0 */
            memcpy(c + n, O[o].w, O[o].len * 2); n += O[o].len;
            c[n++] = 0x41F9; c[n++] = (ULONG)out >> 16; c[n++] = (ULONG)out; c[n++] = 0xF210; c[n++] = S[k].op;                     /* fmove fp0,(a0) */
            c[n++] = 0xF200; c[n++] = 0xA800; c[n++] = 0x4E75;                                                                      /* fmove.l fpsr,d0 */
            CacheClearU(); memset(r, 0, sizeof r); runop(c, r);
            printf("  %s", S[k].n); for (n = 0; n < S[k].l; n++) printf(" %08lx", out[n]);
            printf(" %04lx", r[0] & 0xFFFF);
        }
        printf("\n");
    }
    /* the same double through the addressing modes compilers use */
    {
        static UWORD ld[4][3] = { { 0xF210, 0x5400 }, { 0xF228, 0x5400, 0 }, { 0xF218, 0x5400 }, { 0xF230, 0x5400, 0x0800 } };      /* (a0) (d16,a0) (a0)+ (a0,d0.l) */
        static UWORD st[5][3] = { { 0xF210, 0x7400 }, { 0xF228, 0x7400, 0 }, { 0xF218, 0x7400 }, { 0xF220, 0x7400 }, { 0xF227, 0x7400 } };  /* ... -(a0) -(sp) */
        static const int ll[4] = { 2, 3, 2, 3 }, sl[5] = { 2, 3, 2, 2, 2 };
        static char *ln[] = { "(a0)", "(d16,a0)", "(a0)+", "(a0,d0)" }, *sn[] = { "(a0)", "(d16,a0)", "(a0)+", "-(a0)", "-(sp)" };
        for (i = 0; i < 4; i++) for (k = 0; k < 5; k++) {
            ULONG to = (ULONG)out + (k == 3 ? 8 : 0), end;
            n = 0; memcpy(in, V[0].v, 12); memset(out, 0xEE, 12);
            c[n++] = 0x41F9; c[n++] = (ULONG)in >> 16; c[n++] = (ULONG)in; memcpy(c + n, ld[i], ll[i] * 2); n += ll[i];
            c[n++] = 0x2208;                                                                /* move.l a0,d1 */
            c[n++] = 0xF23C; c[n++] = 0x5423; c[n++] = 0x3FE6; c[n++] = 0x6666; c[n++] = 0x6666; c[n++] = 0x6666;           /* fmul.d #0.7,fp0 */
            c[n++] = 0x41F9; c[n++] = to >> 16; c[n++] = to; memcpy(c + n, st[k], sl[k] * 2); n += sl[k];
            if (k == 4) { c[n++] = 0x20DF; c[n++] = 0x20DF; }                               /* move.l (sp)+,(a0)+ twice */
            c[n++] = 0x2408; c[n++] = 0x4E75;                                               /* move.l a0,d2 */
            CacheClearU(); memset(r, 0, sizeof r); runop(c, r);
            printf("%s to %s: %08lx %08lx  a0 %ld %ld\n", ln[i], sn[k], out[0], out[1], r[1] - (ULONG)in, r[2] - to);
        }
    }
    return 0;
}
