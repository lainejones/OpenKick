/* SPDX-License-Identifier: MPL-2.0 */
/* idedrq [n] - does the drive show DRQ in the same moment as BSY goes? READ SECTORS only, nothing is written. The driver's own way: command, four
 * looks at the alternate status, then the status register until BSY is clear. Blocks 0-15 (first long word known from a first pass) and
 * random ones in turn. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define BASE ((volatile UBYTE *)0xDA2000)
#define R(n) BASE[(n) * 4 + 2]
#define ALT  BASE[0x101a]
#define DATA (*(volatile UWORD *)BASE)
#define CIA  (*(volatile UBYTE *)0xBFE001)
static ULONG first[16], late, fail, wrong, stale, maxlate, hist[256];

static int rd(ULONG blk, ULONG *head, int check)
{
    static UWORD buf[256];
    UBYTE s, dev; ULONG w = 0, k, l = 0; int r = 0, i;
    Disable();
    if (ALT & 0x88) { stale++; Enable(); return 0; }
    dev = R(6); ALT = 2;
    R(6) = 0xe0 | (blk >> 24); (void)ALT; (void)ALT; (void)ALT; (void)ALT;
    while (R(7) & 0x80) ;
    R(2) = 1; R(3) = blk; R(4) = blk >> 8; R(5) = blk >> 16; R(7) = 0x20;
    (void)ALT; (void)ALT; (void)ALT; (void)ALT;
    while ((s = R(7)) & 0x80 && ++w < 2000000) ;
    if (!(s & 8)) {                             /* the driver gives up here */
        late++; hist[s]++;
        while (!(R(7) & 8) && ++l < 200000) ;
        if (l > maxlate) maxlate = l;
    }
    if (R(7) & 8) { for (i = 0; i < 256; i++) buf[i] = DATA; for (k = 0; k < 1000 && (ALT & 0x88); k++) ; r = 1; }
    else fail++;
    (void)R(7); R(6) = dev; ALT = 0;
    Enable();
    if (r) *head = *(ULONG *)buf;
    if (r && check && *head != first[blk]) wrong++;
    return r;
}

int main(int c, char **v)
{
    ULONG n = c > 1 ? atoi(v[1]) : 2000, i, h, seed = 7;
    for (i = 0; i < 16; i++) { rd(i, &first[i], 0); if (i < 7) printf("%08lx ", first[i]); }
    printf("\n"); late = fail = wrong = stale = maxlate = 0; memset(hist, 0, sizeof hist);
    for (i = 0; i < n; i++) {
        seed = seed * 1103515245 + 12345;
        if (i % 3 == 2) rd((seed >> 4) % 0x7F0000, &h, 0); else rd((seed >> 12) & 15, &h, 1);
    }
    printf("%lu reads: BSY gone but no DRQ yet %lu (then up to %lu looks), never DRQ %lu, wrong data %lu, not idle %lu\n", n, late, maxlate, fail, wrong, stale);
    for (i = 0; i < 256; i++) if (hist[i]) printf("  status then $%02lx: %lu\n", i, hist[i]);
    return 0;
}
