/* SPDX-License-Identifier: MPL-2.0 */
/* irqlat [SECONDS [LOAD]]: how long are interrupts held up? CIA-B's timer asks for one (level 6) every millisecond, the handler reads how far the timer has gone since.
 * At 115200 baud a serial byte has to be fetched within 87 us. LOAD: t = timer requests of 1 to 4 ms, c = output to the console window, m = tasks and memory.
 * For the longest ones: the ROM addresses on both stacks at that moment, nearest first; the first is about where interrupts were allowed again. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <exec/execbase.h>
#include <devices/timer.h>
#include <hardware/cia.h>
#include <resources/cia.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REG(r) __asm(#r)
#define ciab ((volatile struct CIA *)0xbfd000)
#define LATCH 709
#define TOP 12
struct Hit { ULONG ticks, at[8]; };
struct Lat { ULONG n, sum, hist[256]; ULONG own; struct Hit top[TOP]; UBYTE b; };
struct Library *CiaBase;
static struct Lat lat;
static struct Interrupt *addicr(ULONG bit, struct Interrupt *i)
{
    register ULONG d0 REG(d0) = bit; register APTR a1 REG(a1) = i; register APTR a6 REG(a6) = CiaBase;
    __asm volatile("jsr -6(a6)" : "+d"(d0), "+a"(a1) : "a"(a6) : "d1", "a0", "cc", "memory"); return (APTR)d0;
}
static void remicr(ULONG bit, struct Interrupt *i)
{
    register ULONG d0 REG(d0) = bit; register APTR a1 REG(a1) = i; register APTR a6 REG(a6) = CiaBase;
    __asm volatile("jsr -12(a6)" : "+d"(d0), "+a"(a1) : "a"(a6) : "d1", "a0", "cc", "memory");
}
static int rom(ULONG a) { return a >= 0xf80000 && a < 0x1000000 && !(a & 1); }

static ULONG __attribute__((used, noinline)) tick(register struct Lat *x REG(a1), register ULONG *sp REG(a0), register ULONG *usp REG(a2))
{
    volatile UBYTE *lo = x->b ? &ciab->ciatblo : &ciab->ciatalo, *hi = x->b ? &ciab->ciatbhi : &ciab->ciatahi;
    UBYTE h, l; ULONG t, i, k = 0, low = 0;
    do { h = *hi; l = *lo; } while (h != *hi);
    t = LATCH - ((ULONG)h << 8 | l); x->n++; x->sum += t; x->hist[t > 255 ? 255 : t]++;
    for (i = 1; i < TOP; i++) if (x->top[i].ticks < x->top[low].ticks) low = i;
    if (x->n > 20 && t > x->top[low].ticks) {
        struct Hit *p = &x->top[low]; UWORD *w = (UWORD *)sp;
        p->ticks = t; for (i = 0; i < 8; i++) p->at[i] = 0;
        for (i = 0; i < 60 && k < 5; i++) { ULONG a = (ULONG)w[i] << 16 | w[i + 1]; if (rom(a)) p->at[k++] = a; }
        for (i = 0, w = (UWORD *)usp, k = 5; i < 16 && k < 8; i++) { ULONG a = (ULONG)w[i] << 16 | w[i + 1]; if (rom(a)) p->at[k++] = a; }
    }
    return 0;
}
extern void entry(void);
__asm("	.text\n	.globl _entry\n_entry:	move.l a2,-(sp)\n	lea 4(sp),a0\n	move.l usp,a2\n	jsr _tick\n	move.l (sp)+,a2\n	moveq #0,d0\n	rts\n");

int main(int argc, char **argv)
{
    int secs = argc > 1 ? atoi(argv[1]) : 5, i, j; char *load = argc > 2 ? argv[2] : ""; struct Interrupt irq; ULONG c = 0, hz = SysBase->ex_EClockFrequency; LONG bit;
    struct MsgPort *mp = CreateMsgPort(); struct timerequest *t[4], *end; struct DateStamp a, b; BPTR nil = 0;
    if (!(CiaBase = OpenResource("ciab.resource")) || !mp) return 20;
    for (i = 0; i < 4; i++) if (!(t[i] = CreateIORequest(mp, sizeof **t)) || OpenDevice("timer.device", UNIT_MICROHZ, (APTR)t[i], 0)) return 20;
    memset(&irq, 0, sizeof irq); irq.is_Node.ln_Type = NT_INTERRUPT; irq.is_Node.ln_Name = "irqlat"; irq.is_Data = &lat; irq.is_Code = entry;
    Disable();
    if (!addicr(bit = CIAICRB_TA, &irq)) lat.b = 0; else if (!addicr(bit = CIAICRB_TB, &irq)) lat.b = 1; else { Enable(); puts("CIA-B's timers are taken"); return 20; }
    if (lat.b) { ciab->ciatblo = LATCH & 255; ciab->ciatbhi = LATCH >> 8; ciab->ciacrb = (ciab->ciacrb & 0x80) | 0x11; }
    else { ciab->ciatalo = LATCH & 255; ciab->ciatahi = LATCH >> 8; ciab->ciacra = (ciab->ciacra & 0xc0) | 0x11; }
    Enable();
    DateStamp(&a);
    if (strchr(load, 't')) for (i = 0; i < 4; i++) { t[i]->tr_node.io_Command = TR_ADDREQUEST; t[i]->tr_time.tv_secs = 0; t[i]->tr_time.tv_micro = 1000 + 937 * i; SendIO((APTR)t[i]); }
    do {
        if (strchr(load, 't')) { WaitPort(mp); while ((end = (APTR)GetMsg(mp))) { end->tr_node.io_Command = TR_ADDREQUEST; end->tr_time.tv_secs = 0; end->tr_time.tv_micro = 1000 + 937 * (c++ & 3); SendIO((APTR)end); } }
        else if (strchr(load, 'c')) printf("line %lu of the console test, some text to draw and to scroll\n", ++c);
        else if (strchr(load, 'm')) { APTR p = AllocMem(5000 + (c++ & 15) * 1000, MEMF_ANY | MEMF_CLEAR); if (p) FreeMem(p, 5000 + ((c - 1) & 15) * 1000); Forbid(); Permit(); }
        else Delay(5);
        DateStamp(&b);
    } while ((b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick < secs * 50 && !(SetSignal(0, 0) & SIGBREAKF_CTRL_C));
    if (strchr(load, 't')) for (i = 0; i < 4; i++) { AbortIO((APTR)t[i]); WaitIO((APTR)t[i]); }
    Disable(); if (lat.b) ciab->ciacrb &= 0x80; else ciab->ciacra &= 0xc0; remicr(bit, &irq); Enable();
    for (i = 0; i < 4; i++) { CloseDevice((APTR)t[i]); DeleteIORequest(t[i]); }
    DeleteMsgPort(mp); (void)nil;
    if (!lat.n) { puts("no interrupts"); return 20; }
#define US(x) ((x) * 1000 / (hz / 1000))
    for (i = 0; i < 256 && !lat.hist[i]; i++);
    j = i; c = 0; { ULONG o50 = 0, o87 = 0; int m = i; for (i = 0; i < 256; i++) if (lat.hist[i]) { m = i; if (US(i - j) >= 50) o50 += lat.hist[i]; if (US(i - j) >= 87) o87 += lat.hist[i]; }
    printf("irqlat %s: %lu interrupts, least %lu us, mean %lu, most %lu%s; later than the least by 50 us: %lu, by 87 us: %lu\n", *load ? load : "idle", lat.n, US((ULONG)j), US(lat.sum) / lat.n, US((ULONG)m), m == 255 ? " or more" : "", o50, o87); }
    for (i = 0; i < TOP; i++) { struct Hit *p = 0; for (j = 0; j < TOP; j++) if (lat.top[j].ticks && (!p || lat.top[j].ticks > p->ticks)) p = &lat.top[j]; if (!p) break;
        printf("%5lu us ", US(p->ticks)); for (j = 0; j < 8; j++) { if (j == 5) printf(" |"); if (p->at[j]) printf(" %06lx", p->at[j]); } puts(""); p->ticks = 0; }
    return 0;
}
