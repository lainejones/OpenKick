/* SPDX-License-Identifier: MPL-2.0 */
/* incmp: what input.device answers and what its handlers get, for comparing two ROMs. Keys and mouse come from outside on a schedule (intest.py).
 * Parts wait for a mains-tick clock that starts when the program does. "ours": also what 3.1's may not survive. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <devices/gameport.h>
#include <devices/timer.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
extern void BeginIO(struct IORequest *);

extern struct ExecBase *SysBase;
extern void h_entry(void);
/* handler(a0 = events, a1 = data) -> d0 */
__asm("_h_entry: movem.l d2-d7/a2-a6,-(sp)\n move.l a1,-(sp)\n move.l a0,-(sp)\n jsr _handler\n addq.l #8,sp\n movem.l (sp)+,d2-d7/a2-a6\n rts\n");

struct Rec { UBYTE who, cls, sub, more; UWORD code, qual; ULONG addr; struct timeval tv; UWORD call; } ;
#define MAX 3000
static struct Rec *rec; static volatile ULONG nrec; static volatile UWORD calls; static volatile UBYTE timers, eat, change;
struct H { struct Interrupt is; UBYTE who; } h[4];
static struct InputEvent extra;

struct InputEvent *handler(struct InputEvent *e, struct H *x)
{
    struct InputEvent *p;
    if (x->who == 1) calls++;
    for (p = e; p; p = p->ie_NextEvent) {
        struct Rec *r = &rec[nrec];
        if (p->ie_Class == IECLASS_TIMER && !timers) continue;
        if (nrec >= MAX) break;
        r->who = x->who; r->cls = p->ie_Class; r->sub = p->ie_SubClass; r->more = p->ie_NextEvent != 0; r->code = p->ie_Code; r->qual = p->ie_Qualifier; r->addr = (ULONG)p->ie_EventAddress; r->tv = *(struct timeval *)&p->ie_TimeStamp; r->call = calls;
        nrec++;
    }
    if (eat == x->who) return 0;
    if (change == x->who && e && e->ie_Class == IECLASS_RAWKEY) { extra = *e; extra.ie_Code ^= 1; extra.ie_NextEvent = e; return &extra; }
    return e;
}
static struct MsgPort *port; static struct IOStdReq *io; static struct timeval t0;
static void now(struct timeval *t) { struct MsgPort *p = CreateMsgPort(); struct timerequest *r = (APTR)CreateIORequest(p, sizeof(*r)); OpenDevice("timer.device", UNIT_VBLANK, (APTR)r, 0); r->tr_node.io_Command = TR_GETSYSTIME; DoIO((APTR)r); *t = r->tr_time; CloseDevice((APTR)r); DeleteIORequest((APTR)r); DeleteMsgPort(p); }
static LONG ms(struct timeval *t) { return (LONG)(t->tv_secs - t0.tv_secs) * 1000 + ((LONG)t->tv_micro - (LONG)t0.tv_micro) / 1000; }
static void until(LONG m) { struct timeval t; for (;;) { now(&t); if (ms(&t) >= m) return; Delay(2); } }
static void show(const char *title)
{
    ULONG i, n; LONG last = 0; struct Rec *r;
    Delay(8); n = nrec;
    printf("%s: %d events\n", title, (int)n);
    for (i = 0; i < n; i++) { r = &rec[i]; LONG t = ms(&r->tv); int same = 0;
        while (r->sub == 1 && i + 1 < n && r[1].cls == r->cls && r[1].code == r->code && r[1].addr == r->addr && r[1].qual == r->qual) { same++; i++; r++; }
        if (same) printf("  (%d times)\n", same + 1);
        printf("  h%d %02x.%02x code %04x qual %04x addr %08lx %s", r->who, r->cls, r->sub, r->code, r->qual, (unsigned long)(r->cls == IECLASS_RAWKEY || r->cls == IECLASS_RAWMOUSE || r->addr < 0x10000 ? r->addr : 0xffffffff), r->more ? "+" : "");
        if (r->tv.tv_secs < 1000 && t0.tv_secs > 1000) printf(" T %ld.%ld\n", (long)r->tv.tv_secs, (long)r->tv.tv_micro); else { printf(" @%ld d%ld\n", (long)t, (long)(t - last)); last = t; } }
    Forbid(); nrec = 0; Permit(); fflush(stdout);
}
/* which commands are answered on the spot when that is allowed */
static void quick(UWORD c, ULONG w, ULONG len, APTR data)
{
    int q; io->io_Command = c; io->io_Actual = w; io->io_Length = len; io->io_Data = data; io->io_Error = 0x33; io->io_Flags = IOF_QUICK; BeginIO((APTR)io); q = io->io_Flags & IOF_QUICK; if (!q) WaitIO((APTR)io);
    printf("quick %d: %s error %d\n", c, q ? "at once" : "queued", io->io_Error);
}
static int cmd(const char *name, UWORD c, APTR data, ULONG len, UBYTE flags)
{
    io->io_Command = c; io->io_Data = data; io->io_Length = len; io->io_Actual = 0x55; io->io_Error = 0x33; io->io_Flags = flags; io->io_Offset = 0;
    BeginIO((APTR)io);
    { int quick = io->io_Flags & IOF_QUICK, i; if (!quick) { for (i = 0; i < 100 && !CheckIO((APTR)io); i++) Delay(1); if (!CheckIO((APTR)io)) { printf("%s: never answered\n", name); AbortIO((APTR)io); } WaitIO((APTR)io); }
      printf("%s: error %d actual %lx quick %d\n", name, io->io_Error, (unsigned long)io->io_Actual, quick != 0); fflush(stdout); return io->io_Error; }
}
static void timecmd(const char *n, UWORD c, ULONG s, ULONG u) { io->io_Command = c; io->io_Actual = s; io->io_Length = u; io->io_Flags = 0; io->io_Error = 0x33; DoIO((APTR)io); printf("%s: error %d time %ld.%ld\n", n, io->io_Error, (long)io->io_Actual, (long)io->io_Length); }
static void port1(int unit)
{
    struct IOStdReq *q = CreateIORequest(port, sizeof(*q)); BYTE t = 99; struct GamePortTrigger g = { 0, 0, 0, 0 }; int r = OpenDevice("gameport.device", unit, (APTR)q, 0);
    if (!r) { q->io_Command = GPD_ASKCTYPE; q->io_Data = &t; q->io_Length = 1; DoIO((APTR)q); q->io_Command = GPD_ASKTRIGGER; q->io_Data = &g; q->io_Length = sizeof(g); DoIO((APTR)q); CloseDevice((APTR)q); }
    printf("port %d: open %d type %d trigger %x %d %d %d\n", unit, r, t, g.gpt_Keys, g.gpt_Timeout, g.gpt_XDelta, g.gpt_YDelta); DeleteIORequest((APTR)q);
}
static void hset(struct H *x, UBYTE who, BYTE pri) { x->who = who; x->is.is_Node.ln_Pri = pri; x->is.is_Node.ln_Name = "incmp"; x->is.is_Node.ln_Type = 0; x->is.is_Data = x; x->is.is_Code = h_entry; }
static UWORD peek(void) { register ULONG d0 __asm("d0"); register APTR a6 __asm("a6") = io->io_Device; __asm volatile("jsr a6@(-42)" : "=r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return d0; }
static void write1(const char *n, UBYTE cls, UWORD code, UWORD qual, ULONG addr)
{
    static struct InputEvent e; memset(&e, 0, sizeof(e)); e.ie_Class = cls; e.ie_Code = code; e.ie_Qualifier = qual; e.ie_EventAddress = (APTR)addr; e.ie_TimeStamp.tv_secs = 5; e.ie_TimeStamp.tv_micro = 6;
    cmd(n, IND_WRITEEVENT, &e, sizeof(e), 0); printf("  after: stamp %s next %lx peek %04x\n", e.ie_TimeStamp.tv_secs == 5 ? "kept" : "set", (unsigned long)e.ie_NextEvent, peek());
}
int main(int argc, char **argv)
{
    int ours = argc > 1, i; struct Task *t; struct Library *l; static struct InputEvent e[3]; static UBYTE b; struct GamePortTrigger g;
    rec = AllocVec(sizeof(*rec) * MAX, MEMF_CLEAR); port = CreateMsgPort(); io = CreateIORequest(port, sizeof(*io)); now(&t0); SetTaskPri(FindTask(0), 5);
    printf("open 0: %d\n", OpenDevice("input.device", 0, (APTR)io, 0)); l = (APTR)io->io_Device;
    printf("device %s %d neg %d pos %d flags %x type %d unit %d\n", l->lib_Node.ln_Name, l->lib_Version, l->lib_NegSize, l->lib_PosSize, l->lib_Flags, l->lib_Node.ln_Type, io->io_Unit != 0);
    { struct IOStdReq *q = CreateIORequest(port, sizeof(*q)); int r = OpenDevice("input.device", 1, (APTR)q, 0); printf("open 1: %d\n", r); if (!r) CloseDevice((APTR)q); DeleteIORequest((APTR)q); }
    Forbid(); t = FindTask("input.device"); Permit();
    printf("task: %s pri %d type %d stack %ld\n", t ? "there" : "none", t ? t->tc_Node.ln_Pri : 0, t ? t->tc_Node.ln_Type : 0, t ? (long)((ULONG)t->tc_SPUpper - (ULONG)t->tc_SPLower) : 0);
    printf("peek %04x\n", peek()); port1(0); port1(1);
    hset(&h[0], 1, 100); hset(&h[1], 2, 51); hset(&h[2], 3, 100); hset(&h[3], 4, -20);
    cmd("add 1", IND_ADDHANDLER, &h[0], 0, 0);
    timers = 1; Delay(55); timers = 0; show("timer events in 1.1 s");
    cmd("add 2 quick", IND_ADDHANDLER, &h[1], 0, IOF_QUICK); cmd("add 3", IND_ADDHANDLER, &h[2], 0, 0); cmd("add 4", IND_ADDHANDLER, &h[3], sizeof(struct Interrupt), 0);
    write1("write key 20", IECLASS_RAWKEY, 0x20, 0, 0x01020304); show("order");
    cmd("rem 3", IND_REMHANDLER, &h[2], 0, 0);
    eat = 2; write1("write key a0", IECLASS_RAWKEY, 0xa0, 0, 0); show("eaten by 2"); eat = 0;
    change = 1; write1("write key 40", IECLASS_RAWKEY, 0x40, 0, 0); change = 0; write1("write key c0", IECLASS_RAWKEY, 0xc0, 0, 0); show("one more from 1");
    cmd("rem 2", IND_REMHANDLER, &h[1], 0, 0); cmd("rem 4", IND_REMHANDLER, &h[3], 0, 0);
    if (ours) cmd("rem 4 again", IND_REMHANDLER, &h[3], 0, 0);
    /* what a written event changes */
    write1("shift down", IECLASS_RAWKEY, 0x60, 0, 0); write1("key 21", IECLASS_RAWKEY, 0x21, 0, 0); write1("key a1", IECLASS_RAWKEY, 0xa1, 0x8000, 0); write1("shift up", IECLASS_RAWKEY, 0xe0, 0, 0);
    write1("key 22 with qual", IECLASS_RAWKEY, 0x22, 0x0008, 0); write1("key a2", IECLASS_RAWKEY, 0xa2, 0, 0); write1("key 23", IECLASS_RAWKEY, 0x23, 0, 0); write1("key 24", IECLASS_RAWKEY, 0x24, 0, 0); write1("key a3", IECLASS_RAWKEY, 0xa3, 0, 0); write1("key a4", IECLASS_RAWKEY, 0xa4, 0, 0);
    write1("left down", IECLASS_RAWMOUSE, 0x68, 0, 0x00030004); write1("nothing", IECLASS_RAWMOUSE, 0xff, 0, 0x00010001); write1("left up", IECLASS_RAWMOUSE, 0xe8, 0, 0); write1("right down", IECLASS_RAWMOUSE, 0x69, 0x8000, 0); write1("right up", IECLASS_RAWMOUSE, 0xe9, 0x8000, 0);
    write1("middle down", IECLASS_RAWMOUSE, 0x6a, 0x8000, 0x7fff8001); write1("middle up", IECLASS_RAWMOUSE, 0xea, 0x8000, 0);
    write1("null", IECLASS_NULL, 0x1234, 0x4321, 7); write1("timer", IECLASS_TIMER, 3, 4, 5); write1("newprefs", IECLASS_NEWPREFS, 3, 4, 5); write1("inserted", IECLASS_DISKINSERTED, 3, 4, 5); write1("class 30", 0x30, 0x1111, 0x2222, 0x3333);
    show("written");
    memset(e, 0, sizeof(e)); for (i = 0; i < 3; i++) { e[i].ie_Class = IECLASS_RAWKEY; e[i].ie_Code = 0x30 + (i & 1) + (i == 2 ? 0x80 : 0); e[i].ie_NextEvent = i < 2 ? &e[i + 1] : 0; }
    cmd("write chain", IND_WRITEEVENT, e, sizeof(e), 0); printf("  next %d\n", e[0].ie_NextEvent == &e[1]); show("chain of 3"); write1("key b1", IECLASS_RAWKEY, 0xb1, 0, 0); show("up");
    e[0].ie_NextEvent = 0; e[0].ie_Class = 0; cmd("write quick", IND_WRITEEVENT, e, sizeof(e[0]), IOF_QUICK); cmd("write length 0", IND_WRITEEVENT, e, 0, 0); cmd("write length 5", IND_WRITEEVENT, e, 5, 0); show("lengths");
    { static UBYTE no = 0, mouse = GPCT_MOUSE; static struct GamePortTrigger z = { GPTF_UPKEYS | GPTF_DOWNKEYS, 0, 1, 1 };
      quick(IND_SETTHRESH, 0, 600000, 0); quick(IND_SETPERIOD, 0, 40000, 0); quick(IND_SETMPORT, 0, 1, &no); quick(IND_SETMTYPE, 0, 1, &mouse); quick(IND_SETMTRIG, 0, sizeof(z), &z);
      quick(CMD_CLEAR, 0, 0, 0); quick(CMD_UPDATE, 0, 0, 0); quick(100, 0, 0, 0); quick(CMD_START, 0, 0, 0); }
    /* the times: a struct timerequest, its time lies where io_Actual and io_Length are */
    show("before the keys"); { ULONG n, i; int up = 0; printf("waiting for F10\n"); fflush(stdout); while (!up) { Delay(1); n = nrec; for (i = 0; i < n; i++) if (rec[i].cls == 1 && rec[i].code == 0xd9) { t0 = rec[i].tv; t0.tv_secs -= 12; up = 1; } } Forbid(); nrec = 0; Permit(); }
    until(16500); show("a: keys as they come, 20 held 1.5 s, shift");
    printf("peek %04x\n", peek());
    timecmd("threshold 0.2", IND_SETTHRESH, 0, 200000); timecmd("period 0.05", IND_SETPERIOD, 0, 50000);
    until(20500); show("b: 21 held 1 s, 22 pressed meanwhile, 21 up");
    timecmd("threshold 1.0", IND_SETTHRESH, 1, 0); timecmd("period 0.3", IND_SETPERIOD, 0, 300000);
    until(24500); show("c: 23 held 2 s");
    timecmd("threshold 0.4", IND_SETTHRESH, 0, 400000); timecmd("period 0.1", IND_SETPERIOD, 0, 100000);
    until(28500); show("d: shift held 1 s, then with 24 held 1 s, 62 (caps), 64+24, dead keys 31 32 33");
    /* does a written key repeat, and does it end the repeat of a real one */
    write1("key 34 down", IECLASS_RAWKEY, 0x34, 0, 0); until(30000); show("e: written key held"); write1("key b4", IECLASS_RAWKEY, 0xb4, 0, 0); show("e2");
    until(31200); write1("key 35 while 36 is held", IECLASS_RAWKEY, 0x35, 0, 0); until(33500); show("f: 36 held 2 s from 30.5"); write1("key b5", IECLASS_RAWKEY, 0xb5, 0, 0); show("f2");
    /* the mouse */
    { static struct GamePortTrigger z; z = (struct GamePortTrigger){ GPTF_UPKEYS | GPTF_DOWNKEYS, 0, 1, 1 }; g = z; }
    until(34000); show("before the mouse"); until(39000); show("g: mouse in port 1: buttons, way, buttons with a key");
    printf("peek %04x\n", peek());
    b = 1; cmd("mport 1", IND_SETMPORT, &b, 1, 0); port1(0); port1(1); b = GPCT_MOUSE; cmd("mtype mouse", IND_SETMTYPE, &b, 1, 0); cmd("mtrig", IND_SETMTRIG, &g, sizeof(g), 0);
    until(43000); show("h: mouse in port 2"); port1(0); port1(1);
    b = GPCT_RELJOYSTICK; cmd("mtype joystick", IND_SETMTYPE, &b, 1, 0); g.gpt_Timeout = 25; g.gpt_Keys = GPTF_DOWNKEYS; cmd("mtrig 25", IND_SETMTRIG, &g, sizeof(g), 0);
    until(45000); show("i: joystick, an event after 25 pictures at the latest");
    b = 2; cmd("mport 2", IND_SETMPORT, &b, 1, 0); port1(0); port1(1); if (ours) { cmd("mport length 0", IND_SETMPORT, &b, 0, 0); cmd("mtype length 0", IND_SETMTYPE, &b, 0, 0); cmd("mtrig length 1", IND_SETMTRIG, &g, 1, 0); }
    b = 0; cmd("mport 0", IND_SETMPORT, &b, 1, 0); b = GPCT_MOUSE; cmd("mtype mouse", IND_SETMTYPE, &b, 1, 0); g.gpt_Timeout = 0; g.gpt_Keys = 3; cmd("mtrig", IND_SETMTRIG, &g, sizeof(g), 0);
    until(48000); show("j: mouse in port 1 again");
    port1(0); port1(1);
    until(49300); printf("shift and left held: peek %04x\n", peek()); until(50300); show("k: shift and left button held, keypad key held while the mouse moves");
    until(52200); show("l: 21 held 1.5 s, shift for 0.3 s in between");
    cmd("add 4", IND_ADDHANDLER, &h[3], 0, 0); until(52900); printf("amiga held: peek %04x\n", peek()); until(54200); show("m: left Amiga held, cursor right, then with left Alt; handler 4 is behind Intuition"); cmd("rem 4", IND_REMHANDLER, &h[3], 0, 0);
    until(66200); show("n: held 0.7 s each: 68 6b 70 79 3e(keypad) 5f 67, 69 6a 77 71-76 47 48");
    cmd("command 0", CMD_INVALID, 0, 0, 0); cmd("read", CMD_READ, 0, 0, 0); cmd("write", CMD_WRITE, 0, 0, 0); cmd("update", CMD_UPDATE, 0, 0, 0); cmd("clear", CMD_CLEAR, 0, 0, 0); cmd("command 8", 8, 0, 0, 0); cmd("command 17", 17, 0, 0, 0); cmd("command 100", 100, 0, 0, 0);
        write1("still there", IECLASS_RAWKEY, 0x20, 0, 0); write1("up", IECLASS_RAWKEY, 0xa0, 0, 0); show("after the odd commands"); printf("safe part ended\n"); fflush(stdout);
    cmd("start", CMD_START, 0, 0, 0); cmd("flush", CMD_FLUSH, 0, 0, 0); cmd("stop", CMD_STOP, 0, 0, 0);
    io->io_Command = IND_WRITEEVENT; e[0].ie_NextEvent = 0; e[0].ie_Class = IECLASS_RAWKEY; e[0].ie_Code = 0x26; io->io_Data = e; io->io_Length = sizeof(e[0]); io->io_Flags = 0; io->io_Error = 0; SendIO((APTR)io);
    Delay(25); printf("write while stopped: %s\n", CheckIO((APTR)io) ? "answered" : "waits"); show("stopped");
    { struct IOStdReq *q = CreateIORequest(port, sizeof(*q)); *q = *io; q->io_Command = CMD_START; q->io_Flags = IOF_QUICK; q->io_Error = 0; BeginIO((APTR)q); Delay(10); printf("start: error %d; write %s\n", q->io_Error, CheckIO((APTR)io) ? "answered" : "waits"); }
    show("started"); if (CheckIO((APTR)io)) WaitIO((APTR)io); if (ours) { cmd("reset", CMD_RESET, 0, 0, 0); write1("key 27", IECLASS_RAWKEY, 0x27, 0, 0); write1("key a7", IECLASS_RAWKEY, 0xa7, 0, 0); show("after reset"); }
    cmd("rem 1", IND_REMHANDLER, &h[0], 0, 0);
    printf("open count %d\n", l->lib_OpenCnt);
    printf("ended\n"); fflush(stdout); for (;;) Wait(0);                /* the handlers are in this program */
}
