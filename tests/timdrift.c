/* SPDX-License-Identifier: MPL-2.0 */
/* timdrift [MICROSECONDS] - does timer.device's clock lose ticks? Compares ReadEClock with CIA-B's timer A, which counts the same E clock, while requests of so many microseconds
 * follow each other (0: none). With exact clocks the difference stays the same, whatever else the machine does. Needs CIA-B timer A free. Real machines too. */
#include <exec/types.h>
#include <exec/interrupts.h>
#include <devices/timer.h>
#include <hardware/cia.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#define LOADTIME 140                    /* where src/timer/timer.c has d->loadtime */
struct Device *TimerBase;
static volatile struct CIA *b = (struct CIA *)0xbfd000;
static ULONG icr(int lvo, struct Library *r, ULONG d, APTR irq)
{
    register ULONG d0 __asm("d0") = d; register APTR a1 __asm("a1") = irq; register APTR a6 __asm("a6") = r; register APTR a0 __asm("a0") = (UBYTE *)r + lvo;
    __asm volatile("jsr (a0)" : "+r"(d0), "+r"(a1), "+r"(a0) : "r"(a6) : "d1", "cc", "memory");
    return d0;
}
static void code(void) { }
/* E clock by timer.device plus what CIA-B counted down: constant, 16 bits. The smallest of a few looks: the way from one to the other varies */
static UWORD look(void)
{
    struct EClockVal e; UBYTE h, l; int i; UWORD v[9], x; int j;
    for (i = 0; i < 9; i++) {
        Disable(); do { h = b->ciatahi; l = b->ciatalo; } while (h != b->ciatahi); ReadEClock(&e); Enable();
        x = (UWORD)e.ev_lo + (h << 8 | l);
        for (j = i; j > 0 && (WORD)(v[j - 1] - x) > 0; j--) v[j] = v[j - 1];
        v[j] = x;
    }
    return v[4];
}
int main(int argc, char **argv)
{
    ULONG us = argc > 1 ? atoi(argv[1]) : 0; struct Library *res = OpenResource("ciab.resource"); static struct Interrupt irq; int s; ULONG n, all = 0; UWORD v0, v;
    struct MsgPort *p = CreateMsgPort(); struct timerequest *t = (APTR)CreateIORequest(p, sizeof(*t)); struct EClockVal e, f; ULONG freq; UBYTE cr;
    if (OpenDevice("timer.device", UNIT_MICROHZ, (APTR)t, 0)) return 20;
    TimerBase = t->tr_node.io_Device; irq.is_Node.ln_Name = "timdrift"; irq.is_Code = (APTR)code;
    if (TimerBase->dd_Library.lib_Revision == 100) printf("restart value %ld\n", *(LONG *)((UBYTE *)TimerBase + LOADTIME));    /* of our own device */
    if (icr(-6, res, 0, &irq)) { printf("CIA-B timer A is taken\n"); return 10; }
    Disable(); icr(-18, res, 1, 0); cr = b->ciacra; b->ciacra = (cr & 0xc4) & ~4; b->ciatalo = 255; b->ciatahi = 255; b->ciacra = (cr & 0xc0) | 0x11; Enable();
    /* CIA-B's timer starts again every 65536 ticks, so 16 bits are enough */
    Delay(5); v0 = look();
    for (s = 1; s <= 8; s++) {
        freq = ReadEClock(&e); n = 0;
        do { if (us) { t->tr_node.io_Command = TR_ADDREQUEST; t->tr_time.tv_secs = 0; t->tr_time.tv_micro = us; DoIO((APTR)t); n++; } ReadEClock(&f); } while (f.ev_lo - e.ev_lo < freq);
        all += n; v = look(); printf("after %d s, %lu requests: %+d ticks\n", s, all, (WORD)(v - v0));
    }
    Disable(); b->ciacra = cr & ~1; Enable(); icr(-12, res, 0, &irq);
    CloseDevice((APTR)t); printf("ended\n"); return 0;
}
