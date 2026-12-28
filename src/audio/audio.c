/* SPDX-License-Identifier: MPL-2.0 */
/* audio.device for OpenKick. Written from the NDK headers, the autodocs, the hardware manual and tests against the original; docs/audio.md says what it does
 * where the documents are silent, and where it is better than 3.1's on purpose.
 *
 * Every channel has a queue of CMD_WRITEs. Paula reads address and length of a wave when a cycle begins and gives an interrupt then: the interrupt at the start
 * of the last cycle of a write puts the next one's address in, so that it follows without a gap. All state is changed with interrupts off (Disable), as commands
 * may come from interrupt code. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <devices/audio.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define hw ((volatile struct Custom *)0xdff000)

struct Chan {
    struct Interrupt irq;               /* is_Data: this Chan */
    struct Dev *dev;
    struct MinList writes;              /* waiting CMD_WRITEs */
    struct MinList cycles;              /* waiting ADCMD_WAITCYCLEs */
    struct IOAudio *cur;                /* the CMD_WRITE that plays (or stands still: CMD_STOP) */
    UWORD left;                         /* cycles still to play, with the present one; 0: for ever */
    UWORD per, vol, nextper, nextvol;
    WORD key;
    UWORD idle;                         /* the line of the picture where DMA went off, for start() */
    UWORD wait;                         /* lines Paula needs from there */
    BYTE pri;
    UBYTE nr, owned, locked, stopped;
    UBYTE playing;                      /* the first interrupt came: a cycle is under way */
    UBYTE loaded;                       /* the next write's address is in the registers */
    UBYTE sync;                         /* nextper and nextvol at the end of this cycle */
    UBYTE tell, pad;                    /* ioa_WriteMsg not sent yet */
};
struct Dev {
    struct Library lib;
    UWORD pad;
    struct ExecBase *sys;
    struct MinList locks;               /* ADCMD_LOCKs */
    struct MinList allocs;              /* ADCMD_ALLOCATEs that wait, for better times or for locked channels to be freed */
    WORD lastkey;
    UWORD go;                           /* channels whose DMA has to go on */
    struct Chan ch[4];
};
__asm(".globl DEVSIZE\n");
const char size_check[sizeof(struct Dev) == 388 ? 1 : -1] __attribute__((unused, section(".text")));
__asm("DEVSIZE = 388\n");

#define SysBase d->sys
extern const char a_name[], a_id[];

static void newlist(struct MinList *l) { l->mlh_Head = (APTR)&l->mlh_Tail; l->mlh_Tail = 0; l->mlh_TailPred = (APTR)l; }
static struct IOAudio *first(struct MinList *l) { return l->mlh_Head->mln_Succ ? (struct IOAudio *)l->mlh_Head : 0; }
static struct IOAudio *next(struct IOAudio *io) { struct MinNode *n = ((struct MinNode *)io)->mln_Succ; return n->mln_Succ ? (struct IOAudio *)n : 0; }
#define UNIT(io) (*(ULONG *)&(io)->ioa_Request.io_Unit)
#define ERR(io) ((io)->ioa_Request.io_Error)
#define FLAGS(io) ((io)->ioa_Request.io_Flags)
#define NODE(io) ((struct Node *)(io))

static void done(struct Dev *d, struct IOAudio *io, BYTE err) { ERR(io) = err; ReplyMsg((struct Message *)io); }

/* ---- Paula */

static void setwave(struct Chan *c, struct IOAudio *io)
{
    volatile struct AudChannel *a = &hw->aud[c->nr];
    a->ac_ptr = (UWORD *)io->ioa_Data; a->ac_len = io->ioa_Length >> 1;
}
static void setpervol(struct Chan *c) { volatile struct AudChannel *a = &hw->aud[c->nr]; a->ac_per = c->per; a->ac_vol = c->vol; }
static UWORD line(void) { return hw->vhposr >> 8; }

static void silence(struct Chan *c)
{
    UWORD bit = 1 << c->nr;
    if (c->dev->go & bit) { c->dev->go &= ~bit; return; }
    hw->intena = INTF_AUD0 << c->nr; hw->dmacon = bit;
    /* Paula ends the word she is at, and rests only if the interrupt bit is set then; a short period for what is left of it */
    hw->intreq = INTF_SETCLR | INTF_AUD0 << c->nr;
    c->idle = line(); c->wait = c->per / 113 + 3; if (c->wait > 40 || !c->per) c->wait = 40;       /* a word is two samples */
}
/* switches DMA on for all channels collected in go at the same moment. A channel must have come to rest before, or it goes on with the old wave */
static void start(struct Dev *d)
{
    UWORD go = d->go, i, n, now, last; struct Chan *c;
    if (!go) return;
    d->go = 0;
    for (i = 0, c = d->ch; i < 4; i++, c++) if (go & 1 << i) {
        if (c->wait) {
            UWORD tries = 20000;
            now = last = line(); n = (now - c->idle) & 255;
            while (n < c->wait && --tries) { now = line(); if (now != last) { last = now; n++; } }
            c->wait = 0;
        }
        if (FLAGS(c->cur) & ADIOF_PERVOL) setpervol(c);         /* otherwise what is there, from before or from the program's own hands */
        setwave(c, c->cur);
    }
    hw->intreq = go << INTB_AUD0; hw->intena = INTF_SETCLR | go << INTB_AUD0; hw->dmacon = DMAF_SETCLR | DMAF_MASTER | go;
}

/* ---- the queue of a channel */

/* the present cycle is the last one: let Paula find the next wave at its end */
static void preload(struct Chan *c)
{
    struct IOAudio *io = first(&c->writes);
    c->loaded = 0;
    if (!c->playing || c->left != 1 || !io || c->stopped) return;
    setwave(c, io);
    if (!(hw->intreqr & INTF_AUD0 << c->nr)) c->loaded = 1;     /* otherwise the cycle ended meanwhile, and nobody knows what she read */
}
static void pervol(struct Chan *c, struct IOAudio *io) { c->per = io->ioa_Period; c->vol = io->ioa_Volume; c->sync = 0; }
static void tell(struct Dev *d, struct Chan *c) { if (c->tell) { c->tell = 0; ReplyMsg(&c->cur->ioa_WriteMsg); } }
/* takes the next write from the queue; running: Paula has begun with it already */
static void begin(struct Dev *d, struct Chan *c, int running)
{
    struct IOAudio *io = first(&c->writes);
    if (c->cur || !io || c->stopped) return;
    Remove(NODE(io));
    c->cur = io; c->left = io->ioa_Cycles; c->playing = running; c->loaded = 0;
    c->tell = !!(FLAGS(io) & ADIOF_WRITEMESSAGE);
    if (FLAGS(io) & ADIOF_PERVOL) pervol(c, io);
    if (running) { if (FLAGS(io) & ADIOF_PERVOL) setpervol(c); preload(c); tell(d, c); }
    else d->go |= 1 << c->nr;           /* the message goes when Paula has begun: a_irq */
}
static void cycle(struct Dev *d, struct Chan *c)
{
    struct IOAudio *io;
    while ((io = first(&c->cycles))) { Remove(NODE(io)); done(d, io, 0); }
}
/* the present write is over, at once */
static void drop(struct Dev *d, struct Chan *c)
{
    struct IOAudio *io = c->cur;
    if (!io) return;
    if (!c->stopped) silence(c);
    tell(d, c);
    if (c->sync) { c->per = c->nextper; c->vol = c->nextvol; c->sync = 0; setpervol(c); }
    c->cur = 0; c->playing = c->loaded = 0;
    cycle(d, c); done(d, io, 0);
}
static void flush(struct Dev *d, struct Chan *c)
{
    struct IOAudio *io;
    while ((io = first(&c->writes))) { Remove(NODE(io)); done(d, io, IOERR_ABORTED); }
    drop(d, c);
}
static void a_irq(register struct Chan *c REG(a1))
{
    struct Dev *d = c->dev; struct IOAudio *io = c->cur;
    hw->intreq = INTF_AUD0 << c->nr;
    if (!io || c->stopped) { hw->intena = INTF_AUD0 << c->nr; return; }
    if (!c->playing) { c->playing = 1; preload(c); tell(d, c); return; }
    if (c->sync) { c->per = c->nextper; c->vol = c->nextvol; c->sync = 0; setpervol(c); }
    if (c->left && !--c->left) {
        int loaded = c->loaded;
        c->cur = 0; c->playing = c->loaded = 0;
        if (!loaded) silence(c);
        begin(d, c, loaded); start(d);
        done(d, io, 0); cycle(d, c);
    } else { cycle(d, c); if (c->left == 1) preload(c); }
}

/* ---- who owns what */

static void reset(struct Dev *d, struct Chan *c)
{
    UWORD bits = 0x11 << c->nr;
    c->irq.is_Node.ln_Type = NT_INTERRUPT; c->irq.is_Node.ln_Name = (char *)a_name; c->irq.is_Data = c; c->irq.is_Code = (APTR)a_irq;
    if (!c->cur) silence(c);
    flush(d, c);
    c->stopped = c->sync = 0;
    hw->adkcon = bits;
    SetIntVector(INTB_AUD0 + c->nr, &c->irq);
}
/* the lock requests of channels in mask: over with err; or, with err 0, only as far as these channels go */
static void unlock(struct Dev *d, ULONG mask, BYTE err)
{
    struct IOAudio *io, *n;
    for (io = first(&d->locks); io; io = n) {
        n = next(io);
        if (!(UNIT(io) & mask)) continue;
        if (!err) UNIT(io) &= ~mask;
        if (err || !UNIT(io)) { Remove(NODE(io)); done(d, io, err); }
    }
}
/* tries to get channels for io: 1 done, 0 not possible now, -1 they are locked: the lock requests came back, the owners have to free the channels */
static int allocate(struct Dev *d, struct IOAudio *io)
{
    UWORD i, k, best = 0, locked = 0; int bestpri = 999; const UBYTE *map = io->ioa_Data;
    WORD mypri = NODE(io)->ln_Pri;
    for (k = 0; k < io->ioa_Length; k++) {
        int pri = -999;
        for (i = 0; i < 4; i++) if (map[k] & 1 << i && d->ch[i].owned && d->ch[i].pri > pri) pri = d->ch[i].pri;
        if (pri < bestpri) { bestpri = pri; best = map[k] & 15; }
    }
    if (io->ioa_Length && bestpri >= mypri) return 0;
    for (i = 0; i < 4; i++) if (best & 1 << i && d->ch[i].locked) locked |= 1 << i;
    if (locked) { unlock(d, locked, ADIOERR_CHANNELSTOLEN); return -1; }
    if (!io->ioa_AllocKey) {
        do { if (!++d->lastkey) d->lastkey++; for (i = 0; i < 4 && !(d->ch[i].owned && d->ch[i].key == d->lastkey); i++) ; } while (i < 4);
        io->ioa_AllocKey = d->lastkey;
    }
    for (i = 0; i < 4; i++) if (best & 1 << i) { struct Chan *c = &d->ch[i]; reset(d, c); c->owned = 1; c->key = io->ioa_AllocKey; c->pri = mypri; }
    if (io->ioa_Length) UNIT(io) = best;        /* none wanted: stays as it was */
    return 1;
}
/* channels were freed, or are worth less: who has waited for them? */
static void recheck(struct Dev *d)
{
    struct IOAudio *io, *n;
    for (io = first(&d->allocs); io; io = n) {
        int r = allocate(d, io);
        n = next(io);
        if (r > 0) { Remove(NODE(io)); done(d, io, 0); }
        else if (FLAGS(io) & ADIOF_NOWAIT) { Remove(NODE(io)); UNIT(io) = 0; done(d, io, ADIOERR_ALLOCFAILED); }
    }
}
/* the channels of the request that belong to its key; the others: error */
static ULONG mine(struct Dev *d, struct IOAudio *io)
{
    ULONG u = UNIT(io) & 15, i;
    for (i = 0; i < 4; i++) if (u & 1 << i && !(d->ch[i].owned && d->ch[i].key == io->ioa_AllocKey)) { u &= ~(1 << i); ERR(io) = ADIOERR_NOALLOCATION; }
    return UNIT(io) = u;
}
static void freechans(struct Dev *d, struct IOAudio *io)
{
    ULONG u = mine(d, io), i;
    for (i = 0; i < 4; i++) if (u & 1 << i) { struct Chan *c = &d->ch[i]; reset(d, c); c->owned = c->locked = 0; c->key = 0; }
    if (u) unlock(d, u, 0);
    UNIT(io) = 0;                       /* as in 3.1; the document says: the channels that were freed */
}

/* ---- the device */

struct Library *a_init(register struct Dev *d REG(d0), register struct ExecBase *sys REG(a6))
{
    int i;
    d->sys = sys;
    d->lib.lib_Node.ln_Type = NT_DEVICE; d->lib.lib_Node.ln_Name = (char *)a_name; d->lib.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    d->lib.lib_Version = 40; d->lib.lib_Revision = 100; d->lib.lib_IdString = (APTR)a_id;
    newlist(&d->locks); newlist(&d->allocs);
    for (i = 0; i < 4; i++) { struct Chan *c = &d->ch[i]; c->dev = d; c->nr = i; newlist(&c->writes); newlist(&c->cycles); }
    return &d->lib;
}

void a_open(register ULONG unit REG(d0), register struct IOAudio *io REG(a1), register ULONG flags REG(d1), register struct Dev *d REG(a6))
{
    int r = 1;
    ERR(io) = 0; UNIT(io) = 0; io->ioa_Request.io_Device = (struct Device *)d;
    d->lib.lib_OpenCnt++; d->lib.lib_Flags &= ~LIBF_DELEXP;
    Disable();
    if ((r = allocate(d, io)) < 0) r = 0;                  /* nobody can wait here; the lock's owner knows now that somebody wants the channels */
    start(d);
    Enable();
    if (!r) { ERR(io) = ADIOERR_ALLOCFAILED; io->ioa_Request.io_Device = (APTR)-1; d->lib.lib_OpenCnt--; }
}
ULONG a_close(register struct IOAudio *io REG(a1), register struct Dev *d REG(a6))
{
    Disable();
    freechans(d, io); recheck(d); start(d);
    Enable();
    io->ioa_Request.io_Device = (APTR)-1;
    d->lib.lib_OpenCnt--;
    return 0;
}

void a_beginio(register struct IOAudio *io REG(a1), register struct Dev *d REG(a6))
{
    UWORD cmd = io->ioa_Request.io_Command, i; ULONG u; struct Chan *c;
    ERR(io) = 0; NODE(io)->ln_Type = NT_MESSAGE;
    Disable();
    if (cmd == ADCMD_ALLOCATE) {
        int r = allocate(d, io);
        if (r == 1) goto reply;
        if (!r && FLAGS(io) & ADIOF_NOWAIT) { UNIT(io) = 0; ERR(io) = ADIOERR_ALLOCFAILED; goto reply; }
        FLAGS(io) &= ~IOF_QUICK;
        Enqueue((struct List *)&d->allocs, NODE(io));
        goto out;
    }
    if (!cmd || cmd > ADCMD_WAITCYCLE) { ERR(io) = IOERR_NOCMD; goto reply; }
    if (cmd == CMD_WRITE || cmd == CMD_READ || cmd == ADCMD_WAITCYCLE) {            /* one channel: the lowest */
        u = UNIT(io) & 15; UNIT(io) = u & -u;
        if (cmd == CMD_READ) io->ioa_Data = 0;
        if (!mine(d, io)) goto reply;   /* no channel at all is no error, as in 3.1 */
        for (c = d->ch; !(UNIT(io) & 1 << c->nr); c++) ;
        if (cmd == CMD_READ) { io->ioa_Data = (UBYTE *)c->cur; goto reply; }
        if (cmd == ADCMD_WAITCYCLE && !c->cur) goto reply;
        FLAGS(io) &= ~IOF_QUICK;
        if (cmd == ADCMD_WAITCYCLE) AddTail((struct List *)&c->cycles, NODE(io));
        else {
            AddTail((struct List *)&c->writes, NODE(io));
            if (!c->cur) begin(d, c, 0); else if (!c->loaded) preload(c);
        }
        goto out;
    }
    if (cmd == ADCMD_FREE) { freechans(d, io); recheck(d); goto reply; }
    u = mine(d, io);
    if (cmd == ADCMD_LOCK) {
        if (ERR(io)) UNIT(io) = 0;
        if (!UNIT(io)) goto reply;
        FLAGS(io) &= ~IOF_QUICK;
        for (i = 0; i < 4; i++) if (u & 1 << i) d->ch[i].locked = 1;
        AddTail((struct List *)&d->locks, NODE(io));
        goto out;
    }
    for (i = 0, c = d->ch; i < 4; i++, c++) if (u & 1 << i) switch (cmd) {
    case CMD_RESET: reset(d, c); break;
    case CMD_FLUSH: flush(d, c); break;
    case CMD_STOP:
        if (!c->stopped) { if (c->cur) silence(c); c->stopped = 1; }
        break;
    case CMD_START:
        if (!c->stopped) break;
        c->stopped = 0;
        if (c->cur) {                   /* the cycle that was stopped is lost */
            if (c->playing && c->left && !--c->left) { struct IOAudio *old = c->cur; c->cur = 0; cycle(d, c); done(d, old, 0); }
            else { c->playing = c->loaded = 0; d->go |= 1 << i; }
        }
        begin(d, c, 0);
        break;
    case ADCMD_SETPREC: c->pri = NODE(io)->ln_Pri; break;
    case ADCMD_FINISH:
        if (!c->cur) {
            struct IOAudio *w = first(&c->writes);              /* a stopped channel: its first one */
            if (w) { Remove(NODE(w)); done(d, w, IOERR_ABORTED); }
            break;
        }
        if (FLAGS(io) & ADIOF_SYNCCYCLE) { c->left = 1; preload(c); }
        else { drop(d, c); begin(d, c, 0); }
        break;
    case ADCMD_PERVOL:
        if (FLAGS(io) & ADIOF_SYNCCYCLE && c->cur && !c->stopped) { c->nextper = io->ioa_Period; c->nextvol = io->ioa_Volume; c->sync = 1; }
        else { pervol(c, io); setpervol(c); }
        break;
    }
    if (cmd == ADCMD_SETPREC) recheck(d);
reply:
    start(d);
    Enable();
    if (!(FLAGS(io) & IOF_QUICK)) ReplyMsg((struct Message *)io);
    return;
out:
    start(d);
    Enable();
}

LONG a_abortio(register struct IOAudio *io REG(a1), register struct Dev *d REG(a6))
{
    struct IOAudio *n; struct Chan *c; int i;
    Disable();
    /* looked for by its address: a request that is over already, or something else, does no harm */
    for (i = 0, c = d->ch; i < 4; i++, c++) {
        if (c->cur == io) { drop(d, c); begin(d, c, 0); goto out; }
        for (n = first(&c->writes); n; n = next(n)) if (n == io) goto gone;
        for (n = first(&c->cycles); n; n = next(n)) if (n == io) goto gone;
    }
    for (n = first(&d->locks); n; n = next(n)) if (n == io) goto gone;
    for (n = first(&d->allocs); n; n = next(n)) if (n == io) {
        UNIT(io) = 0;
        goto gone;
    }
    goto out;
gone:
    Remove(NODE(io)); done(d, io, IOERR_ABORTED);
    for (i = 0, c = d->ch; i < 4; i++, c++) if (c->loaded) preload(c);          /* it may have been the wave in the registers */
out:
    start(d);
    Enable();
    return 0;
}
