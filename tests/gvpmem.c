/* SPDX-License-Identifier: MPL-2.0 */
/* gvpmem [ADDRESS]: memory that sometimes reads wrong. 128 KB, only if free, taken with AllocAbs() first (default 980000, GVP A530). Three patterns, with and without
 * the data cache; says which bits were wrong and which way, and whether a second read of the same place was right */
#include <exec/types.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#define N 0x7FF0
#define V(k, i) ((k) == 0 ? 0UL : (k) == 1 ? 0xFFFFFFFFUL : (ULONG)(i) << 17 ^ (ULONG)(i) << 3 ^ 0x5A5A5A5AUL)
int main(int c, char **v)
{
    ULONG at = c > 1 ? strtoul(v[1], 0, 16) : 0x980000, i, old, w, g, x;
    volatile ULONG *p = AllocAbs(N * 4, (APTR)at);
    int k, d, r;
    if (!p) { printf("%lx in use\n", at); return 5; }
    for (d = 0; d < 10; d++) {
        ULONG sum = 0, ones = 0, nuls = 0, rep = 0;
        old = CacheControl(d & 1 ? 0 : CACRF_EnableD, CACRF_EnableD);
        for (k = 0; k < 3; k++) for (r = 0; r < 3; r++) {
            ULONG bad = 0, one = 0, nul = 0, again = 0;
            for (i = 0; i < N; i++) p[i] = V(k, i);
            CacheClearU();
            for (i = 0; i < N; i++) { w = V(k, i); g = p[i]; if (g != w) { bad++; x = g ^ w; one |= x & g; nul |= x & w; if (p[i] != w) again++; } }
            sum += bad; ones |= one; nuls |= nul; rep += again;
        }
        CacheControl(old, CACRF_EnableD);
        printf("%06lx data cache %s %6ld of %ld wrong, read as 1: %08lx, as 0: %08lx, second read wrong too: %ld\n", at, d & 1 ? "off" : "on ", sum, 9L * N, ones, nuls, rep);
    }
    FreeMem((APTR)p, N * 4);
    return 0;
}
