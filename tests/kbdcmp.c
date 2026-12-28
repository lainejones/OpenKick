/* SPDX-License-Identifier: MPL-2.0 */
/* kbdcmp - what does keyboard.device answer? Keys come from the emulator (kbdtest.py) at fixed times; F10 ends a part. Lines beginning "~" are times. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <exec/execbase.h>
#include <devices/keyboard.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>

static struct MsgPort *port; static struct IOStdReq *a, *b, *c;
static struct InputEvent ev[300]; static UBYTE m[64];
static void beginio(struct IOStdReq *io)
{
    register struct IOStdReq *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = io->io_Device;
    __asm volatile("jsr a6@(-30:W)" : "+r"(a1) : "r"(a6) : "d0", "d1", "a0", "cc", "memory");
}
static LONG abortio(struct IOStdReq *io)
{
    register struct IOStdReq *a1 __asm("a1") = io; register struct Device *a6 __asm("a6") = io->io_Device; register LONG d0 __asm("d0");
    __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory"); return d0;
}
static void go(struct IOStdReq *io, UWORD cmd, APTR data, ULONG len, UBYTE fl)
{
    io->io_Command = cmd; io->io_Data = data; io->io_Length = len; io->io_Actual = 0x55; io->io_Offset = 0x66; io->io_Error = 0x77; io->io_Flags = fl; io->io_Message.mn_Node.ln_Type = NT_MESSAGE; beginio(io);
}
/* the reply, if it is there within so many 1/50 s */
static int got(struct IOStdReq *io, int n) { struct Message *x; do { if ((x = GetMsg(port))) return x == (APTR)io ? 1 : 2; if (n) Delay(1); } while (n-- > 0); return 0; }
static void res(const char *s, struct IOStdReq *io, int msg)
{ printf("%s: msg %d err %d act %ld len %ld off %lx fl %x type %d\n", s, msg, io->io_Error, io->io_Actual, io->io_Length, io->io_Offset, io->io_Flags & 0x7f, io->io_Message.mn_Node.ln_Type); }
static void evs(struct InputEvent *e, int n) { for (; n > 0; n--, e++) printf("  c%d.%d %02x q%04x %02x%02x %02x%02x t%lx.%lx n%d\n", e->ie_Class, e->ie_SubClass, e->ie_Code, e->ie_Qualifier, e->ie_Prev1DownCode, e->ie_Prev1DownQual, e->ie_Prev2DownCode, e->ie_Prev2DownQual, e->ie_TimeStamp.tv_secs, e->ie_TimeStamp.tv_micro, e->ie_NextEvent == e + 1 ? 1 : e->ie_NextEvent ? 2 : 0); }
static int hx(int sh) { int i; for (i = 0; i < sh; i++) printf("%02x", m[i]); printf("\n"); return 0; }
/* waits for F10 up, showing what comes */
static void until(const char *s, struct IOStdReq *io, ULONG room)
{
    int n; printf("-- %s\n", s); fflush(stdout);
    for (;;) { memset(ev, 0xEE, sizeof(ev)); go(io, KBD_READEVENT, ev, room, 0); if (got(io, 1500) != 1) { printf("nothing came\n"); abortio(io); got(io, 10); return; }
        if (io->io_Error) { res("read", io, 1); return; } n = io->io_Actual / sizeof(ev[0]); evs(ev, n); if (n && ev[n - 1].ie_Code == 0xd9) return; }
}
static struct IOStdReq *stopped; static volatile int hn, hseq[8]; 
extern void handler(void);
__asm("_handler: move.l a1,-(sp)\n jsr _handled\n addq.l #4,sp\n rts\n");
void handled(int which) { if (hn < 8) hseq[hn++] = which; }

int main(int argc, char **argv)
{
    int ours = argc > 1;                /* also what 3.1's does not survive */
    int i, k, r; static struct Interrupt h[3];
    setvbuf(stdout, NULL, _IOLBF, 1024);
    port = CreateMsgPort(); a = (APTR)CreateIORequest(port, sizeof(*a)); b = (APTR)CreateIORequest(port, sizeof(*b)); c = (APTR)CreateIORequest(port, sizeof(*c));
    if (ours && argv[1][0] == 'r') {        /* reset handlers: Ctrl-Amiga-Amiga comes from outside. Each picture that passes is written down, so the log ends when the machine does */
        OpenDevice("keyboard.device", 0, (APTR)c, 0); setvbuf(stdout, NULL, _IONBF, 0);
        for (i = 0; i < 3; i++) { h[i].is_Node.ln_Pri = i * 16 - 16; h[i].is_Node.ln_Name = "kbdcmp"; h[i].is_Data = (APTR)(i + 1); h[i].is_Code = (APTR)handler; go(c, KBD_ADDRESETHANDLER, &h[i], sizeof(h[i]), 1); got(c, 0); }
        printf("handlers in\n"); for (i = 0; i < 1500 && !hn; i++) Delay(1);
        printf("called: %d:", hn); for (i = 0; i < hn; i++) printf(" %d", hseq[i]); printf("\n");
        for (i = 0; i < 3; i++) { for (k = 0; k < 3; k++) { Delay(25); printf("%d ", i * 3 + k); } if (argv[1][1] == 'n') continue; go(c, KBD_RESETHANDLERDONE, &h[i], sizeof(h[i]), 0); got(c, 0); printf("done %d\n", i); }
        for (i = 0; i < 40; i++) { Delay(25); printf("+%d ", i); } printf("\nstill here\n"); return 0;
    }
    for (i = 0; i < 6; i++) { c->io_Actual = 0x55; r = OpenDevice("keyboard.device", i, (APTR)c, i); printf("open unit %d: %d err %d unit %d\n", i, r, c->io_Error, c->io_Unit != 0); if (!r) { CloseDevice((APTR)c); printf("closed: dev %lx unit %d\n", (ULONG)c->io_Device == ~0 ? 1L : 0, c->io_Unit != 0); } }
    OpenDevice("keyboard.device", 0, (APTR)a, 0); OpenDevice("keyboard.device", 0, (APTR)b, 0); OpenDevice("keyboard.device", 0, (APTR)c, 0);
    { struct Library *l = (APTR)a->io_Device; printf("lib type %d pri %d flags %x neg %d open %d name %s units %d\n~ version %d.%d pos %d %s", l->lib_Node.ln_Type, l->lib_Node.ln_Pri, l->lib_Flags, l->lib_NegSize, l->lib_OpenCnt, l->lib_Node.ln_Name, a->io_Unit != b->io_Unit, l->lib_Version, l->lib_Revision, l->lib_PosSize, (char *)l->lib_IdString); }
    for (i = 0; i < 20; i++) for (k = 0; k < 2; k++) if (i != CMD_READ && (ours || (i != CMD_FLUSH && i != CMD_RESET && i != CMD_STOP && i != CMD_START)) && i != KBD_READEVENT && i != KBD_ADDRESETHANDLER && i != KBD_REMRESETHANDLER && i != KBD_RESETHANDLERDONE) {
        char s[40]; go(c, i, m, 16, k); r = got(c, 0); sprintf(s, "command %d quick %d", i, k); res(s, c, r); }
    for (i = 0; i < 24; i++) { char s[40]; memset(m, 0xEE, sizeof(m)); go(c, KBD_READMATRIX, m, i, IOF_QUICK); r = got(c, 0); sprintf(s, "matrix %d", i); res(s, c, r); hx(26); }
    go(c, CMD_CLEAR, 0, 0, 0); got(c, 0);
    if (ours) for (i = 0; i < 2; i++) { go(c, KBD_READEVENT, ev, i * 21, IOF_QUICK); r = got(c, 0); res(i ? "event 21" : "event 0", c, r); if (!r && !(c->io_Flags & IOF_QUICK)) { r = abortio(c); k = got(c, 10); printf(" abort %d ", r); res("", c, k); } }
    if (ours) { go(c, KBD_READEVENT, ev, 22, IOF_QUICK); r = got(c, 0); res("event waits", c, r); r = abortio(c); k = got(c, 5); printf("abort %d ", r); res("", c, k); r = abortio(c); printf("again %d\n", r); }
    /* input.device reads the same queue under 3.1 and takes every other key: stopped, it takes one more at most */
    if (1) { struct IOStdReq *in = (APTR)CreateIORequest(port, sizeof(*in)); r = OpenDevice("input.device", 0, (APTR)in, 0); in->io_Command = CMD_STOP; r = DoIO((APTR)in); printf("input.device stopped: %d\n", r); stopped = in; }
    printf("ready\n"); fflush(stdout);
    /* the keys: kbdtest.py */
    until("one by one", a, 22);
    Delay(100);
    if (ours) { go(b, KBD_READEVENT, ev, sizeof(ev), IOF_QUICK); r = got(b, 0); res("the other opener, all at once", b, r); if (r || b->io_Flags & 1) evs(ev, b->io_Actual / 22); else { abortio(b); got(b, 5); }
    go(b, CMD_CLEAR, 0, 0, 0); r = got(b, 0); res("clear", b, r); go(b, KBD_READEVENT, ev, 22, 0); r = got(b, 0); res("after it", b, r); if (!r) { abortio(b); got(b, 5); } }
    until("three at a time", a, ours ? 66 : 22);
    Delay(700);                                                 /* many, nobody reads */
    for (i = 0; i < 260; i++) { memset(ev, 0xEE, sizeof(ev)); go(a, KBD_READEVENT, ev, ours ? 22 * 40 : 22, IOF_QUICK); r = got(a, 0); if (ours || i < 2 || (!r && !(a->io_Flags & 1))) res("after many", a, r); if (!r && !(a->io_Flags & 1)) { abortio(a); got(a, 5); break; } evs(ev, a->io_Actual / 22); }
    for (i = 0; i < 8; i++) { memset(m, 0, 16); go(c, KBD_READMATRIX, m, 16, IOF_QUICK); hx(16); Delay(25); }
    until("odd codes", a, 22);
    for (i = 0; i < 3; i++) { h[i].is_Node.ln_Pri = i * 16 - 16; h[i].is_Node.ln_Name = "kbdcmp"; h[i].is_Data = (APTR)(i + 1); h[i].is_Code = (APTR)handler; go(c, KBD_ADDRESETHANDLER, &h[i], sizeof(h[i]), i & 1); r = got(c, 0); res("add", c, r); }
    printf("handlers in\n"); fflush(stdout);
    until("reset warning", a, 22); printf("handlers: %d:", hn); for (i = 0; i < hn; i++) printf(" %d", hseq[i]); printf("\n");
    for (i = 0; i < 3; i++) { go(c, KBD_RESETHANDLERDONE, &h[i], sizeof(h[i]), 0); r = got(c, 0); res("done", c, r); }
    for (i = 0; i < 3; i++) { go(c, KBD_REMRESETHANDLER, &h[i], sizeof(h[i]), 0); r = got(c, 0); res("remove", c, r); }
    stopped->io_Command = CMD_START; DoIO((APTR)stopped); CloseDevice((APTR)stopped);
    CloseDevice((APTR)a); CloseDevice((APTR)b); CloseDevice((APTR)c);
    printf("ended\n"); return 0;
}
