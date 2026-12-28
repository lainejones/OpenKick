/* SPDX-License-Identifier: MPL-2.0 */
/* input.device for OpenKick. Written from the NDK headers, the autodocs and tests against the original; docs/input.md.
 *
 * A task reads the keyboard and the mouse, makes key repeat and a timer event about every tenth of a second, and passes each event to the handlers, one after the
 * other by priority. Commands go to the task too: so a handler never runs twice at a time, and once DoIO() is back from IND_REMHANDLER it runs no more. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <exec/io.h>
#include <devices/gameport.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <devices/keyboard.h>
#include <devices/timer.h>
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define STACK 4096
#define TICK 100000                     /* microseconds between timer events; the vertical blank unit makes 120,000 of it with 50 pictures a second */

struct Dev {
    struct Library lib;
    UWORD low, high;                    /* qualifiers: of the last key event; of the last mouse event */
    struct ExecBase *sys;
    struct MinList handlers;
    struct MsgPort cmds, back;          /* what programs want; our own requests */
    struct IOStdReq key, mouse, set;    /* reads; "set" is for the controller's type and trigger */
    struct timerequest tick, rep;
    struct timeval thresh, period;
    struct InputEvent keyev, mouseev;   /* as read */
    struct InputEvent ev;               /* as the handlers get it */
    UBYTE prev[4];                      /* the last two keys: code, qualifiers */
    UBYTE repkey, reading, port, pad;   /* the key that repeats, 0xff = none; a port is open and a read out; which one */
    struct Task task;
    ULONG stack[STACK / 4];
};
__asm("INDSIZE = 4624\n");
_Static_assert(sizeof(struct Dev) == 4624, "the size in the assembler line above");

#define SysBase d->sys
extern const char i_name[], i_id[], i_kbd[], i_gp[], i_tim[];
extern void i_task(void);
extern struct InputEvent *i_call(register struct InputEvent *e REG(a0), register struct Interrupt *i REG(a1));

static void newlist(struct List *l) { l->lh_Head = (APTR)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (APTR)l; }
static void systime(struct Dev *d, struct timeval *t)
{
    register APTR a0 REG(a0) = t; register APTR a6 REG(a6) = d->tick.tr_node.io_Device;
    __asm volatile("jsr a6@(-66:W)" : "+r"(a0) : "r"(a6) : "d0", "d1", "a1", "cc", "memory");
}
static void pass(struct Dev *d, struct InputEvent *e)
{
    struct Node *h, *next;
    e->ie_NextEvent = 0; systime(d, (APTR)&e->ie_TimeStamp);
    for (h = (APTR)d->handlers.mlh_Head; e && (next = h->ln_Succ); h = next) e = i_call(e, (APTR)h);
}
static void sendkey(struct Dev *d, UWORD code, UWORD qual, ULONG addr)
{
    struct InputEvent *e = &d->ev;
    e->ie_Class = IECLASS_RAWKEY; e->ie_SubClass = 0; e->ie_Code = code; e->ie_Qualifier = d->low | d->high | qual; e->ie_EventAddress = (APTR)addr;
    pass(d, e);
}
static void later(struct Dev *d, struct timerequest *t, struct timeval *v)
{
    t->tr_node.io_Command = TR_ADDREQUEST; t->tr_time = *v; SendIO((APTR)t);
}
static void norepeat(struct Dev *d)
{
    if (d->repkey == 0xff) return;
    d->repkey = 0xff; AbortIO((APTR)&d->rep); WaitIO((APTR)&d->rep);
}
static void key(struct Dev *d)
{
    UWORD code = d->keyev.ie_Code; UBYTE c = code & 0x7f; ULONG before = 0;
    d->low = d->keyev.ie_Qualifier & 0x0fff;
    if (code & 0x80) { if (c == d->repkey) norepeat(d); }
    else if (c < 0x60 || (c > 0x6a && c < 0x72)) {              /* as 3.1: not the qualifiers, the mouse's codes, 72 to 77 and the keyboard's own */
        before = *(ULONG *)d->prev; *(ULONG *)d->prev = (ULONG)c << 24 | (ULONG)(UBYTE)d->low << 16 | before >> 16;
        norepeat(d); d->repkey = c; later(d, &d->rep, &d->thresh);
    }
    sendkey(d, code, 0, before);
}
static void readkey(struct Dev *d) { d->key.io_Command = KBD_READEVENT; d->key.io_Data = &d->keyev; d->key.io_Length = sizeof(d->keyev); SendIO((APTR)&d->key); }
static void readmouse(struct Dev *d) { d->mouse.io_Command = GPD_READEVENT; d->mouse.io_Data = &d->mouseev; d->mouse.io_Length = sizeof(d->mouseev); SendIO((APTR)&d->mouse); }

/* a command to the controller, if there is a port; its error */
static BYTE setport(struct Dev *d, UWORD cmd, APTR data, ULONG len)
{
    if (!d->reading) return 0;
    d->set.io_Device = d->mouse.io_Device; d->set.io_Unit = d->mouse.io_Unit;
    d->set.io_Command = cmd; d->set.io_Data = data; d->set.io_Length = len; DoIO((APTR)&d->set);
    return d->set.io_Error;
}
/* to the port n and make it a mouse, if there is no other controller. A port that does not exist: without a mouse then, and no error, as 3.1 */
static void useport(struct Dev *d, UBYTE n)
{
    struct IOStdReq *m = &d->mouse; BYTE t = GPCT_NOCONTROLLER; struct GamePortTrigger g;
    if (d->reading) {
        if (n == d->port) return;
        AbortIO((APTR)m); WaitIO((APTR)m); setport(d, GPD_SETCTYPE, &t, 1); CloseDevice((APTR)m); d->reading = 0;
    }
    if (OpenDevice((char *)i_gp, n, (APTR)m, 0)) return;
    d->port = n; d->reading = 1;
    setport(d, GPD_ASKCTYPE, &t, 1);
    if (t == GPCT_NOCONTROLLER) {
        t = GPCT_MOUSE; setport(d, GPD_SETCTYPE, &t, 1);
        g.gpt_Keys = GPTF_UPKEYS | GPTF_DOWNKEYS; g.gpt_Timeout = 0; g.gpt_XDelta = g.gpt_YDelta = 1; setport(d, GPD_SETTRIGGER, &g, sizeof(g));
    }
    readmouse(d);
}
static void command(struct Dev *d, struct IOStdReq *io)
{
    BYTE err = 0;
    switch (io->io_Command) {
    case IND_ADDHANDLER: Enqueue((APTR)&d->handlers, io->io_Data); break;
    case IND_REMHANDLER: Remove(io->io_Data); break;
    case IND_WRITEEVENT: pass(d, io->io_Data); break;           /* the qualifiers and the repeat are the real keyboard's */
    case IND_SETMPORT: useport(d, *(UBYTE *)io->io_Data); break;
    case IND_SETMTYPE: err = setport(d, GPD_SETCTYPE, io->io_Data, 1); break;
    case IND_SETMTRIG: err = setport(d, GPD_SETTRIGGER, io->io_Data, sizeof(struct GamePortTrigger)); io->io_Actual = d->set.io_Actual; break;
    }
    io->io_Error = err; ReplyMsg((APTR)io);
}
void i_main(struct Dev *d)
{
    struct Message *m;
    d->cmds.mp_SigTask = d->back.mp_SigTask = &d->task; d->cmds.mp_SigBit = AllocSignal(-1); d->back.mp_SigBit = AllocSignal(-1);
    Forbid(); d->cmds.mp_Flags = PA_SIGNAL; if (d->cmds.mp_MsgList.lh_Head->ln_Succ) Signal(&d->task, 1 << d->cmds.mp_SigBit); Permit();        /* there may be some already */
    d->key.io_Message.mn_ReplyPort = d->mouse.io_Message.mn_ReplyPort = d->set.io_Message.mn_ReplyPort = d->tick.tr_node.io_Message.mn_ReplyPort = &d->back;
    OpenDevice((char *)i_tim, UNIT_VBLANK, (APTR)&d->tick, 0); d->rep = d->tick;
    if (!OpenDevice((char *)i_kbd, 0, (APTR)&d->key, 0)) readkey(d);
    useport(d, 0);
    { struct timeval v; v.tv_secs = 0; v.tv_micro = TICK; later(d, &d->tick, &v); }
    for (;;) {
        while ((m = GetMsg(&d->back))) {
            if (m == (APTR)&d->key) { if (!d->key.io_Error) key(d); readkey(d); }
            else if (m == (APTR)&d->mouse) {
                struct InputEvent *e = &d->ev;
                if (!d->mouse.io_Error) { d->high = d->mouseev.ie_Qualifier & 0xf000; *e = d->mouseev; e->ie_Qualifier = d->low | d->high; pass(d, e); }
                readmouse(d);
            } else if (m == (APTR)&d->rep) {
                later(d, &d->rep, &d->period); sendkey(d, d->repkey, IEQUALIFIER_REPEAT, *(ULONG *)d->prev);
            } else {
                struct InputEvent *e = &d->ev; struct timeval v;
                e->ie_Class = IECLASS_TIMER; e->ie_SubClass = 0; e->ie_Code = 0; e->ie_Qualifier = d->low | d->high; e->ie_EventAddress = 0; pass(d, e);
                v.tv_secs = 0; v.tv_micro = TICK; later(d, &d->tick, &v);
            }
        }
        if ((m = GetMsg(&d->cmds))) command(d, (APTR)m);
        else Wait(1 << d->cmds.mp_SigBit | 1 << d->back.mp_SigBit);
    }
}

struct Library *i_init(register struct Dev *d REG(d0), register struct ExecBase *sys REG(a6))
{
    struct Task *t = &d->task;
    d->sys = sys;
    d->lib.lib_Node.ln_Type = NT_DEVICE; d->lib.lib_Node.ln_Name = (char *)i_name; d->lib.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    d->lib.lib_Version = 40; d->lib.lib_Revision = 100; d->lib.lib_IdString = (APTR)i_id;
    newlist((APTR)&d->handlers); newlist(&d->cmds.mp_MsgList); newlist(&d->back.mp_MsgList);
    d->cmds.mp_Node.ln_Type = d->back.mp_Node.ln_Type = NT_MSGPORT; d->cmds.mp_Flags = PA_IGNORE;
    d->repkey = 0xff; d->thresh.tv_micro = 600000; d->period.tv_micro = 40000;
    t->tc_Node.ln_Type = NT_TASK; t->tc_Node.ln_Pri = 20; t->tc_Node.ln_Name = (char *)i_name; t->tc_UserData = d;
    t->tc_SPLower = d->stack; t->tc_SPUpper = t->tc_SPReg = d->stack + STACK / 4;
    newlist(&t->tc_MemEntry);
    AddTask(t, i_task, 0);
    return &d->lib;
}
LONG i_open(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6)) { d->lib.lib_OpenCnt++; io->io_Device = (APTR)d; io->io_Unit = (APTR)&d->cmds; io->io_Error = 0; return 0; }
ULONG i_close(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6)) { io->io_Unit = 0; io->io_Device = 0; d->lib.lib_OpenCnt--; return 0; }
UWORD i_peek(register struct Dev *d REG(a6)) { return (d->low & 0x00ff) | (d->high & 0x7000); }

LONG i_abortio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Node *x; LONG r = -1;
    Forbid();                                                   /* the task takes them with GetMsg(); interrupts only add at the end */
    Disable();
    for (x = d->cmds.mp_MsgList.lh_Head; x->ln_Succ; x = x->ln_Succ)
        if (x == (APTR)io) { Remove(x); io->io_Error = IOERR_ABORTED; ReplyMsg((APTR)io); r = 0; break; }
    Enable(); Permit();
    return r;
}
void i_beginio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    UWORD c = io->io_Command;
    io->io_Message.mn_Node.ln_Type = NT_MESSAGE; io->io_Error = 0;
    if (c == IND_SETTHRESH || c == IND_SETPERIOD) {             /* at once: Intuition's request may belong to another task, which would get the signal */
        Forbid(); *(c == IND_SETTHRESH ? &d->thresh : &d->period) = ((struct timerequest *)io)->tr_time; Permit();
    } else if (c >= IND_ADDHANDLER && c <= IND_SETMTRIG) { io->io_Flags &= ~IOF_QUICK; PutMsg(&d->cmds, (APTR)io); return;
    } else if (c != CMD_RESET && (c < CMD_CLEAR || c > CMD_FLUSH)) io->io_Error = IOERR_NOCMD;
    if (!(io->io_Flags & IOF_QUICK)) ReplyMsg((APTR)io);
}
