/* SPDX-License-Identifier: MPL-2.0 */
/* keyboard.device for OpenKick. Written from the NDK headers, the autodocs, the hardware manual's appendix on the keyboard and tests against the original; docs/input.md.
 *
 * The keyboard sends a byte into CIA-A's shift register: the key's code turned left by one, inverted; bit 7 of the code says that the key goes up. Every byte has to be answered by
 * pulling the data line down for at least 85 microseconds. Every opener gets every key, from a queue of its own. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <exec/io.h>
#include <devices/keyboard.h>
#include <devices/inputevent.h>
#include <hardware/cia.h>
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define cia ((volatile struct CIA *)0xbfe001)
#define QUEUE 128                       /* keys that wait for an opener; a power of 2 */
#define KEYS 15                         /* bytes of the matrix, as 3.1's; codes from 78 on are the keyboard's own messages */
#define RESETWARNING 0x78
#define LOST 0x7d                       /* the last one in a full queue: keys after it are lost. As 3.1's */

struct Opener {
    struct MinNode node;
    struct IOStdReq *by;                /* opened with this one */
    UWORD in, out;                      /* they count on, QUEUE more is full */
    UWORD q[QUEUE];                     /* code, numeric pad as bit 8, */
    UBYTE sh[QUEUE];                    /* and the qualifier keys */
};
struct Dev {
    struct Library lib;
    UBYTE warned, held;                 /* the reset warning came once; the data line is held down until the handlers are done */
    struct ExecBase *sys;
    struct Library *res;                /* ciaa.resource */
    struct Interrupt sp;
    struct MinList openers;
    struct MinList reads;               /* KBD_READEVENTs that wait */
    struct List handlers;
    UWORD todo;                         /* handlers that are not done yet */
    UBYTE matrix[KEYS + 1];
};
__asm("KBDSIZE = 122\n");
_Static_assert(sizeof(struct Dev) == 122, "the size in the assembler line above");

#define SysBase d->sys
extern const char k_name[], k_id[];

static void newlist(struct List *l) { l->lh_Head = (APTR)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (APTR)l; }
/* cia.resource, called by hand */
static struct Interrupt *addicr(struct Dev *d, int bit, struct Interrupt *irq)
{
    register ULONG d0 REG(d0) = bit; register APTR a1 REG(a1) = irq; register APTR a6 REG(a6) = d->res;
    __asm volatile("jsr a6@(-6:W)" : "+r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory");
    return (struct Interrupt *)d0;
}

static int onpad(UBYTE c)               /* the keys of the numeric pad */
{
    static const UBYTE pad[16] = { 0, 0x80, 0, 0xe0, 0, 0xe0, 0, 0xf0, 0x08, 0x04, 0, 0x7c, 0, 0, 0, 0 };
    c &= 0x7f; return pad[c >> 3] >> (c & 7) & 1;
}
/* fills io from its opener's queue; 0 if there is nothing */
static int fill(struct IOStdReq *io)
{
    struct Opener *o = (APTR)io->io_Unit; struct InputEvent *e = io->io_Data; ULONG room = io->io_Length; UWORD c, *w; int i;
    if (o->in == o->out) return 0;
    io->io_Actual = 0;
    while (room >= sizeof(*e) && o->in != o->out) {
        for (w = (UWORD *)e, i = 0; i < sizeof(*e) / 2; i++) w[i] = 0;
        c = o->q[o->out & (QUEUE - 1)]; e->ie_Class = IECLASS_RAWKEY; e->ie_Code = c & 0xff; e->ie_Qualifier = (c & 0x100) | o->sh[o->out & (QUEUE - 1)];
        o->out++; io->io_Actual += sizeof(*e); room -= sizeof(*e);
        if (room >= sizeof(*e) && o->in != o->out) e->ie_NextEvent = e + 1;
        e++;
    }
    return 1;
}
static void key(struct Dev *d, UBYTE c)
{
    UBYTE bit = 1 << (c & 7), *m = &d->matrix[c >> 3 & 15]; struct Opener *o; struct IOStdReq *io, *next; UWORD w = c;
    if ((c & 0x7f) >= RESETWARNING) ; else if (c & 0x80) *m &= ~bit; else *m |= bit;
    if (onpad(c)) w |= IEQUALIFIER_NUMERICPAD;
    for (o = (APTR)d->openers.mlh_Head; o->node.mln_Succ; o = (APTR)o->node.mln_Succ)
        if ((UWORD)(o->in - o->out) < QUEUE) { o->q[o->in & (QUEUE - 1)] = (UWORD)(o->in - o->out) == QUEUE - 1 ? LOST : w; o->sh[o->in & (QUEUE - 1)] = d->matrix[0x60 >> 3]; o->in++; }
    for (io = (APTR)d->reads.mlh_Head; (next = (APTR)io->io_Message.mn_Node.ln_Succ); io = next)
        if (fill(io)) { Remove((APTR)io); ReplyMsg((APTR)io); }
}
static void release(void) { cia->ciacra &= ~CIACRAF_SPMODE; }
static void k_int(register struct Dev *d REG(a1))
{
    UBYTE c = ~cia->ciasdr; int i; struct Interrupt *h, *next;
    cia->ciacra |= CIACRAF_SPMODE;                      /* the data line goes down: the answer begins */
    c = c >> 1 | c << 7;
    if (c == RESETWARNING) {
        /* sent twice. After the second one the keyboard waits for up to 10 seconds, as long as the line is down, and resets the machine then */
        if (d->warned && d->handlers.lh_Head->ln_Succ) {
            d->warned = 0; d->held = 1; d->todo = 0;
            for (h = (APTR)d->handlers.lh_Head; h->is_Node.ln_Succ; h = (APTR)h->is_Node.ln_Succ) d->todo++;
            for (h = (APTR)d->handlers.lh_Head; (next = (APTR)h->is_Node.ln_Succ); h = next) {
                register APTR a1 REG(a1) = h->is_Data; register APTR a5 REG(a5) = (APTR)h->is_Code;
                __asm volatile("jsr (a5)" : "+r"(a1), "+r"(a5) : : "d0", "d1", "a0", "cc", "memory");
            }
            return;
        }
        d->warned = 1;
    } else d->warned = 0;
    key(d, c);          /* F9 to FE as well: the byte before comes again, too many keys at once, self test failed, keys held at the start */
    for (i = 0; i < 64; i++) (void)cia->ciacra;         /* every look at a CIA takes at least one tick of 1.4 microseconds, on any CPU */
    if (!d->held) release();
}

struct Library *k_init(register struct Dev *d REG(d0), register struct ExecBase *sys REG(a6))
{
    d->sys = sys;
    if (!(d->res = OpenResource("ciaa.resource"))) return 0;
    d->lib.lib_Node.ln_Type = NT_DEVICE; d->lib.lib_Node.ln_Name = (char *)k_name; d->lib.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    d->lib.lib_Version = 40; d->lib.lib_Revision = 100; d->lib.lib_IdString = (APTR)k_id;
    newlist((APTR)&d->openers); newlist((APTR)&d->reads); newlist(&d->handlers);
    d->sp.is_Node.ln_Type = NT_INTERRUPT; d->sp.is_Node.ln_Name = (char *)k_name; d->sp.is_Data = d; d->sp.is_Code = (APTR)k_int;
    release();
    if (addicr(d, CIAICRB_SP, &d->sp)) return 0;
    return &d->lib;
}
/* whose request: by the unit, or by the request if the unit is not one of ours. WHDLoad closes with unit -1, and 3.1's device does not look at the unit at all */
static struct Opener *opener(struct Dev *d, struct IOStdReq *io)
{
    struct Opener *o, *by = 0;
    for (o = (APTR)d->openers.mlh_Head; o->node.mln_Succ; o = (APTR)o->node.mln_Succ) { if (o == (APTR)io->io_Unit) return o; if (o->by == io) by = o; }
    return by;
}
LONG k_open(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Opener *o = AllocMem(sizeof(*o), MEMF_PUBLIC | MEMF_CLEAR);
    if (!o) { io->io_Error = IOERR_OPENFAIL; return IOERR_OPENFAIL; }
    o->by = io; Disable(); AddTail((APTR)&d->openers, (APTR)o); Enable();
    d->lib.lib_OpenCnt++; io->io_Device = (APTR)d; io->io_Unit = (APTR)o; io->io_Error = 0;
    return 0;
}
ULONG k_close(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Opener *o;
    Disable(); if ((o = opener(d, io))) Remove((APTR)o); Enable(); if (o) FreeMem(o, sizeof(*o));
    io->io_Unit = 0; io->io_Device = 0; d->lib.lib_OpenCnt--;
    return 0;
}

LONG k_abortio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6));
static LONG onlist(struct List *l, APTR n) { struct Node *x; for (x = l->lh_Head; x->ln_Succ; x = x->ln_Succ) if (x == n) return 1; return 0; }
void k_beginio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Opener *o; UBYTE *to = io->io_Data; ULONG i; BYTE err = 0;
    Disable(); if (!(o = opener(d, io))) o = (APTR)d->openers.mlh_TailPred; Enable(); io->io_Unit = (APTR)o;       /* nobody's: the last one's keys, 3.1 has one queue for all */
    if (o == (APTR)&d->openers) { io->io_Error = IOERR_NOCMD; if (!(io->io_Flags & IOF_QUICK)) ReplyMsg((APTR)io); return; }
    io->io_Message.mn_Node.ln_Type = NT_MESSAGE; io->io_Error = 0;
    switch (io->io_Command) {
    case KBD_READEVENT:
        if (io->io_Length < sizeof(struct InputEvent)) { io->io_Actual = 0; err = IOERR_BADLENGTH; break; }
        Disable();
        if (!fill(io)) { io->io_Flags &= ~IOF_QUICK; AddTail((APTR)&d->reads, (APTR)io); Enable(); return; }
        Enable(); break;
    case KBD_READMATRIX:
        io->io_Actual = io->io_Length < KEYS ? io->io_Length : KEYS;
        for (i = 0; i < io->io_Actual; i++) to[i] = d->matrix[i];
        break;
    case CMD_RESET: case CMD_FLUSH:
        Disable();
        { struct IOStdReq *x, *next; for (x = (APTR)d->reads.mlh_Head; (next = (APTR)x->io_Message.mn_Node.ln_Succ); x = next) if (x->io_Unit == io->io_Unit) k_abortio(x, d); }
        Enable(); if (io->io_Command == CMD_FLUSH) break;           /* and after a reset the queue is empty too */
    case CMD_CLEAR: Disable(); o->out = o->in; Enable(); break;
    case CMD_STOP: case CMD_START: break;
    case KBD_ADDRESETHANDLER: Disable(); Enqueue(&d->handlers, io->io_Data); Enable(); break;
    case KBD_REMRESETHANDLER:
        Disable();
        if (onlist(&d->handlers, io->io_Data)) Remove(io->io_Data);
        if (d->held && !d->handlers.lh_Head->ln_Succ) { d->held = 0; release(); }        /* nobody left to wait for */
        Enable(); break;
    case KBD_RESETHANDLERDONE:
        Disable(); if (d->held && d->todo && !--d->todo) { d->held = 0; release(); } Enable(); break;
    default: err = IOERR_NOCMD;
    }
    io->io_Error = err;
    if (!(io->io_Flags & IOF_QUICK)) ReplyMsg((APTR)io);
}
LONG k_abortio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    LONG r = -1;
    Disable();
    if (onlist((APTR)&d->reads, io)) { Remove((APTR)io); io->io_Error = IOERR_ABORTED; ReplyMsg((APTR)io); r = 0; }
    Enable();
    return r;
}
