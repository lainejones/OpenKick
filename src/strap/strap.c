/* SPDX-License-Identifier: MPL-2.0 */
/* romboot puts the floppy drives on expansion.library's list of boot devices, strap starts the system from the first of the list that can. docs/strap.md says how it was measured beside 3.1 */
#include "screen.h"
#define EB (*(struct ExecBase **)4)
void s_point(APTR code, struct ConfigDev *cd, struct BootNode *n, struct ExpansionBase *ex, struct ExecBase *eb); APTR s_block(APTR block, struct IOStdReq *io, struct ExpansionBase *ex, struct ExecBase *eb); void s_go(APTR at, struct ExecBase *eb); LONG s_is060(void);
#define UNITS 4
struct st { struct pic p; struct MsgPort port; struct IOExtTD io[UNITS], req; LONG seen[UNITS]; UBYTE open[UNITS]; };

/* the 68000 multiplies words only */
static inline ULONG mulu(UWORD a, UWORD b) { ULONG r = a; __asm("mulu.w %1,%0" : "+d"(r) : "d"(b) : "cc"); return r; }
static ULONG mul(ULONG a, ULONG b) { return ((mulu(a >> 16, b) + mulu(a, b >> 16)) << 16) + mulu(a, b); }
static struct Library *expansion(struct pic *p) { return OpenLibrary("expansion.library", 0); }
static struct DeviceNode *makenode(struct Library *ex, ULONG *packet)
{
    register struct DeviceNode *d0 __asm("d0"); register ULONG *a0 __asm("a0") = packet; register struct Library *a6 __asm("a6") = ex; __asm volatile ("jsr -144(a6)" : "=r" (d0), "+r" (a0) : "r" (a6) : "d1", "a1", "cc", "memory"); return d0;
}
static void port(struct pic *p, struct MsgPort *m) { m->mp_Node.ln_Type = NT_MSGPORT; m->mp_Flags = PA_SIGNAL; m->mp_SigBit = SIGB_SINGLE; m->mp_SigTask = FindTask(NULL); m->mp_MsgList.lh_Head = (struct Node *)&m->mp_MsgList.lh_Tail; m->mp_MsgList.lh_Tail = NULL; m->mp_MsgList.lh_TailPred = (struct Node *)&m->mp_MsgList.lh_Head; }
static void clear(APTR a, WORD n) { UBYTE *b = a; while (n--) *b++ = 0; }
static void request(struct MsgPort *m, struct IOExtTD *io) { clear(io, sizeof(*io)); io->iotd_Req.io_Message.mn_Node.ln_Type = NT_REPLYMSG; io->iotd_Req.io_Message.mn_ReplyPort = m; io->iotd_Req.io_Message.mn_Length = sizeof(*io); }
static LONG ask(struct pic *p, struct IOExtTD *io, UWORD cmd, ULONG len) { io->iotd_Req.io_Command = cmd; io->iotd_Req.io_Flags = 0; io->iotd_Req.io_Length = len; io->iotd_Req.io_Actual = 0; return DoIO((struct IORequest *)io); }

struct ConfigDev *s_nextboard(struct Library *ex, struct ConfigDev *cd)
{
    register struct ConfigDev *d0 __asm("d0") = (APTR)-1; register LONG d1 __asm("d1") = -1; register APTR a0 __asm("a0") = cd; register struct Library *a6 __asm("a6") = ex; __asm volatile ("jsr -72(a6)" : "+r" (d0), "+r" (d1), "+r" (a0) : "r" (a6) : "a1", "cc", "memory"); return d0;
}
static void binding(struct Library *ex, struct CurrentBinding *b)
{
    register struct CurrentBinding *a0 __asm("a0") = b; register LONG d0 __asm("d0") = sizeof(*b); register struct Library *a6 __asm("a6") = ex; __asm volatile ("jsr -132(a6)" : "+r" (a0), "+r" (d0) : "r" (a6) : "d1", "a1", "cc", "memory");
}
/* the drivers in the ROMs of boards. expansion.library has copied each ROM's DiagArea to memory and called its DiagPoint; what still says "configure me" gets its first ROMTag started, with the board as the current binding. Only the first, as in 3.1: the CyberStorm Mk3 has a second one for after DOS and puts it on the list itself */
static void drivers(struct pic *p, struct Library *ex)
{
    struct ConfigDev *cd = NULL; struct CurrentBinding cb; struct DiagArea *d; UWORD *w, *end; clear(&cb, sizeof(cb));
    while ((cd = s_nextboard(ex, cd))) {
        if (!(cd->cd_Flags & CDF_CONFIGME) || !(cd->cd_Rom.er_Type & ERTF_DIAGVALID) || !(d = *(struct DiagArea **)&cd->cd_Rom.er_Reserved0c)) continue;
        cb.cb_ConfigDev = cd; binding(ex, &cb); w = (UWORD *)d; end = (UWORD *)((UBYTE *)d + d->da_Size) - 12; for (; w < end; w++) if (*w == RTC_MATCHWORD && ((struct Resident *)w)->rt_MatchTag == (struct Resident *)w) { InitResident((struct Resident *)w, 0); break; }
    }
}

/* DF0 to DF3 as far as they are there: no board, no name in the node, priority 5, -10, -20, -30 */
void s_romboot(void)
{
    struct pic pic, *p = &pic; struct MsgPort m; struct IOExtTD io; struct Library *ex; struct BootNode *b; struct DeviceNode *dn; WORD u, i; ULONG k[4 + 20]; char name[4]; static const BYTE pri[] = { 5, -10, -20, -30 }; p->sys = EB; if (!(ex = expansion(p))) return; port(p, &m); name[0] = 'D'; name[1] = 'F'; name[3] = 0;
    drivers(p, ex);                             /* first: with the same priority the hard disk is in front of the floppy */
    for (u = 0; u < UNITS; u++) {
        request(&m, &io); if (OpenDevice("trackdisk.device", u, (struct IORequest *)&io, 0)) continue; i = 80; if (!ask(p, &io, TD_GETNUMTRACKS, 0) && io.iotd_Req.io_Actual) i = (UWORD)io.iotd_Req.io_Actual >> 1; CloseDevice((struct IORequest *)&io);
        clear(k, sizeof(k)); name[2] = '0' + u; k[0] = (ULONG)name; k[1] = (ULONG)"trackdisk.device"; k[2] = u; k[4 + DE_TABLESIZE] = DE_BOOTBLOCKS; k[4 + DE_SIZEBLOCK] = 128; k[4 + DE_NUMHEADS] = 2; k[4 + DE_SECSPERBLK] = 1; k[4 + DE_BLKSPERTRACK] = 11; k[4 + DE_RESERVEDBLKS] = 2; k[4 + DE_UPPERCYL] = i - 1; k[4 + DE_NUMBUFFERS] = 5; k[4 + DE_BUFMEMTYPE] = MEMF_PUBLIC; k[4 + DE_MAXTRANSFER] = 0x200000; k[4 + DE_MASK] = 0x7ffffffe; k[4 + DE_BOOTPRI] = pri[u]; k[4 + DE_DOSTYPE] = 0x444f5300; k[4 + DE_BOOTBLOCKS] = 2;
        if (!(dn = makenode(ex, k))) break; dn->dn_StackSize = 600; dn->dn_Priority = 10; if (!(b = AllocMem(sizeof(*b), MEMF_PUBLIC | MEMF_CLEAR))) break; b->bn_Node.ln_Type = NT_BOOTNODE; b->bn_Node.ln_Pri = pri[u]; b->bn_DeviceNode = dn; Forbid(); Enqueue(&((struct ExpansionBase *)ex)->MountList, &b->bn_Node); Permit();
    }
    CloseLibrary(ex);
}

static void front(struct pic *p, struct BootNode *b) { Forbid(); if (p->ex->MountList.lh_Head != &b->bn_Node) { Remove(&b->bn_Node); AddHead(&p->ex->MountList, &b->bn_Node); } Permit(); }
static void back(struct pic *p, struct BootNode *b) { Forbid(); Remove(&b->bn_Node); Enqueue(&p->ex->MountList, &b->bn_Node); Permit(); }
static struct FileSysStartupMsg *startup(struct BootNode *b) { struct DeviceNode *dn = b->bn_DeviceNode; return dn && dn->dn_Startup > 0x100 ? BADDR(dn->dn_Startup) : NULL; }
/* "DOS" and a sum with all carries that is ffffffff */
static BOOL good(const ULONG *b, LONG n) { ULONG s = 0, x; if ((*b & 0xffffff00) != 0x444f5300) return FALSE; for (n >>= 2; n--; ) { x = *b++; s += x; if (s < x) s++; } return s == 0xffffffff; }

/* a device with boot blocks. It comes back only if this does not start; TRUE: there was a disk */
static BOOL blocks(struct st *s, struct BootNode *b, struct FileSysStartupMsg *f)
{
    struct pic *p = &s->p; ULONG *e = BADDR(f->fssm_Environ), len; UBYTE *buf; APTR go = NULL; BOOL disk = FALSE; if (!e || e[DE_TABLESIZE] < DE_BOOTBLOCKS || !e[DE_BOOTBLOCKS] || !(len = mul(e[DE_BOOTBLOCKS], e[DE_SIZEBLOCK] << 2)) || len > 65536) return FALSE;
    request(&s->port, &s->req); if (OpenDevice((STRPTR)BADDR(f->fssm_Device) + 1, f->fssm_Unit, (struct IORequest *)&s->req, f->fssm_Flags)) return FALSE;
    if (!ask(p, &s->req, TD_CHANGESTATE, 0) && !s->req.iotd_Req.io_Actual && (buf = AllocMem(len, MEMF_CHIP))) {
        disk = TRUE; s->req.iotd_Req.io_Data = buf; s->req.iotd_Req.io_Offset = mul(mul(e[DE_LOWCYL], mul(e[DE_NUMHEADS], e[DE_BLKSPERTRACK])), e[DE_SIZEBLOCK] << 2);
        if (!ask(p, &s->req, CMD_READ, len) && good((ULONG *)buf, len)) { CacheClearU(); go = s_block(buf, &s->req.iotd_Req, p->ex, p->sys); }
        if (!go || (UBYTE *)go < buf || (UBYTE *)go >= buf + len) FreeMem(buf, len);         /* some start in the block itself */
        if (!go) ask(p, &s->req, TD_MOTOR, 0);
    }
    CloseDevice((struct IORequest *)&s->req); if (!go) return disk; if (p->on) s_close(p); { WORD i; for (i = 0; i < UNITS; i++) if (s->open[i]) CloseDevice((struct IORequest *)&s->io[i]); } front(p, b); { struct ExecBase *eb = p->sys; FreeMem(s, sizeof(*s)); s_go(go, eb); } return TRUE;
}
/* the boot code of a board: called with its node in front, which dos.library takes. If it comes back the node goes to its place again */
static void board(struct st *s, struct BootNode *b)
{
    struct pic *p = &s->p; struct ConfigDev *cd = (struct ConfigDev *)b->bn_Node.ln_Name; struct DiagArea *d = *(struct DiagArea **)&cd->cd_Rom.er_Reserved0c; if (!d || (d->da_Config & DAC_BOOTTIME) != DAC_CONFIGTIME || !d->da_BootPoint) return;
    front(p, b); p->ex->Flags |= EBF_SILENTSTART; s_point((UBYTE *)d + d->da_BootPoint, cd, b, p->ex, p->sys); p->ex->Flags &= ~EBF_SILENTSTART; back(p, b);
}
/* all of the list, the highest priority first. unit: only this floppy drive */
static BOOL all(struct st *s, WORD unit)
{
    struct pic *p = &s->p; struct BootNode *b; struct FileSysStartupMsg *f; WORD n, i; BOOL disk = FALSE;
    for (n = 0; ; n++) { for (i = n, b = (struct BootNode *)p->ex->MountList.lh_Head; b->bn_Node.ln_Succ && i; b = (struct BootNode *)b->bn_Node.ln_Succ) i--; if (!b->bn_Node.ln_Succ) return disk; if (b->bn_Node.ln_Type != NT_BOOTNODE || b->bn_Node.ln_Pri == -128) continue; if (b->bn_Node.ln_Name) { if (unit < 0) board(s, b); } else if ((f = startup(b)) && (unit < 0 || f->fssm_Unit == unit)) disk |= blocks(s, b, f); }
}

static char *memory(char *o, struct pic *p, ULONG type)
{
    struct MemHeader *h; ULONG k = 0; Forbid(); for (h = (struct MemHeader *)p->sys->MemList.lh_Head; h->mh_Node.ln_Succ; h = (struct MemHeader *)h->mh_Node.ln_Succ) if (h->mh_Attributes & type) k += ((ULONG)h->mh_Upper - ((ULONG)h->mh_Lower & 0xffff0000) + 0xffff) >> 16; Permit();
    if (k & 15) { o = s_number(o, k << 6); return s_add(o, " KB"); } o = s_number(o, k >> 4); return s_add(o, " MB");
}
/* what is in the machine: when a drive is missing here, the driver did not find it */
static void machine(struct st *s)
{
    struct pic *p = &s->p; char t[80], *o = t; UWORD a = p->sys->AttnFlags; struct BootNode *b; BOOL hd = FALSE;
    o = s_add(o, a & AFF_68040 ? s_is060() ? "68060" : "68040" : a & AFF_68030 ? "68030" : a & AFF_68020 ? "68020" : a & AFF_68010 ? "68010" : "68000"); if (a & (AFF_68881 | AFF_FPU40)) o = s_add(o, "  FPU"); o = memory(s_add(o, "  "), p, MEMF_CHIP); o = s_add(o, " chip"); if (AvailMem(MEMF_FAST)) { o = memory(s_add(o, "  "), p, MEMF_FAST); s_add(o, " fast"); } s_text(p, 40, 130, QUIET, t, 0);
    o = s_add(t, "Drives:"); for (b = (struct BootNode *)p->ex->MountList.lh_Head; b->bn_Node.ln_Succ; b = (struct BootNode *)b->bn_Node.ln_Succ) { struct DeviceNode *dn = b->bn_DeviceNode; UBYTE *n; WORD i; if (!dn || !dn->dn_Name) continue; n = BADDR(dn->dn_Name); if (b->bn_Node.ln_Name) hd = TRUE; if (*n + 1 > 72 - (o - t)) break; *o++ = ' '; for (i = 1; i <= *n; i++) *o++ = n[i]; *o = 0; } s_text(p, 40, 142, QUIET, t, 0);
    if (!hd) s_text(p, 40, 154, RING3, "No hard disk found", 0); s_text(p, 40, 186, QUIET, "Hold both mouse buttons at the start for the boot menu", 0);
}
static void say(struct pic *p, const char *t, WORD pen) { if (p->on) s_text(p, 432, 130, pen, t, 25); }

void s_strap(void)
{
    struct pic *p; struct { struct ExecBase *sys; } first; struct st *s; WORD i, step = 0, wait = 0; BOOL disk; p = (struct pic *)&first; p->sys = EB; if (!(s = AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR))) return; p = &s->p; p->sys = EB; if (!(p->ex = (struct ExpansionBase *)expansion(p)) || !(p->gfx = (struct GfxBase *)OpenLibrary("graphics.library", 0))) return; port(p, &s->port);
    disk = all(s, -1);
    /* nothing to start from: the picture, and a look at the drives twice a second */
    for (i = 0; i < UNITS; i++) { request(&s->port, &s->io[i]); if (!OpenDevice("trackdisk.device", i, (struct IORequest *)&s->io[i], 0)) { s->open[i] = TRUE; ask(p, &s->io[i], TD_CHANGENUM, 0); s->seen[i] = s->io[i].iotd_Req.io_Actual; } }
    if (s_open(p)) { machine(s); s_disk(p); say(p, disk ? "This disk does not start" : "Insert a disk to start", disk ? RING3 : BRIGHT); }
    for (;;) {
        WaitTOF(); if (p->on && !(++wait & 1)) { s_move(p, step); if (++step > 165) step = 0; } if (wait < 25) continue; wait = 0;
        for (i = 0; i < UNITS; i++) if (s->open[i] && !ask(p, &s->io[i], TD_CHANGENUM, 0) && s->io[i].iotd_Req.io_Actual != s->seen[i]) {
            s->seen[i] = s->io[i].iotd_Req.io_Actual; if (ask(p, &s->io[i], TD_CHANGESTATE, 0) || s->io[i].iotd_Req.io_Actual) { say(p, "Insert a disk to start", BRIGHT); continue; }
            say(p, "Reading the disk", BRIGHT); all(s, i); say(p, "This disk does not start", RING3);
        }
    }
}
