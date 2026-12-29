/* SPDX-License-Identifier: MPL-2.0 */
/* timalive [loop | kill]: do the units of timer.device still tick? 0.1 s from each, up to 2 s of vertical blanks to wait. For after a game that used the CIA timers itself (WHDLoad).
 * loop: requests of 30 ms, one after the other, until Ctrl-C: run it in the background, so that the timer is at work when the game starts.
 * kill: switches the interrupts of CIA-A off in the chip first, behind the back of cia.resource. 3.1 does not get over that: emulator only */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <devices/timer.h>
#include <stdio.h>
static int loop(void)
{
    struct MsgPort *p = CreateMsgPort(); struct timerequest *t = (struct timerequest *)CreateIORequest(p, sizeof *t);
    if (!t || OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)t, 0)) return 20;
    while (!(SetSignal(0, 0) & 0x1000)) { t->tr_node.io_Command = TR_ADDREQUEST; t->tr_time.tv_secs = 0; t->tr_time.tv_micro = 30000; DoIO((struct IORequest *)t); }
    CloseDevice((struct IORequest *)t); DeleteIORequest((struct IORequest *)t); DeleteMsgPort(p); return 0;
}
int main(int c, char **v)
{
    static const char *const nm[] = { "microhz", "vblank", "eclock", "waituntil", "waiteclock" };
    int u, i, bad = 0;
    if (c > 1 && v[1][0] == 'l') return loop();
    if (c > 1) *(volatile UBYTE *)0xBFED01 = 0x7f;
    for (u = 0; u < 3; u++) {
        struct MsgPort *p = CreateMsgPort(); struct timerequest *t = (struct timerequest *)CreateIORequest(p, sizeof *t); struct EClockVal e;
        if (!t || OpenDevice("timer.device", u, (struct IORequest *)t, 0)) { printf("%s: does not open\n", nm[u]); continue; }
        { struct Device *TimerBase = t->tr_node.io_Device; register struct Device *a6 __asm("a6") = TimerBase; register struct EClockVal *a0 __asm("a0") = &e; register ULONG d0 __asm("d0");
          __asm volatile("jsr -60(a6)" : "=r"(d0) : "r"(a6), "r"(a0) : "d1", "a1", "cc", "memory"); t->tr_time.tv_secs = 0; t->tr_time.tv_micro = u == 2 ? d0 / 10 : 100000; }
        t->tr_node.io_Command = TR_ADDREQUEST; SendIO((struct IORequest *)t);
        for (i = 0; i < 100 && !CheckIO((struct IORequest *)t); i++) WaitTOF();
        printf("%s: %s\n", nm[u], i < 100 ? "ticks" : "DEAD"); if (i == 100) { bad = 10; AbortIO((struct IORequest *)t); }
        WaitIO((struct IORequest *)t); CloseDevice((struct IORequest *)t); DeleteIORequest((struct IORequest *)t); DeleteMsgPort(p);
    }
    return bad;
}
