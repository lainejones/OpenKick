/* SPDX-License-Identifier: MPL-2.0 */
/* idetime [n] - how fast is the IDE port at $DA2000, and how long after a command does the drive show BSY or DRQ? n single-block reads
 * straight at the port (READ SECTORS only, nothing is written), each with the interrupts off and only when the drive is idle. */
#include <stdio.h>
#include <stdlib.h>
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#define BASE ((volatile UBYTE *)0xDA2000)
#define R(n) BASE[(n) * 4 + 2]
#define ALT  BASE[0x101a]
#define DATA (*(volatile UWORD *)BASE)
#define CIA  (*(volatile UBYTE *)0xBFE001)
#define S 64
static LONG ticks(struct DateStamp *a, struct DateStamp *b) { return (b->ds_Minute - a->ds_Minute) * 3000 + b->ds_Tick - a->ds_Tick; }

int main(int c, char **v)
{
    ULONG n = c > 1 ? atoi(v[1]) : 500, i, k, seed = 99, blk, used = 0, busy = 0, stuck = 0, bad4 = 0, badcia = 0, bad0 = 0, maxd = 0;
    ULONG hist[S + 1] = {0}, st4[256] = {0};
    struct DateStamp a, b;
    DateStamp(&a); for (i = 0; i < 1000000; i++) (void)ALT; DateStamp(&b);
    printf("alternate status: %ld ns a read\n", ticks(&a, &b) * 20);
    DateStamp(&a); for (i = 0; i < 1000000; i++) (void)CIA; DateStamp(&b);
    printf("CIA: %ld ns a read\n", ticks(&a, &b) * 20);
    for (i = 0; i < n; i++) {
        UBYTE s[S], dev; ULONG j, w; int cia = i & 1;
        seed = seed * 1103515245 + 12345; blk = (seed >> 4) % 0x7F0000;
        Disable();
        if (ALT & 0x88) { Enable(); busy++; Delay(1); continue; }
        dev = R(6); ALT = 2;
        R(6) = 0xe0 | (blk >> 24); for (k = 0; k < 20; k++) (void)CIA;
        R(2) = 1; R(3) = blk; R(4) = blk >> 8; R(5) = blk >> 16;
        R(7) = 0x20;
        if (cia) { (void)CIA; (void)CIA; s[0] = ALT; if (!(s[0] & 0x88)) badcia++; for (j = 1; j < S; j++) s[j] = 0x80; }
        else for (j = 0; j < S; j++) s[j] = ALT;
        for (w = 0; w < 300000 && (ALT & 0x80); w++) (void)CIA;
        for (; w < 300000 && !(ALT & 0x89); w++) (void)CIA;
        if (!(ALT & 8)) stuck++;
        else { for (k = 0; k < 256; k++) (void)DATA; for (k = 0; k < 1000 && (ALT & 0x88); k++) ; if (k > maxd) maxd = k; }
        (void)R(7); R(6) = dev; ALT = 0;
        Enable();
        used++;
        if (cia) continue;
        for (j = 0; j < S && !(s[j] & 0x88); j++) ;
        hist[j]++;
        if (j > 0) bad0++;
        if (j > 4) { bad4++; st4[s[4]]++; }
    }
    printf("%lu reads (%lu times busy), %lu without data\n", used, busy, stuck);
    printf("neither BSY nor DRQ yet: at once %lu, after 4 looks %lu, after 2 CIA reads %lu\n", bad0, bad4, badcia);
    for (i = 0; i <= S; i++) if (hist[i]) printf("  seen at look %lu: %lu\n", i, hist[i]);
    for (i = 0; i < 256; i++) if (st4[i]) printf("  status then $%02lx: %lu\n", i, st4[i]);
    printf("after the last word BSY/DRQ stays for up to %lu looks\n", maxd);
    return 0;
}
