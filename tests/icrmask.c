/* SPDX-License-Identifier: MPL-2.0 */
/* icrmask: does an 8520 keep what is written to its interrupt mask? Takes CIA-B's timer B, lets it run out every few ticks and writes the mask as programs do; then bit 7 of the
 * interrupt register says whether the timer's interrupt is on. Interrupts are off for each try. Counts the tries where the chip does not have what was written */
#include <proto/exec.h>
#include <hardware/cia.h>
#include <exec/interrupts.h>
#include <stdio.h>
#define C (*(volatile struct CIA *)0xBFD000)
static LONG call(struct Library *r, int off, ULONG d, APTR irq)
{
    register struct Library *a6 __asm("a6") = r; register LONG d0 __asm("d0") = d; register LONG a0 __asm("a0") = off; register APTR a1 __asm("a1") = irq;
    __asm volatile("jsr 0(a6,a0.l)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory"); return d0;
}
static void ticks(int n) { while (n--) (void)C.ciapra; }
static int on(void) { int i; UBYTE q; (void)C.ciaicr; for (i = 0; i < 200; i++) { q = C.ciaicr; if (q & 2) return q >> 7; } return -1; }
int main(void)
{
    static struct Interrupt irq; struct Library *r = OpenResource("ciab.resource"); static const char *const nm[] = { "7f, 82", "82, 1d", "7f, 82, 1d", "82 (was on), 1d", "read, 82, 1d", "7f, 9f, 1d", "82, 1d, read" };
    int k, i, bad, none; UBYTE cr;
    irq.is_Code = (APTR)on; irq.is_Node.ln_Name = "icrmask"; irq.is_Node.ln_Type = NT_INTERRUPT;
    Disable(); if (call(r, -6, 1, &irq)) { Enable(); printf("timer B of CIA-B is taken\n"); return 5; }
    cr = C.ciacrb; C.ciacrb = 0; Enable();
    for (k = 0; k < 7; k++) {
        bad = none = 0;
        for (i = 0; i < 1500; i++) {
            int v; Disable(); C.ciacrb = 0; C.ciatblo = 5 + i % 13; C.ciatbhi = 0; C.ciaicr = 0x7f; if (k == 3) C.ciaicr = 0x82; C.ciacrb = 0x11; ticks(i % 7);
            switch (k) { case 0: C.ciaicr = 0x7f; C.ciaicr = 0x82; break; case 1: case 3: C.ciaicr = 0x82; C.ciaicr = 0x1d; break; case 2: C.ciaicr = 0x7f; C.ciaicr = 0x82; C.ciaicr = 0x1d; break;
              case 4: (void)C.ciaicr; C.ciaicr = 0x82; C.ciaicr = 0x1d; break; case 5: C.ciaicr = 0x7f; C.ciaicr = 0x9f; C.ciaicr = 0x1d; break; case 6: C.ciaicr = 0x82; C.ciaicr = 0x1d; (void)C.ciaicr; }
            v = on(); if (!v) bad++; if (v < 0) none++;
            C.ciacrb = 0; C.ciaicr = 0x7f; (void)C.ciaicr; *(volatile UWORD *)0xDFF09C = 0x2000; Enable();
        }
        printf("%-18s %d tries, timer's interrupt off: %d, no answer: %d\n", nm[k], i, bad, none);
    }
    printf("timers A and B, mask before / two writes / reads of a CIA in between: how often A and B are on afterwards (what is right in brackets)\n");
    for (k = 0; k < 9; k++) {
        static const UBYTE w[9][3] = { { 0, 0x8f, 0x10 }, { 0, 0x8e, 0x11 }, { 0, 0x8a, 0x15 }, { 0, 0x81, 0x82 }, { 0, 0x83, 0x1c }, { 0x82, 0x81, 0x02 }, { 0x83, 0x8a, 0x15 }, { 0x82, 0x8f, 0x10 }, { 0x81, 0x8a, 0x15 } };
        int gap; UBYTE m = w[k][0] & 3; m |= w[k][1] & 3; if (w[k][2] & 0x80) m |= w[k][2] & 3; else m &= ~w[k][2];
        for (gap = 0; gap < 3; gap++) {
            int a = 0, b = 0;
            for (i = 0; i < 600; i++) {
                UBYTE x, cra; int j; Disable(); cra = C.ciacra; C.ciacrb = 0; C.ciatblo = 9; C.ciatbhi = 0; C.ciaicr = 0x7f; ticks(4); if (w[k][0]) C.ciaicr = w[k][0]; ticks(4 + i % 7);
                C.ciaicr = w[k][1]; if (gap) ticks(gap); C.ciaicr = w[k][2]; ticks(4);
                C.ciacrb = 0x11; ticks(16); C.ciacrb = 0; ticks(3); (void)C.ciaicr; C.ciacrb = 0x11; for (x = 0, j = 0; j < 60 && !(x & 2); j++) x = C.ciaicr; if (x & 0x80) b++; C.ciacrb = 0; ticks(3); (void)C.ciaicr;
                C.ciatalo = 9; C.ciatahi = 0; C.ciacra = 0x11; for (x = 0, j = 0; j < 60 && !(x & 1); j++) x = C.ciaicr; if (x & 0x80) a++; C.ciacra = cra & ~1; C.ciaicr = 0x7f; (void)C.ciaicr; *(volatile UWORD *)0xDFF09C = 0x2000; Enable();
            }
            printf("%02x / %02x %02x / %d: A %d [%d] B %d [%d]\n", w[k][0], w[k][1], w[k][2], gap, a, (m & 1) * 600, b, (m >> 1 & 1) * 600);
        }
    }
    Disable(); C.ciatalo = C.ciatahi = C.ciatblo = C.ciatbhi = 255; C.ciacrb = cr; call(r, -12, 1, &irq); i = call(r, -18, 0, 0); C.ciaicr = 0x80 | i; Enable();
    return 0;
}
