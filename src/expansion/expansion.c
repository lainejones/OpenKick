/* SPDX-License-Identifier: MPL-2.0 */
/* expansion.library for OpenKick: finds the Zorro boards, gives them their addresses, adds their memory, runs their ROMs,
   and keeps the list of devices to boot from. Called from entry.S, arguments on the stack.
   With ZORRO3 (A3000, A4000): the Zorro III config area and the memory on the motherboard and processor card as well.
   With CARDRAM (A1200): the memory of a processor card at $08000000. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/alerts.h>
#include <libraries/configregs.h>
#include <libraries/configvars.h>
#include <libraries/expansion.h>
#include <libraries/expansionbase.h>
#include <dos/dosextens.h>
#include <dos/filehandler.h>
#include <proto/exec.h>

struct Base {                           /* as in 3.1: struct ExpansionBase and what follows it */
    struct Library lib;
    UBYTE flags, pad;                   /* 34 */
    ULONG private02;
    ULONG z3next;                       /* 40: first free address for Zorro III */
    struct CurrentBinding binding;      /* 44 */
    struct List boards;                 /* 60 */
    struct List mounts;                 /* 74: public */
    UBYTE map[256];                     /* 88: 64 KB slots of the first 16 MB, 1 = free */
    struct SignalSemaphore sem;         /* 344: used in entry.S */
};

extern const char k_name[], k_id[], k_memname[], k_dosname[];
extern const ULONG k_keep[];
extern void k_leave(APTR);
extern const ULONG k_bases;
extern const struct ExpansionRom k_roms[4];

/* -DMARKS: how far did the start of an image SoftKick loaded get? One letter each into its log (docs/softkick.md) */
#ifdef MARKS
#define LOG     ((volatile ULONG *)0x17E800)
#define MARK(c) do { if (LOG[0] == 0x4F4B4C47) ((volatile UBYTE *)LOG)[8 + LOG[1]++] = (c); } while (0)
#else
#define MARK(c) do { } while (0)
#endif
ULONG k_calldiag(APTR board, APTR copy, struct ConfigDev *cd, struct Base *b, APTR code);

#define SysBase (*(struct ExecBase *const *)4)
#define ARGS struct Base *b, ULONG a0, ULONG a1, ULONG d0, ULONG d1

#define Z2AREA  ((UBYTE *)0xE80000)
#define Z3AREA  ((UBYTE *)0xFF000000)
#define NONE    0xFFFFFFFF
#define IOFIRST 0xE8                    /* the config area itself; boards go behind it */
#define IOEND   0xF0
#define MEMFIRST 0x20
#define MEMEND  0xA0
#define Z3END   0xFF00

void k_cold(struct ExecBase *old);              /* entry.S */

static void newlist(struct List *l)
{
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_Tail = 0;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
}

/* ---- the configuration registers: one nibble in each word (Zorro II) or in longwords $100 apart (Zorro III area) ---- */

static volatile UBYTE *regat(ULONG board, ULONG n, UWORD *low)
{
    *low = board == (ULONG)Z3AREA ? 0x100 : 2;
    return (volatile UBYTE *)board + 4 * n;
}

static __attribute__((noinline)) UBYTE getreg(ULONG board, ULONG n)
{
    UWORD low;
    volatile UBYTE *p = regat(board, n, &low);
    UBYTE l = p[low] >> 4;

    return (p[0] & 0xF0) | l;
}

ULONG k_readbyte(ARGS)
{
    return getreg(a0, d0);
}

static __attribute__((noinline)) void putreg(ULONG board, ULONG n, UBYTE v)
{
    UWORD low;
    volatile UBYTE *p = regat(board, n, &low);

    p[low] = v << 4;
    p[0] = v;                          /* this one makes the board take its address */
}

void k_writebyte(ARGS)
{
    putreg(a0, d0, d1);
}

/* a Zorro III address: the low byte goes to the register behind */
void k_writeword(ARGS)
{
    volatile UBYTE *p = (volatile UBYTE *)a0 + 4 * d0;

    p[4] = d1;
    *(volatile UWORD *)p = d1;
}

ULONG k_readrom(ARGS)
{
    struct ConfigDev *cd = (struct ConfigDev *)a1;
    union {
        struct ExpansionRom r;
        UBYTE c[16];
    } u;
    UWORD i, again;
    UBYTE v;

    /* some boards need a moment until they are the next in the chain: only what reads the same a dozen times counts */
    for (again = 0; again < 12; again++)
        for (i = 0; i < 16; i++) {
            v = getreg(a0, i);
            if (i)
                v = ~v;
            if (!again)
                u.c[i] = v;
            else if (u.c[i] != v)
                return EE_NOBOARD;
        }
    if (u.r.er_Reserved03 || !u.r.er_Manufacturer || u.r.er_Manufacturer == 0xFFFF)
        return EE_NOBOARD;
    cd->cd_Rom = u.r;
    return EE_OK;
}

/* ---- address space ---- */

static __attribute__((noinline)) ULONG search(struct Base *b, ULONG s, ULONG n)
{
    ULONG i;

    for (; s + n <= IOEND; s += n) {
        for (i = 0; i < n && b->map[s + i]; i++)
            ;
        if (i == n)
            return s;
    }
    return NONE;
}

/* n slots of 64 KB; for more than one slot number x: x = offset modulo n */
ULONG k_allocexp(ARGS)
{
    ULONG n = d0, s, i;

    if (!n || n > 0x8000 || d1 > 0x8000)
        return NONE;
    if (n + d1 >= 256) {                /* Zorro III: size a power of two, aligned to it */
        i = 1;
        while (i < n)
            i <<= 1;
        s = ((b->z3next >> 16) + i - 1) & -i;
        if (s + n > Z3END)
            return NONE;
        b->z3next = (s + n) << 16;
        return s;
    }
    if ((s = search(b, IOFIRST, n)) == NONE) {  /* the offset does not count there, but in the second round it does */
        s = d1;
        while (s < MEMFIRST)
            s += n;
        s = search(b, s, n);
    }
    if (s != NONE)
        for (i = 0; i < n; i++)
            b->map[s + i] = 0;
    return s;
}

void k_freeexp(ARGS)
{
    for (; d1 && d0 < 256; d1--, d0++) {
        if (b->map[d0])
            Alert(AN_BadExpansionFree);
        b->map[d0] = 1;
    }
}

static ULONG slots(UBYTE type)
{
    type &= ERT_MEMMASK;
    return type ? 1 << (type - 1) : 128;
}

ULONG k_allocboard(ARGS)
{
    return k_allocexp(b, 0, 0, slots(d0), MEMFIRST);
}

void k_freeboard(ARGS)
{
    k_freeexp(b, 0, 0, d0, slots(d1));
}

/* ---- the list of boards ---- */

ULONG k_alloccd(ARGS)
{
    return (ULONG)AllocMem(sizeof(struct ConfigDev), MEMF_CHIP | MEMF_CLEAR);
}

void k_freecd(ARGS)
{
    if (a0)
        FreeMem((APTR)a0, sizeof(struct ConfigDev));
}

void k_addcd(ARGS)
{
    Forbid();
    Enqueue(&b->boards, (struct Node *)a0);
    Permit();
}

void k_remcd(ARGS)
{
    Forbid();
    Remove((struct Node *)a0);
    Permit();
}

ULONG k_find(ARGS)
{
    struct ConfigDev *cd = (struct ConfigDev *)(a0 ? ((struct Node *)a0)->ln_Succ : b->boards.lh_Head);

    for (; cd->cd_Node.ln_Succ; cd = (struct ConfigDev *)cd->cd_Node.ln_Succ)
        if ((d0 == NONE || cd->cd_Rom.er_Manufacturer == (UWORD)d0) && (d1 == NONE || cd->cd_Rom.er_Product == (UBYTE)d1))
            return (ULONG)cd;
    return 0;
}

/* ---- configuring ---- */

ULONG k_cfgboard(ARGS)
{
    struct ConfigDev *cd = (struct ConfigDev *)a1;
    UBYTE type = cd->cd_Rom.er_Type, fl = cd->cd_Rom.er_Flags;
    ULONG n, s, size;

    if ((type & ERT_TYPEMASK) == ERT_ZORROII) {
        n = size = slots(type);
        s = k_allocboard(b, 0, 0, type, 0);
        if (s == NONE && n == 1 && (fl & ERFF_NOSHUTUP)) {
            s = IOFIRST;                /* no room and it cannot be told to go: it stays here and works, but is the last one */
            b->flags |= EBF_CLOGGED;
        }
        if (s != NONE)
            putreg(a0, ECOFFSET(ec_BaseAddress), s);
    } else {
        n = 256;
        if (fl & ERFF_EXTENDED)
            n <<= type & ERT_MEMMASK;
        s = n > 0x4000 ? NONE : k_allocexp(b, 0, 0, n, 0);
        type = fl & ERT_Z3_SSMASK;      /* how much of it there really is */
        size = !type ? n : type == 1 ? 0 : type <= 8 ? 1 << (type - 2) : type < 14 ? (type - 6) << 5 : 0;
        if (type >= 14)
            size = n;
        if (s != NONE) {
            /* WinUAE and what comes from it may put a board somewhere else ("UAE" Zorro III mapping). It then writes the address into the ConfigDev
               that a3 points to while the board gets its address, as it does in 3.1, and nothing else tells where the board is */
            register struct ConfigDev *a3 __asm("a3") = cd;

            cd->cd_BoardAddr = (APTR)(s << 16);
            cd->cd_SlotAddr = s;
            __asm volatile ("move.b %0,4(%1)\n\tmove.w %0,(%1)" : : "d" (s), "a" (a0 + 4 * ECOFFSET(ec_Z3_HighBase)), "a" (a3) : "memory");       /* as k_writeword */
            s = cd->cd_SlotAddr;
        }
    }
    cd->cd_SlotSize = n;
    if (s != NONE) {
        cd->cd_SlotAddr = s;
        cd->cd_BoardAddr = (APTR)(s << 16);
        cd->cd_BoardSize = size << 16;
        cd->cd_Flags = CDF_CONFIGME;
        return EE_OK;
    }
    cd->cd_Flags = CDF_SHUTUP | CDF_BADMEMORY;
    if (fl & ERFF_NOSHUTUP) {
        b->flags |= EBF_CLOGGED;
        return EE_LASTBOARD;
    }
    b->flags |= EBF_SHORTMEM;
    putreg(a0, ECOFFSET(ec_Shutup), 0);
    return EE_NOEXPANSION;
}

static void chain(struct Base *b, const UBYTE *area, const UBYTE *area2)
{
    struct ConfigDev *cd;
    const UBYTE *a;
    ULONG err;

    while ((cd = (struct ConfigDev *)k_alloccd(b, 0, 0, 0, 0))) {
        a = area;
        if (k_readrom(b, (ULONG)a, (ULONG)cd, 0, 0) && (!(a = area2) || k_readrom(b, (ULONG)a, (ULONG)cd, 0, 0))) {
            FreeMem(cd, sizeof(*cd));
            return;
        }
        MARK('c');
        err = k_cfgboard(b, (ULONG)a, (ULONG)cd, 0, 0);
        MARK('d');
        k_addcd(b, (ULONG)cd, 0, 0, 0);
        if (err == EE_LASTBOARD)
            return;                     /* it stays where it is, and nothing behind it can be reached */
    }
}

#ifndef ZORRO3
/* boards SoftKick's restart gave their address (entry.S): the one we run from is among them */
static void preset(struct Base *b)
{
    const struct ExpansionRom *r = k_roms;
    struct ConfigDev *cd;
    ULONG left, s, n, i;

    for (left = k_bases; (s = left & 0xFF); left >>= 8, r++) {
        if (!(cd = (struct ConfigDev *)k_alloccd(b, 0, 0, 0, 0)))
            return;
        cd->cd_Rom = *r;
        cd->cd_SlotSize = n = slots(r->er_Type);
        cd->cd_SlotAddr = s;
        cd->cd_BoardAddr = (APTR)(s << 16);
        cd->cd_BoardSize = n << 16;
        cd->cd_Flags = CDF_CONFIGME;
        for (i = 0; i < n; i++)
            b->map[s + i] = 0;
        k_addcd(b, (ULONG)cd, 0, 0, 0);
        MARK('p');
    }
}
#endif

void k_cfgchain(ARGS)
{
    chain(b, (UBYTE *)a0, 0);
}

/* ---- memory ---- */

/* is there RAM at p? What was there stays. */
static int ramat(volatile ULONG *p)
{
    ULONG first = p[0], second = p[1], want = ~first;
    int ok;

    p[0] = want;
    p[1] = first;                       /* other values on the bus */
    __asm volatile("nop" : : : "memory");
    ok = p[0] == want && p[1] == first;
    if (ok) {
        p[1] = second;
        p[0] = first;
    }
    return ok;
}

/* does p show up again at q? What was there stays. */
static __attribute__((noinline)) int mirror(volatile ULONG *p, volatile ULONG *q)
{
    ULONG old = *p, keep = *q;
    int again;

    *q = ~old;
    __asm volatile("nop" : : : "memory");
    again = *p != old;
    *q = keep;
    return again;
}

/* a board that does not say how much memory it has: 512 KB at a time, until nothing is there or the start shows up again */
static ULONG autosize(UBYTE *base, ULONG max)
{
    ULONG n;

    for (n = 0; n < max; n += EZ3_SIZEGRANULARITY)
        if (!ramat((volatile ULONG *)(base + n)) || (n && mirror((volatile ULONG *)base, (volatile ULONG *)(base + n))))
            break;
    return n;
}

static void autosizes(struct Base *b)
{
    struct ConfigDev *cd;

    for (cd = (struct ConfigDev *)b->boards.lh_Head; cd->cd_Node.ln_Succ; cd = (struct ConfigDev *)cd->cd_Node.ln_Succ)
        if ((cd->cd_Rom.er_Type & ERTF_MEMLIST) && !(cd->cd_Flags & CDF_SHUTUP) && !cd->cd_BoardSize)
            cd->cd_BoardSize = autosize(cd->cd_BoardAddr, (ULONG)cd->cd_SlotSize << 16);
}

/* the unused memory board with the lowest address from `from` on */
static struct ConfigDev *nextmem(struct Base *b, ULONG from)
{
    struct ConfigDev *cd, *best = 0;

    for (cd = (struct ConfigDev *)b->boards.lh_Head; cd->cd_Node.ln_Succ; cd = (struct ConfigDev *)cd->cd_Node.ln_Succ)
        if ((cd->cd_Rom.er_Type & ERTF_MEMLIST) && !(cd->cd_Flags & (CDF_SHUTUP | CDF_PROCESSED)) && (ULONG)cd->cd_BoardAddr >= from
            && (!best || cd->cd_BoardAddr < best->cd_BoardAddr))
            best = cd;
    if (best)
        best->cd_Flags |= CDF_PROCESSED;
    return best;
}

/* boards next to each other become one piece */
static void boardmemory(struct Base *b)
{
    struct ConfigDev *cd = nextmem(b, 0);
    ULONG start, end;
    BOOL z2;

    while (cd) {
        start = end = (ULONG)cd->cd_BoardAddr;
        z2 = (cd->cd_Rom.er_Type & ERT_TYPEMASK) == ERT_ZORROII;
        do {
            end += cd->cd_BoardSize;
            cd = nextmem(b, end);
        } while (cd && (ULONG)cd->cd_BoardAddr == end);
        if (k_keep[1] >= start && k_keep[1] < end)
            end = k_keep[1];                /* the rest holds this Kickstart */
        if (end != start)
            AddMemList(end - start, MEMF_PUBLIC | MEMF_FAST | (z2 ? MEMF_24BITDMA : 0), z2 ? 0 : 20, (APTR)start, (STRPTR)k_memname);
    }
}

#if defined ZORRO3 || defined CARDRAM
#define MB      0x100000
#define MIDDLE  0x08000000              /* the motherboard's memory ends here, a processor card's starts here */

static void addram(ULONG from, ULONG end, LONG pri)
{
    if (from != end)
        AddMemList(end - from, MEMF_PUBLIC | MEMF_FAST | MEMF_LOCAL, pri, (APTR)from, (STRPTR)k_memname);
}

static void boardram(void)
{
    ULONG a = MIDDLE;
#ifdef ZORRO3
    while (a > 0x01000000 && ramat((volatile ULONG *)(a - MB)))
        a -= MB;
    addram(a, MIDDLE, 30);
    a = MIDDLE;
#else
    volatile ULONG *zero;

    __asm("" : "=a"(zero) : "0"(0));    /* a 68EC020 has 24 address lines: there this is chip RAM, with ExecBase in it */
    if (mirror(zero, (volatile ULONG *)MIDDLE))
        return;
#endif
    while (a < EZ3_CONFIGAREA && ramat((volatile ULONG *)a) && (a == MIDDLE || !mirror((volatile ULONG *)MIDDLE, (volatile ULONG *)a)))
        a += MB;
    addram(MIDDLE, a, 40);
#ifdef ZORRO3
    *(volatile UBYTE *)0xDE0000 = 0x80; /* Gary: nobody at an address is a bus error from now on */
#endif
}
#endif

/* A software reset with ExecBase in memory that only we make visible (Zorro, processor card): exec could not look at it and made a
   new one, with the old one's address in ChkBase. If the old one is good, do now what exec could not: ColdCapture, and what survives
   a reset (KickTags, the captures, the alert). Before AddMemList, which writes into that memory. */
static void oldexec(void)
{
    struct ExecBase *new = SysBase, *old = (struct ExecBase *)new->ChkBase;
    UWORD *p, sum = 0;

    if (!old || ((ULONG)old & 1) || old->ChkBase != ~(ULONG)old)
        return;
    for (p = &old->SoftVer; p <= &old->ChkSum; p++)
        sum += *p;
    if (sum != 0xFFFF)
        return;
    if (old->ColdCapture)
        k_cold(old);
    new->KickMemPtr = old->KickMemPtr;
    new->KickTagPtr = old->KickTagPtr;
    new->KickCheckSum = old->KickCheckSum;
    new->ColdCapture = old->ColdCapture;
    new->CoolCapture = old->CoolCapture;
    new->WarmCapture = old->WarmCapture;
    new->LastAlert[3] = old->LastAlert[3];
}

/* shown by a GVP A530 (SoftKick): the left mouse button goes back to the machine's own ROM */
static void leftbutton(struct Base *b)
{
    struct ConfigDev *cd;

    if (!k_keep[1] || (*(volatile UBYTE *)0xBFE001 & 0x40))
        return;
    for (cd = (struct ConfigDev *)b->boards.lh_Head; cd->cd_Node.ln_Succ; cd = (struct ConfigDev *)cd->cd_Node.ln_Succ)
        if (cd->cd_Rom.er_Manufacturer == 2017 && cd->cd_Rom.er_Product == 11)
            k_leave(cd->cd_BoardAddr);
}

void k_init(struct Base *b)
{
    struct Library *l = &b->lib;
    UWORD i;

    MARK('x');

    l->lib_Node.ln_Type = NT_LIBRARY;
    l->lib_Node.ln_Name = (char *)k_name;
    l->lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    l->lib_Version = 40;
    l->lib_Revision = 100;
    l->lib_IdString = (APTR)k_id;
    newlist(&b->boards);
    newlist(&b->mounts);
    b->z3next = EZ3_CONFIGAREA;
    for (i = MEMFIRST; i < MEMEND; i++)
        b->map[i] = 1;
    for (i = IOFIRST + 1; i < IOEND; i++)
        b->map[i] = 1;
    AddLibrary(l);
    InitSemaphore(&b->sem);
#ifdef ZORRO3
    chain(b, Z3AREA, Z2AREA);
    autosizes(b);
    oldexec();
    boardram();                         /* after this an address where nobody is means a bus error */
#else
    preset(b);
    chain(b, Z2AREA, Z2AREA);           /* asks once more after an empty answer, as 3.1: a board without CFGIN waits for that (tests/snooptest.py) */
    autosizes(b);
    oldexec();
#ifdef CARDRAM
    boardram();
#endif
#endif
    MARK('l');
    leftbutton(b);
    MARK('m');
    boardmemory(b);
    MARK('n');
}

/* ---- ROMs on boards ---- */

static void romcopy(const volatile UBYTE *from, UBYTE *to, UWORD n, UBYTE conf)
{
    switch (conf & DAC_BUSWIDTH) {
    case DAC_NIBBLEWIDE:
        for (; n--; from += 4)
            *to++ = (from[0] & 0xF0) | (from[2] >> 4);
        break;
    case DAC_BYTEWIDE:
        for (; n--; from += 2)
            *to++ = *from;
        break;
    case DAC_WORDWIDE:
        CopyMem((APTR)from, to, n);
    }
}

void k_diag(struct Base *b)
{
    struct ConfigDev *cd;
    struct DiagArea da, *copy;
    UBYTE *rom, conf;

    for (cd = (struct ConfigDev *)b->boards.lh_Head; cd->cd_Node.ln_Succ; cd = (struct ConfigDev *)cd->cd_Node.ln_Succ) {
        if (!(cd->cd_Rom.er_Type & ERTF_DIAGVALID) || !cd->cd_Rom.er_InitDiagVec || (cd->cd_Flags & CDF_SHUTUP))
            continue;
        rom = (UBYTE *)cd->cd_BoardAddr + cd->cd_Rom.er_InitDiagVec;
        conf = (rom[0] & 0xF0) | (rom[2] >> 4);         /* the width is in the first nibble whatever it is */
        if ((conf & DAC_BOOTTIME) != DAC_CONFIGTIME || (conf & DAC_BUSWIDTH) == DAC_BUSWIDTH)
            continue;
        romcopy(rom, (UBYTE *)&da, sizeof(da), conf);
        if (!da.da_BootPoint || !da.da_Size || !(copy = AllocMem(da.da_Size, MEMF_PUBLIC)))
            continue;
        romcopy(rom, (UBYTE *)copy, da.da_Size, conf);
        CacheClearU();
        *(struct DiagArea **)&cd->cd_Rom.er_Reserved0c = copy;
        if (da.da_DiagPoint && !k_calldiag(cd->cd_BoardAddr, copy, cd, b, (UBYTE *)copy + da.da_DiagPoint)) {
            *(struct DiagArea **)&cd->cd_Rom.er_Reserved0c = 0;
            FreeMem(copy, da.da_Size);
        }
    }
}

/* ---- drivers from disk (BindDrivers) ---- */

static void copyup(const UBYTE *from, UBYTE *to, ULONG n)
{
    while (n--)
        *to++ = *from++;
}

ULONG k_setbind(ARGS)
{
    UBYTE *p = (UBYTE *)&b->binding;
    UWORD i;

    if (d0 > sizeof(b->binding))
        d0 = sizeof(b->binding);
    for (i = 0; i < sizeof(b->binding); i++)
        p[i] = i < d0 ? ((UBYTE *)a0)[i] : 0;
    return d0;
}

ULONG k_getbind(ARGS)
{
    copyup((UBYTE *)&b->binding, (UBYTE *)a0, d0 > sizeof(b->binding) ? sizeof(b->binding) : d0);
    return sizeof(b->binding);
}

/* ---- devices to boot from ---- */

static ULONG length(const char *s)
{
    ULONG n = 0;

    if (s)
        while (n < 254 && s[n])
            n++;
    return n;
}

/* zero: 1 = the length counts the 0 at the end, as everyone expects it of a device's name */
static BPTR bstr(UBYTE **mem, const char *s, ULONG n, ULONG zero)
{
    UBYTE *p = *mem;

    p[0] = n + zero;
    copyup((const UBYTE *)s, p + 1, n);         /* the memory is cleared: a 0 follows */
    *mem = p + ((n + 2 + 3) & ~3);
    return MKBADDR(p);
}

/* packet: DOS name, device name, unit, flags, then the DosEnvec */
ULONG k_makedos(ARGS)
{
    ULONG *p = (ULONG *)a0, env = 4 * (p[4] + 1), n1 = length((char *)p[0]), n2 = length((char *)p[1]);
    struct {
        struct DeviceNode dn;
        struct FileSysStartupMsg fs;
        ULONG env[0];
    } *m;
    UBYTE *s;

    if (!(m = AllocMem(sizeof(*m) + env + ((n1 + 5) & ~3) + ((n2 + 5) & ~3), MEMF_PUBLIC | MEMF_CLEAR)))
        return 0;
    m->dn.dn_StackSize = 600;
    m->dn.dn_Priority = 10;
    m->dn.dn_Startup = MKBADDR(&m->fs);
    m->fs.fssm_Unit = p[2];
    m->fs.fssm_Flags = p[3];
    m->fs.fssm_Environ = MKBADDR(m->env);
    copyup((UBYTE *)(p + 4), (UBYTE *)m->env, env);
    s = (UBYTE *)m->env + env;
    m->dn.dn_Name = bstr(&s, (char *)p[0], n1, 0);
    m->fs.fssm_Device = bstr(&s, (char *)p[1], n2, 1);
    return (ULONG)m;
}

ULONG k_addboot(ARGS)
{
    struct DeviceNode *dn = (struct DeviceNode *)a0;
    struct DosLibrary *DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)k_dosname, 0);
    struct DosInfo *di;
    struct BootNode *bn;
    char name[258];
    UBYTE *s;
    ULONG n;

    if (DOSBase) {                      /* DOS runs: it goes there at once */
        Forbid();
        di = BADDR(DOSBase->dl_Root->rn_Info);
        dn->dn_Next = di->di_DevInfo;
        di->di_DevInfo = MKBADDR(dn);
        Permit();
        if (d1 & ADNF_STARTPROC) {
            register struct DosLibrary *a6 __asm("a6");
            register ULONG r0 __asm("d0"), r1 __asm("d1");

            s = BADDR(dn->dn_Name);
            n = *s++;
            copyup(s, (UBYTE *)name, n);
            name[n] = ':';
            name[n + 1] = 0;
            a6 = DOSBase;
            r1 = (ULONG)name;
            __asm volatile("moveq #0,d2\n\tjsr a6@(-642)" : "=r"(r0), "+r"(r1) : "r"(a6) : "d2", "a0", "a1", "cc", "memory");  /* GetDeviceProc */
            if (r0) {
                a6 = DOSBase;
                r1 = r0;
                __asm volatile("jsr a6@(-648)" : "+r"(r1), "=r"(r0) : "r"(a6) : "a0", "a1", "cc", "memory");  /* FreeDeviceProc */
            }
        }
        CloseLibrary((struct Library *)DOSBase);
        return DOSTRUE;
    }
    if (!(bn = AllocMem(sizeof(*bn), MEMF_CLEAR)))
        return 0;
    bn->bn_Node.ln_Pri = d0;
    if (a1) {
        bn->bn_Node.ln_Type = NT_BOOTNODE;
        bn->bn_Node.ln_Name = (char *)a1;       /* the ConfigDev, with the program to boot */
    } else                              /* only to be mounted */
        bn->bn_Node.ln_Name = (char *)BADDR(dn->dn_Name) + 1;
    bn->bn_Flags = d1;
    bn->bn_DeviceNode = dn;
    Forbid();
    Enqueue(&b->mounts, &bn->bn_Node);
    Permit();
    return DOSTRUE;
}

ULONG k_adddos(ARGS)
{
    return k_addboot(b, a0, 0, d0, d1);
}
