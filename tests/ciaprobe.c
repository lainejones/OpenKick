/* SPDX-License-Identifier: MPL-2.0 */
/* ciaprobe - timer.device's restart of a CIA timer (t_strobe in src/timer/entry.S), done to CIA-B with timer A beside it: the time each restart took, and the pace */
#include <exec/types.h>
#include <hardware/cia.h>
#include <proto/exec.h>
#include <stdio.h>
#define b ((volatile struct CIA *)0xbfd000)
extern ULONG t_strobe(register ULONG cr __asm("d0"), register volatile UBYTE *lo __asm("a0"), register volatile UBYTE *crb __asm("a1"));
static __attribute__((noinline)) UBYTE apart(void)
{
    UBYTE x, y; WORD n = 1;
    __asm volatile("1: move.b (%3),%0\n	move.b (%4),%1\n	dbra %2,1b" : "=&d"(x), "=&d"(y), "+d"(n) : "a"(&b->ciatalo), "a"(&b->ciatblo) : "cc", "memory");
    return y - x;
}

static UBYTE n[64], p[64], w[64], v[64];
int main(void)
{
    int i, k, q; volatile int z;
    for (q = 0; q < 8; q++) {
        /* q & 1: a short latch before, 65535 again after it, as in restart(); 2: wait for that span to end; 4: the caches emptied each time */
        Disable(); b->ciatalo = b->ciatahi = b->ciatblo = b->ciatbhi = 255; b->ciacra = 0x11; b->ciacrb = 0x11;
        for (i = 0; i < 24; i++) {
            ULONG l; UWORD len = 255; for (k = 0; k < (i * 7) % 23; k++) z = k;
            w[i] = apart();
            if (q & 1) { len = 200 + i * 9; b->ciatblo = len; b->ciatbhi = len >> 8; }
            l = t_strobe(0x11, &b->ciatblo, &b->ciacrb);
            if (q & 1) { b->ciatblo = 255; b->ciatbhi = 255; }
            v[i] = apart(); n[i] = (UBYTE)(v[i] - w[i]) - (UBYTE)(len - l); p[i] = l >> 8;
            if (q & 2) { for (k = 0; k < 600; k++) (void)b->ciacra; n[i] = (UBYTE)(apart() - w[i]) - (UBYTE)(len - l) - ((q & 1) ? (UBYTE)(256 - 256) : 0); }
            if (q & 4) CacheClearU();
        }
        b->ciacra = b->ciacrb = 0; Enable();
        printf("%d:", q); for (i = 0; i < 24; i++) printf(" %d/%d", (BYTE)n[i], p[i]); printf("\n");
    }
    return 0;
}
