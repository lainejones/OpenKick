/* SPDX-License-Identifier: MPL-2.0 */
/* gameport.device for OpenKick. Written from the NDK headers, the autodocs, the hardware manual and tests against the original; docs/input.md.
 *
 * Both ports are looked at once a picture. An event is made when a button changed, the way is long enough or the time is up, whatever the trigger asks for. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <exec/io.h>
#include <devices/gameport.h>
#include <devices/inputevent.h>
#include <hardware/cia.h>
#include <hardware/custom.h>
#include <hardware/intbits.h>
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define cia ((volatile struct CIA *)0xbfe001)
#define hw ((volatile struct Custom *)0xdff000)
#define QUEUE 16                        /* events that wait, one less; a power of 2 */

struct Report { UBYTE code; UBYTE pad; UWORD qual; WORD x, y; UWORD time; };
struct Port {
    struct MinList reads;               /* GPD_READEVENTs that wait */
    struct GamePortTrigger trig;
    BYTE type; UBYTE num;
    UWORD pins;                         /* our bits of potgo.resource */
    UBYTE cx, cy;                       /* the counters, as last seen */
    WORD x, y;                          /* way since the last event; absolute joystick: where it is */
    WORD rx, ry;                        /* absolute joystick: as last reported */
    UWORD time;                         /* pictures since the last event */
    UWORD down;                         /* buttons that are down, as qualifiers */
    UWORD in, out;
    struct Report q[QUEUE];
};
struct Dev {
    struct Library lib;
    UWORD pad;
    struct ExecBase *sys;
    struct Library *pot;                /* potgo.resource */
    struct Interrupt vb;
    struct Port unit[2];
};
__asm("GPDSIZE = 470\n");
_Static_assert(sizeof(struct Dev) == 470, "the size in the assembler line above");

#define SysBase d->sys
extern const char g_name[], g_id[];
extern void g_server(void);

static void newlist(struct List *l) { l->lh_Head = (APTR)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (APTR)l; }
static UWORD allocpins(struct Dev *d, UWORD bits)
{
    register ULONG d0 REG(d0) = bits; register APTR a6 REG(a6) = d->pot;
    __asm volatile("jsr a6@(-6:W)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return d0;
}
static void freepins(struct Dev *d, UWORD bits)
{
    register ULONG d0 REG(d0) = bits; register APTR a6 REG(a6) = d->pot;
    __asm volatile("jsr a6@(-12:W)" : "+r"(d0) : "r"(a6) : "d1", "a0", "a1", "cc", "memory");
}
static void writepins(struct Dev *d, UWORD word, UWORD mask)
{
    register ULONG d0 REG(d0) = word; register ULONG d1 REG(d1) = mask; register APTR a6 REG(a6) = d->pot;
    __asm volatile("jsr a6@(-18:W)" : "+r"(d0), "+r"(d1) : "r"(a6) : "a0", "a1", "cc", "memory");
}

/* fills io from its unit's queue; 0 if there is nothing */
static int fill(struct IOStdReq *io)
{
    struct Port *u = (APTR)io->io_Unit; struct InputEvent *e = io->io_Data; ULONG room = io->io_Length; struct Report *r;
    if (u->in == u->out) return 0;
    io->io_Actual = 0;
    while (room >= sizeof(*e) && u->in != u->out) {
        r = &u->q[u->out++ & (QUEUE - 1)];
        e->ie_Class = IECLASS_RAWMOUSE; e->ie_SubClass = u->num; e->ie_Code = r->code; e->ie_Qualifier = r->qual; e->ie_X = r->x; e->ie_Y = r->y;
        e->ie_TimeStamp.tv_secs = r->time; e->ie_TimeStamp.tv_micro = 0;
        io->io_Actual += sizeof(*e); room -= sizeof(*e);
        e->ie_NextEvent = room >= sizeof(*e) && u->in != u->out ? e + 1 : 0;
        e++;
    }
    return 1;
}
static ULONG far(WORD way, UWORD least) { return least && (UWORD)(way < 0 ? -way : way) >= least; }

static void look(struct Dev *d, struct Port *u)
{
    UWORD joy = u->num ? hw->joy1dat : hw->joy0dat, pins = hw->potinp, now = 0, change; UBYTE code = IECODE_NOBUTTON; WORD dx, dy; int go = 0, rel = u->type != GPCT_ABSJOYSTICK;
    struct Report *r; struct IOStdReq *io; int i;
    static const UWORD button[3] = { IEQUALIFIER_LEFTBUTTON, IEQUALIFIER_RBUTTON, IEQUALIFIER_MIDBUTTON };

    if (u->time != 0xfffe) u->time++;                           /* stays there, after 18 minutes */
    if (u->type == GPCT_MOUSE) {
        dx = (BYTE)(joy - u->cx); dy = (BYTE)((joy >> 8) - u->cy); u->cx = joy; u->cy = joy >> 8;
    } else {            /* right and left are the counters' second bits, down and up these with the first ones exclusive or */
        dx = (joy >> 1 & 1) - (joy >> 9 & 1); joy ^= joy >> 1; dy = (joy & 1) - (joy >> 8 & 1);
    }
    if (rel) { u->x += dx; u->y += dy; } else { u->x = dx; u->y = dy; }
    if ((UWORD)(u->in - u->out) >= QUEUE - 1) return;           /* full: the way adds up, a button's change is seen when there is room again */

    if (!(cia->ciapra & (u->num ? CIAF_GAMEPORT1 : CIAF_GAMEPORT0))) now |= IEQUALIFIER_LEFTBUTTON;
    if (u->num) pins >>= 4;
    if (!(pins & 0x400)) now |= IEQUALIFIER_RBUTTON;
    if (!(pins & 0x100)) now |= IEQUALIFIER_MIDBUTTON;
    for (i = 0; i < 3 && !go; i++)                              /* one event a picture; what nobody asked for does not count */
        if ((change = (now ^ u->down) & button[i])) {
            u->down ^= change;
            if (u->trig.gpt_Keys & (now & change ? GPTF_DOWNKEYS : GPTF_UPKEYS)) { go = 1; code = (IECODE_LBUTTON + i) | (now & change ? 0 : IECODE_UP_PREFIX); }
        }
    if (rel) { dx = u->x; dy = u->y; } else { dx = u->x - u->rx; dy = u->y - u->ry; }
    if (far(dx, u->trig.gpt_XDelta) || far(dy, u->trig.gpt_YDelta) || (u->trig.gpt_Timeout && u->time >= u->trig.gpt_Timeout)) go = 1;
    if (!go) return;

    r = &u->q[u->in++ & (QUEUE - 1)];
    r->code = code; r->qual = u->down | (rel ? IEQUALIFIER_RELATIVEMOUSE : 0); r->x = u->x; r->y = u->y; r->time = u->time;
    u->time = 0; u->rx = u->x; u->ry = u->y;
    if (rel) u->x = u->y = 0;
    if ((io = (APTR)u->reads.mlh_Head)->io_Message.mn_Node.ln_Succ) { fill(io); Remove((APTR)io); ReplyMsg((APTR)io); }
}
void g_vblank(register struct Dev *d REG(a1))
{
    if (d->unit[0].type > 0) look(d, &d->unit[0]);
    if (d->unit[1].type > 0) look(d, &d->unit[1]);
}
static void settype(struct Dev *d, struct Port *u, BYTE t)
{
    UWORD pins = u->num ? 0xf000 : 0x0f00, joy;
    if (t < GPCT_ALLOCATED || t > GPCT_ABSJOYSTICK) return;     /* as 3.1's: no error */
    if (t > 0 && !u->pins) { u->pins = allocpins(d, pins); writepins(d, 0xffff, u->pins); }     /* outputs, high: the right and the middle button pull them down */
    if (t <= 0 && u->pins) { freepins(d, u->pins); u->pins = 0; }
    Disable();
    joy = u->num ? hw->joy1dat : hw->joy0dat;
    u->type = t; u->cx = joy; u->cy = joy >> 8; u->x = u->y = u->rx = u->ry = 0; u->time = 0xffff; u->down = 0;       /* the first picture is number 0, as with 3.1's */
    Enable();
}

struct Library *g_init(register struct Dev *d REG(d0), register struct ExecBase *sys REG(a6))
{
    int i;
    d->sys = sys;
    if (!(d->pot = OpenResource("potgo.resource"))) return 0;
    d->lib.lib_Node.ln_Type = NT_DEVICE; d->lib.lib_Node.ln_Name = (char *)g_name; d->lib.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    d->lib.lib_Version = 40; d->lib.lib_Revision = 100; d->lib.lib_IdString = (APTR)g_id;
    for (i = 0; i < 2; i++) { newlist((APTR)&d->unit[i].reads); d->unit[i].num = i; }
    d->vb.is_Node.ln_Type = NT_INTERRUPT; d->vb.is_Node.ln_Name = (char *)g_name; d->vb.is_Data = d; d->vb.is_Code = g_server;
    AddIntServer(INTB_VERTB, &d->vb);
    return &d->lib;
}
LONG g_open(register struct IOStdReq *io REG(a1), register ULONG unit REG(d0), register struct Dev *d REG(a6))
{
    if (unit > 1) { io->io_Error = IOERR_OPENFAIL; return IOERR_OPENFAIL; }
    d->lib.lib_OpenCnt++; io->io_Device = (APTR)d; io->io_Unit = (APTR)(unit ? &d->unit[1] : &d->unit[0]); io->io_Error = 0;
    return 0;
}
ULONG g_close(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6)) { io->io_Unit = 0; io->io_Device = 0; d->lib.lib_OpenCnt--; return 0; }

LONG g_abortio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    LONG r = -1; struct Node *x;
    Disable();
    for (x = (APTR)((struct Port *)io->io_Unit)->reads.mlh_Head; x->ln_Succ; x = x->ln_Succ)
        if (x == (APTR)io) { Remove(x); io->io_Error = IOERR_ABORTED; ReplyMsg((APTR)io); r = 0; break; }
    Enable();
    return r;
}
void g_beginio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Port *u = (APTR)io->io_Unit; struct Node *x; BYTE err = 0;
    io->io_Message.mn_Node.ln_Type = NT_MESSAGE; io->io_Error = 0;
    switch (io->io_Command) {
    case GPD_READEVENT:
        if (io->io_Length < sizeof(struct InputEvent)) goto shortone;
        Disable();
        if (u->reads.mlh_Head->mln_Succ || !fill(io)) { io->io_Flags &= ~IOF_QUICK; AddTail((APTR)&u->reads, (APTR)io); Enable(); return; }
        Enable(); break;
    case GPD_ASKCTYPE: if (!io->io_Length) goto shortone; *(BYTE *)io->io_Data = u->type; io->io_Actual = 1; break;
    case GPD_SETCTYPE: if (!io->io_Length) goto shortone; settype(d, u, *(BYTE *)io->io_Data); io->io_Actual = 1; break;
    case GPD_ASKTRIGGER: if (io->io_Length < sizeof(u->trig)) goto shortone; *(struct GamePortTrigger *)io->io_Data = u->trig; io->io_Actual = sizeof(u->trig); break;
    case GPD_SETTRIGGER: if (io->io_Length < sizeof(u->trig)) goto shortone; Disable(); u->trig = *(struct GamePortTrigger *)io->io_Data; Enable(); io->io_Actual = sizeof(u->trig); break;
    case CMD_RESET: case CMD_FLUSH:
        Disable(); while ((x = (APTR)u->reads.mlh_Head)->ln_Succ) g_abortio((APTR)x, d); Enable();
        if (io->io_Command == CMD_FLUSH) break;
    case CMD_CLEAR: Disable(); u->out = u->in; Enable(); break;
    case CMD_STOP: case CMD_START: break;
    shortone: err = IOERR_BADLENGTH; break;
    default: err = IOERR_NOCMD;
    }
    io->io_Error = err;
    if (!(io->io_Flags & IOF_QUICK)) ReplyMsg((APTR)io);
}
