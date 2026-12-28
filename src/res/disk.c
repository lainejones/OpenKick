/* SPDX-License-Identifier: MPL-2.0 */
/* disk.resource for OpenKick: who has which drive, and who may use the one disk controller just now.
 * Written from the NDK's resources/disk.h, the autodocs, the hardware manual and tests against the original (docs/resources.md). */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <hardware/cia.h>
#include <hardware/intbits.h>
#include <resources/disk.h>
#define __NOLIBBASE__
#include <proto/exec.h>

#define REG(r) __asm(#r)
#define SysBase (*(struct ExecBase **)4)
#define NOBODY ((struct DiscResourceUnit *)-1)
#define prb (*(volatile UBYTE *)0xbfd100)
#define pra (*(volatile UBYTE *)0xbfe001)
extern const char d_name[], d_id[];
extern void d_block(void), d_sync(void), d_index(void);
ULONG d_readid(register ULONG unit REG(d0), register struct DiscResource *r REG(a6));

static void interrupt(struct Interrupt *i, void (*code)(void), APTR data)
{
    i->is_Node.ln_Name = (char *)d_name; i->is_Data = data; i->is_Code = (APTR)code;
}
struct DiscResource *d_init(register struct DiscResource *r REG(d0))
{
    int i; struct Library *cia = OpenResource("ciab.resource");
    if (!cia) return 0;
    r->dr_Library.lib_Node.ln_Type = NT_RESOURCE; r->dr_Library.lib_Node.ln_Name = (char *)d_name; r->dr_Library.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
    r->dr_Library.lib_Version = 40; r->dr_Library.lib_Revision = 100; r->dr_Library.lib_IdString = (APTR)d_id;
    r->dr_Current = NOBODY; r->dr_SysLib = (struct Library *)SysBase; r->dr_CiaResource = cia;
    r->dr_Waiting.lh_Head = (struct Node *)&r->dr_Waiting.lh_Tail; r->dr_Waiting.lh_TailPred = (struct Node *)&r->dr_Waiting.lh_Head;
    interrupt(&r->dr_DiscBlock, d_block, r); interrupt(&r->dr_DiscSync, d_sync, r); interrupt(&r->dr_Index, d_index, r);
    *(volatile UWORD *)0xdff024 = DSKDMAOFF;
    *(volatile UWORD *)0xdff096 = 0x8010;               /* DMAF_SETCLR | DMAF_DISK: nobody else switches it on */
    *(volatile UWORD *)0xdff09a = INTF_DSKBLK | INTF_DSKSYNC;
    SetIntVector(INTB_DSKBLK, &r->dr_DiscBlock); SetIntVector(INTB_DSKSYNC, &r->dr_DiscSync);
    {
        register ULONG d0 REG(d0) = CIAICRB_FLG; register APTR a1 REG(a1) = &r->dr_Index; register struct Library *a6 REG(a6) = cia;
        __asm volatile("jsr a6@(-6:W)\n	moveq #16,d0\n	jsr a6@(-18:W)" : "+r"(d0), "+r"(a1) : "r"(a6) : "d1", "a0", "cc", "memory");     /* AddICRVector, AbleICR: off */
    }
    for (i = 0; i < 4; i++) d_readid(i, r);
    return r;
}

ULONG d_alloc(register ULONG unit REG(d0), register struct DiscResource *r REG(a6))
{
    UBYTE bit; ULONG ok;
    if (unit > 3) return 0;
    bit = 1 << unit;
    Forbid();
    if ((ok = r->dr_Flags & bit ? 0 : 0xff)) r->dr_Flags |= bit;
    Permit();
    return ok;
}
void d_free(register ULONG unit REG(d0), register struct DiscResource *r REG(a6))
{
    UBYTE bit;
    if (unit > 3) return;
    bit = 1 << unit;
    Disable(); r->dr_Flags &= ~bit; Enable();
}

/* 0: somebody has it, the unit's message comes when it is free. Otherwise who had it before; the unit itself: nobody has touched the registers since */
struct DiscResourceUnit *d_get(register struct DiscResourceUnit *u REG(a1), register struct DiscResource *r REG(a6))
{
    struct DiscResourceUnit *was = 0;
    Disable();
    if (r->dr_Flags & DRF_ACTIVE) AddTail(&r->dr_Waiting, (struct Node *)u);
    else { r->dr_Flags |= DRF_ACTIVE; was = r->dr_Current; r->dr_Current = u; r->dr_CurrTask = SysBase->ThisTask; }
    Enable();
    return was;
}
void d_give(register struct DiscResource *r REG(a6))
{
    struct Message *m;
    /* no drive selected: trackdisk.device leaves that to the resource */
    Disable(); prb = 0xff; r->dr_Flags &= ~DRF_ACTIVE; m = (struct Message *)RemHead(&r->dr_Waiting); Enable();
    if (m) ReplyMsg(m);                                 /* he asks again */
}

ULONG d_getid(register ULONG unit REG(d0), register struct DiscResource *r REG(a6)) { return unit > 3 ? DRT_EMPTY : r->dr_UnitID[unit]; }
/* A drive says what it is on its RDY line while its motor is off: 32 bits, one each time it is selected, 0 when it pulls the line down. The motor's line counts at the moment of selection */
ULONG d_readid(register ULONG unit REG(d0), register struct DiscResource *r REG(a6))
{
    UBYTE sel; ULONG id = 0; int i;
    if (unit > 3) return DRT_EMPTY;
    sel = ~(1 << (CIAB_DSKSEL0 + unit));
    Disable();
    prb = 0xff; prb = (UBYTE)~CIAF_DSKMOTOR; prb = (UBYTE)~CIAF_DSKMOTOR & sel; prb = (UBYTE)~CIAF_DSKMOTOR;       /* on */
    prb = 0xff; prb = sel; prb = 0xff;                                                                              /* and off: starts the count */
    for (i = 0; i < 32; i++) { prb = sel; id = id << 1 | ((pra & CIAF_DSKRDY) != 0); prb = 0xff; }
    Enable();
    if (!unit && id == DRT_EMPTY) id = DRT_AMIGA;       /* the drive inside is not always able to say so */
    return r->dr_UnitID[unit] = id;
}
