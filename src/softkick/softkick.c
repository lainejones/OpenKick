/* SPDX-License-Identifier: MPL-2.0 */
/* SoftKick FILE,CHECK/S,STATUS/S,OFF/S,LOG/S,TRY/K/N,LOWMEM=1MB/S,FASTMEM/S - start a Kickstart ROM image from disk on an Amiga with an MMU. See docs/softkick.md
 *
 * The image lies at the top of chip RAM: the only memory that is there after a reset on every machine. The MMU shows it at
 * $F80000. FASTMEM: at the end of a TF536's memory instead, which is there after a reset too. The machine's own ROM starts first
 * after each reset and hands over through exec's ColdCapture. */
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/rdargs.h>
#include <libraries/configvars.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/expansion.h>

const char ver[] = "$VER: SoftKick 1.2 (1.1.2027) OpenKick";

#define SIZE   0x80000UL
#define CHIP   0x200000UL
#define LOWCHIP 0x100000UL              /* LOWMEM: a machine with 1 MB */
static ULONG top = CHIP;                /* where this machine's chip RAM ends */
static ULONG fast;                      /* FASTMEM: where the image lies then, else 0 */
#define IMAGE  (fast ? fast : top - SIZE)       /* on a 256 KB border: the 68030's tables need that */
#define ROM    0xF80000UL
#define LOGMAGIC 0x4F4B4C47UL           /* "OKLG", 2 KB behind the start of the code that stays */
#define MAGIC  0x4F4B534BUL             /* "OKSK", behind the changed restart code in the image */

struct Regs { ULONG pcr, tc, urp, srp, tt[4]; UBYTE has60, hastc, fpu, pad; ULONG vec[256]; };
struct Data { ULONG cpu, entry, base, capture, tc, a, b, tt[4], old, branch, reset, try; };
struct Copy { ULONG from, to, longs; };
struct Go { ULONG n; struct Copy c[2]; ULONG restart; };

extern LONG ok_super(void (*f)(), APTR arg);
extern void ok_probe(), ok_load30(), ok_load40(), ok_trial();
extern UBYTE soft_go[], soft_go_end[], soft_stay[], soft_stay_end[], soft_data[];

static struct Regs regs;

/* ---- GVP A530: no MMU needed */
extern void soft_gtry();
extern UBYTE soft_ggo[], soft_ggo_end[];
#define KEEPMAGIC 0x4F4B4B50UL          /* "OKKP" in our expansion.library: the address behind it is not to be used as memory */

struct Gvp { ULONG board, value, at, bases; UBYTE roms[4][16]; };

/* in an image or the ROM we see: the long behind the mark, or NULL */
static ULONG *keepmark(const void *rom)
{
    ULONG *p = (ULONG *)rom, i;
    for (i = 0; i < SIZE / 4 - 1; i++) if (p[i] == KEEPMAGIC && !(p[i + 1] & 0x7FFFF)) return p + i + 1;
    return 0;
}

/* its two boards: memory at $200000 and the one with the register */
static BOOL findgvp(struct Gvp *g)
{
    struct ExpansionBase *ExpansionBase = (struct ExpansionBase *)OpenLibrary("expansion.library", 0);
    struct ConfigDev *mem, *io, *cd;
    ULONG n;
    BOOL ok = FALSE;
    if (!ExpansionBase) return FALSE;
    g->bases = 0;
    mem = FindConfigDev(0, 2017, 9); io = FindConfigDev(0, 2017, 11);
    if (mem && io && (ULONG)mem->cd_BoardAddr == 0x200000) {
        g->board = (ULONG)io->cd_BoardAddr;
        g->at = 0x200000 + mem->cd_BoardSize - SIZE;
        g->value = g->at == 0x980000 ? 0x0E : g->at == 0x580000 ? 0x0A : g->at == 0x380000 ? 0x0C : 0;
        ok = g->value != 0;                             /* 2, 4 or 8 MB */
        /* the boards up to that memory, as they come: the restart has to give them their addresses itself, softhw.S */
        for (cd = 0, n = 0; ok && cd != mem; n++) {
            cd = FindConfigDev(cd, -1, -1);
            if (!cd || n == 4 || (cd->cd_Rom.er_Type & ERT_TYPEMASK) != ERT_ZORROII) { ok = FALSE; break; }
            g->bases |= ((ULONG)cd->cd_BoardAddr >> 16) << (n * 8);
            CopyMem(&cd->cd_Rom, g->roms[n], 16);
        }
    }
    CloseLibrary((struct Library *)ExpansionBase);
    return ok;
}

/* other GVP boards have the same numbers and no such register: see whether the ROM changes with the memory */
static BOOL gvpworks(struct Gvp *g)
{
    struct { ULONG board, value, mark, rom, seen; } t;
    ULONG was;
    t.board = g->board; t.value = g->value; t.mark = g->at + 0x40000; t.rom = ROM + 0x40000; t.seen = 0;
    Disable();
    was = *(volatile ULONG *)t.mark;
    ok_super(soft_gtry, &t);
    Enable();
    return t.seen == ~was && *(volatile ULONG *)t.rom != ~was;
}

/* does not come back, except without memory */
static void gvpgo(struct Gvp *g, UBYTE *rom, ULONG value)
{
    UBYTE *go = AllocMem(4096, MEMF_CHIP | MEMF_CLEAR);
    ULONG *a = (ULONG *)(go + 1024);
    if (!go) return;
    CopyMem(soft_ggo, go, soft_ggo_end - soft_ggo);
    a[0] = (ULONG)rom; a[1] = g->at; a[2] = rom ? SIZE / 4 : 0; a[3] = g->board; a[4] = value;
    a[6] = rom ? g->bases : 0;
    a[5] = (ULONG)SysBase->MaxLocMem >= 0x200000 ? 0x17E800 : (ULONG)go + 1536;     /* where showlog() and tests/logput.S look */
    CacheClearU();
    { register APTR a0 __asm("a0") = a; register APTR a1 __asm("a1") = go + 4096; register APTR a2 __asm("a2") = go; register struct ExecBase *a6 __asm("a6") = SysBase;
      __asm volatile("move.l a5,-(sp); move.l a2,a5; jsr -30(a6); move.l (sp)+,a5" : "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d0", "d1", "cc", "memory"); }
}

static ULONG add(const ULONG *p, ULONG n) { ULONG s = 0, o; while (n--) { o = s; s += *p++; if (s < o) s++; } return s; }

/* is the ROM we see one of ours? gives the address of its restart code */
static ULONG active(void)
{
    const UWORD *p = (const UWORD *)ROM;
    ULONG i;
    for (i = 0; i < 0x4000; i++) if (p[i] == 0x4EF9 && *(const ULONG *)(p + i + 3) == MAGIC) return *(const ULONG *)(p + i + 1);
    return 0;
}

/* the end of the chip RAM exec knows. Below the real one while an image of ours runs */
static ULONG chipend(void)
{
    struct MemHeader *m;
    ULONG end = 0;
    Forbid();
    for (m = (APTR)SysBase->MemList.lh_Head; m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ)
        if ((m->mh_Attributes & MEMF_CHIP) && (ULONG)m->mh_Upper > end) end = (ULONG)m->mh_Upper;
    Permit();
    return end;
}

/* A TF536 (5080/5) answers at $40000000 whether it has been given an address or not (its rtl/autoconfig.v: DECODE does not look at `configured'), so its memory
 * is there right after a RESET. The end of it, or 0. FASTTEST: a processor card's memory at that address, for the emulators */
static ULONG tf536(void)
{
#ifdef FASTTEST
    return FASTTEST;
#else
    struct Library *ExpansionBase = OpenLibrary("expansion.library", 0);
    struct ConfigDev *cd;
    ULONG end = 0;
    if (!ExpansionBase) return 0;
    if ((cd = FindConfigDev(0, 5080, 5)) && (ULONG)cd->cd_BoardAddr == 0x40000000 && cd->cd_BoardSize >= 0x200000) end = 0x40000000 + cd->cd_BoardSize;
    CloseLibrary(ExpansionBase);
    return end;
#endif
}

/* the changes without which an image cannot live here. NULL if they were made */
static const UWORD re[10] = { 0x41F9, 0x0100, 0x0000, 0x91E8, 0xFFEC, 0x2068, 0x0004, 0x5588, 0x4E70, 0x4ED0 };

/* lea $F00000,a1; cmp.l a0,a1; beq +10; cmp.w #$1111,(a1); bne +4; jmp 2(a1) */
static const UWORD ovl[3] = { 0x4239, 0x00BF, 0xA201 };      /* clr.b $BFA201 */
static const UWORD diag[10] = { 0x43F9, 0x00F0, 0x0000, 0xB3C8, 0x670A, 0x0C51, 0x1111, 0x6604, 0x4EE9, 0x0002 };

/* the board must not lose sight of the image: exec's RESET becomes the one in our expansion.library, and OVL stays down */
static BOOL gvppatch(UWORD *w, ULONG *keep, struct Gvp *g)
{
    UWORD *r = 0;
    ULONG i, n = 0;
    if (keep[1] != 0x4F4B5752) return FALSE;            /* "OKWR" */
    for (i = 0; i < 0x4000; i++) if (w[i] == re[0] && !memcmp(w + i, re, sizeof re)) { r = w + i; n++; }
    if (n != 1) return FALSE;
    r[0] = 0x4EF9; *(ULONG *)(r + 1) = ROM + ((ULONG)(keep + 19) - (ULONG)w);
    for (i = 0; i < 0x200; i++) if (!memcmp(w + i, ovl, sizeof ovl)) { w[i] = w[i + 1] = w[i + 2] = 0x4E71; }
    keep[2] = g->bases;
    CopyMem(g->roms, keep + 3, 64);
    return TRUE;
}

static const char *patch(UBYTE *rom, ULONG restart, ULONG root, int big)
{
    UWORD *w = (UWORD *)rom, *r = 0;
    ULONG i, n = 0, *sum = (ULONG *)(rom + SIZE - 24);
    for (i = 0; i < 0x4000; i++) {
        if (w[i] == re[0] && !memcmp(w + i, re, sizeof re)) { r = w + i; n++; }
        if (big && w[i] == 0x4E7B && (w[i + 1] & 0xFFC) == 4) { w[i] = w[i + 1] = 0x4E71; big++; }      /* ITT0..DTT1 */
    }
    /* exec looks for a ROM at $F00000 that starts with $1111 and jumps to it; it comes back through a5. The machine's own ROM has done that
     * in this reset already, so not again: jmp 2(a1) becomes jmp (a5). The TF536 (A2000) has one, a delay with a fading screen */
    for (i = 0; i < 0x200; i++) if (!memcmp(w + i, diag, sizeof diag)) { w[i + 8] = 0x4ED5; w[i + 9] = 0x4E71; }
    /* The exec for the A500, A600 and A2000 makes CIA-A's port A inputs for a moment: OVL goes high and on an A2000 the ROM covers chip RAM, with this image in it, in the
     * middle of the code that does it. The port is set up already: leave the direction alone */
    for (i = 0; i < 0x200; i++) if (!memcmp(w + i, ovl, sizeof ovl)) { w[i] = w[i + 1] = w[i + 2] = 0x4E71; }
    if (n != 1) return "its restart code is not the known one";
    if (big && big != 5) return "it sets up a 68040 in a way not known here";
    r[0] = 0x4EF9; *(ULONG *)(r + 1) = restart; *(ULONG *)(r + 3) = MAGIC; *(ULONG *)(r + 5) = IMAGE; *(ULONG *)(r + 7) = root; r[9] = 0x4E71;
    *sum = 0;
    *sum = ~add((ULONG *)rom, SIZE / 4);
    return 0;
}

/* 68040, 68060: parts of 32 MB with memory or boards that neither the transparent registers nor the first 128 MB cover.
 * Accelerators have memory there: the TF4060's 256 MB are $08000000-$17FFFFFF */
static UBYTE extra[128];                /* 1: board, 2: memory; index = address >> 25 */
static ULONG extras;

static void used(ULONG lo, ULONG len, int what)
{
    ULONG i, hi = lo + (len - 1);
    if (!len) return;
    for (i = lo >> 25; i <= hi >> 25; i++) {
        if (i < 8 || (i & 32)) continue;                /* $00-$0F; $40-$7F and $C0-$FF */
        if (!extra[i]) extras++;
        if (extra[i] < what) extra[i] = what;
    }
}

static void findextras(void)
{
    struct Library *ExpansionBase = OpenLibrary("expansion.library", 0);
    struct ConfigDev *cd = 0;
    struct MemHeader *m;
    Forbid();
    for (m = (APTR)SysBase->MemList.lh_Head; m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ)
        used((ULONG)m->mh_Lower, (ULONG)m->mh_Upper - (ULONG)m->mh_Lower, 2);
    Permit();
    if (!ExpansionBase) return;
    while ((cd = FindConfigDev(cd, -1, -1))) used((ULONG)cd->cd_BoardAddr, cd->cd_BoardSize, 1);
    CloseLibrary(ExpansionBase);
}

/* page tables, made at t for the place `at'. The first page of what we keep shows page 0 instead, as if chip RAM
 * began again there: exec's search for its end stops at that. Not the real ROM: exec writes there. Everything else is where it is */
static ULONG tables30(UBYTE *t, ULONG at, ULONG low)
{
    ULONG *root = (ULONG *)t, *mid = root + 128, *pg = mid + 128, i, c = low & ~0x3FFFFUL;
    for (i = 0; i < 128; i++) root[i] = (i << 25) | 0x19;
    root[0] = (at + 512) | 0x0A;
    for (i = 0; i < 128; i++) mid[i] = (i << 18) | 0x19;
    mid[ROM >> 18] = IMAGE | 0x1D;                      /* write protected */
    mid[(ROM >> 18) + 1] = (IMAGE + 0x40000) | 0x1D;
    mid[low >> 18] = (at + 1024) | 0x0A;
    for (i = 0; i < 64; i++) pg[i] = (c + i * 4096) | 0x19;
    pg[(low - c) >> 12] = 0x59;
    return 1024 + 256;
}

/* 68040, 68060: 8 KB pages for the first 128 MB, transparent $08-$0F, $40-$7F, $C0-$FF (as in exec: written through), what
 * findextras() found, 1:1; the rest shows a page of the real ROM: it must not look like memory */
static ULONG tables40(UBYTE *t, ULONG at, ULONG low)
{
    ULONG *root = (ULONG *)t, *mid = root + 128, *pg = mid + 5 * 128, *none = pg + 512 * 32, *x, i, j;
    for (i = 0; i < 128; i++) root[i] = (at + 512 + (i < 4 ? i : 4) * 512) | 0x0A;
    for (i = 0; i < 640; i++) mid[i] = (at + 512 * 6 + (i < 512 ? i : 512) * 128) | 0x0A;
    for (i = 0; i < 512 * 32; i++) pg[i] = (i << 13) | (i < 0x1000000 >> 13 ? 0x59 : 0x19);
    for (i = 0; i < SIZE >> 13; i++) pg[(ROM >> 13) + i] = (IMAGE + (i << 13)) | 0x1D;
    pg[low >> 13] = 0x59;                              /* page 0 again */
    for (i = 0; i < 32; i++) none[i] = ROM | 0x59;
    for (x = none + 128, i = 0; i < 128; i++)           /* 128 pointers, 128 tables of 32 pages */
        if (extra[i]) {
            root[i] = (at + ((UBYTE *)x - t)) | 0x0A;
            for (j = 0; j < 128; j++) x[j] = (at + ((UBYTE *)(x + 128 + j * 32) - t)) | 0x0A;
            for (j = 0; j < 128 * 32; j++) x[128 + j] = (i << 25) | (j << 13) | (extra[i] == 2 ? 0x19 : 0x59);
            x += 128 + 128 * 32;
        }
    return (ULONG)(x - 96) - (ULONG)t;
}

/* an EC type takes all the MMU instructions and translates nothing. Tried with the same tables, made for a place in fast RAM,
 * where one page of `two' shows the other. If somebody runs the MMU, it is there */
struct Load { ULONG tc, urp, srp, tt[4], branch; };
static BOOL translates(int big)
{
    struct { struct Load *n, *o; ULONG *addr; ULONG value; void (*load)(); } t;
    struct Load n, o;
    ULONG len = big ? 0x16000 + extras * 0x4200 : 0x4000, *a, *e, i;
    UBYTE *mem;
    if (regs.tc & (big ? 0x8000 : 0x80000000)) return TRUE;
    if (!(mem = AllocMem(len, MEMF_CHIP | MEMF_CLEAR))) return FALSE;   /* chip RAM: 1:1 in both, not cached */
    i = ((ULONG)mem + 511) & ~511UL;
    a = (ULONG *)((i + (big ? 0x11000 + extras * 0x4200 : 0x1000) + 8191) & ~8191UL);            /* a page behind the tables */
    if (big) tables40((UBYTE *)i, i, ROM); else tables30((UBYTE *)i, i, IMAGE - 0x4000);
    a[0] = 0x22222222;
    /* the page at $F80000 shows a[] for the test */
    if (big) { e = (ULONG *)(i + 512 * 6) + (ROM >> 13); *e = (ULONG)a | 0x59; }
    else {                                                              /* a page table for it, in place of a 256 KB entry */
        ULONG *pg = (ULONG *)(i + 1024 + 256);
        for (e = pg; e < pg + 64; e++) *e = (ROM + (e - pg) * 4096) | 0x59;
        pg[0] = (ULONG)a | 0x59;
        ((ULONG *)(i + 512))[ROM >> 18] = (ULONG)pg | 0x0A;
        ((ULONG *)(i + 512))[(ROM >> 18) + 1] = (ROM + 0x40000) | 0x59;
    }
    o = *(struct Load *)&regs.tc; o.branch = 0;
    memset(&n, 0, sizeof n);
    if (big) { n.tc = 0xC000; n.urp = n.srp = i; n.tt[0] = n.tt[2] = 0x40BFC000; n.tt[1] = n.tt[3] = 0x0807C000; }
    else { n.tc = 0x80C07760; n.urp = 0x80000002; n.srp = i; }
    t.n = &n; t.o = &o; t.addr = (ULONG *)ROM; t.value = 0; t.load = big ? ok_load40 : ok_load30;
    ok_super(ok_trial, &t);
    FreeMem(mem, len);
    return t.value == 0x22222222;
}

static void flushdisks(void)
{
    struct DosList *d;
    struct MsgPort *port[32];
    LONG n = 0, i;
    d = LockDosList(LDF_VOLUMES | LDF_READ);
    while ((d = NextDosEntry(d, LDF_VOLUMES | LDF_READ)) && n < 32) if (d->dol_Task) port[n++] = d->dol_Task;
    UnLockDosList(LDF_VOLUMES | LDF_READ);
    for (i = 0; i < n; i++) DoPkt(port[i], ACTION_FLUSH, 0, 0, 0, 0, 0);
}

static int fail(const char *a, const char *b) { Printf("SoftKick: %s%s\n", (LONG)a, (LONG)b); return 20; }

/* what the last start left in chip RAM: "123" are SoftKick's own steps, the rest comes from tests/logput.S if the image has it. It is
 * still there after a keyboard reset with the left mouse button held, not after a power cycle */
static int showlog(void)
{
    ULONG a, i, *p, on = active() & ~0xFFFUL;           /* the one that runs, else the last place there is one: FASTMEM's is at the very end of chip RAM */
    if (chipend() <= LOWCHIP) top = LOWCHIP;
    for (a = on ? on : top - 0x1000; a >= (on ? on : top == CHIP ? 0x100000 : 0x1000); a -= 0x1000) if (*(p = (ULONG *)(a + 0x800)) == LOGMAGIC && p[1] <= 0x6F0) {
        UBYTE *c = (UBYTE *)(p + 2);
        Printf("SoftKick: log at $%lx, %ld characters: ", (LONG)p, p[1]);
        for (i = 0; i < p[1]; i++) FPutC(Output(), c[i] ? c[i] : '-');
        if (c[2] == 'x') {                              /* the image was damaged: which of its 16 parts, read twice */
            const ULONG *q = (ULONG *)(a + 0x700);
            Printf("\nimage damaged in part (32 KB each):");
            for (i = 0; i < 16; i++) if (q[i + 16] != q[i] || q[i + 32] != q[i]) Printf(" %ld (%08lx, not %08lx, again %08lx)", i, q[i + 16], q[i], q[i + 32]);
        }
        p += 0x700 / 4;
        Printf("\nticks %ld, task $%lx '%.16s', nest %08lx, usp $%lx, stack:", p[0], p[1], (LONG)(p + 2), p[6], p[7]);
        for (i = 0; i < 48; i++) Printf("%s%08lx", (LONG)(i & 7 ? " " : "\n  "), p[8 + i]);
        Printf("\n");
        return 0;
    }
    Printf("SoftKick: no log in chip RAM\n");
    return 5;
}

int main(void)
{
    LONG arg[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    struct RDArgs *ra = ReadArgs("FILE,CHECK/S,STATUS/S,OFF/S,LOG/S,TRY/K/N,LOWMEM=1MB/S,FASTMEM/S", arg, 0);
    struct Data *d;
    struct Go *g;
    struct ExecBase *fake;
    UBYTE *buf = 0, *rom, *keep, *go, *stack;
    const char *why;
    struct Gvp gvp;
    ULONG *p, big, low, keeps, at, n, i, chip, len, stay = soft_stay_end - soft_stay;
    UWORD *w, s;
    BPTR f;
    int rc = 20;

    if (!ra) { PrintFault(IoErr(), "SoftKick"); return 20; }
    if (arg[3]) {                                       /* restart with the machine's own ROM */
        FreeArgs(ra);
        if ((p = keepmark((APTR)ROM)) && *p && findgvp(&gvp)) {
            Printf("SoftKick: restarting with the machine's own Kickstart\n");
            Flush(Output());
            flushdisks();
            Delay(150);
            gvpgo(&gvp, 0, 0);
            return 20;
        }
        if (!(i = active())) return fail("this is the machine's own Kickstart", "");
        Printf("SoftKick: restarting with the machine's own Kickstart\n");
        Flush(Output());
        flushdisks();
        Delay(150);
        ((struct Data *)(i + 4))->base = 0;             /* then no ExecBase is left, and nobody calls us */
        ColdReboot();
    }
    if (arg[4]) {
        FreeArgs(ra);
        return showlog();
    }
    if (arg[2] || !arg[0]) {
        i = active();
        if ((p = keepmark((APTR)ROM)) && *p) i = *p;
        Printf(i ? "SoftKick: this Kickstart was started from disk\n" : "SoftKick: this is the machine's own Kickstart\n");
        FreeArgs(ra);
        return i ? 0 : 5;
    }
    big = (SysBase->AttnFlags & AFF_68040) != 0;
    if (!(SysBase->AttnFlags & (AFF_68030 | AFF_68040))) { fail("needs a 68030, 68040 or 68060 with an MMU", ""); goto out; }
    ok_super(ok_probe, &regs);
    if (!big && findgvp(&gvp)) {
        if ((p = keepmark((APTR)ROM)) && *p) { fail("one is running already: SoftKick OFF first", ""); goto out; }
        if (gvpworks(&gvp)) {
            if (regs.tc & 0x80000000) { fail("the MMU is in use", ""); goto out; }
            len = SIZE + 8;
            if (!(buf = AllocMem(len, MEMF_FAST))) { fail("needs 512 KB of fast RAM", ""); goto out; }
            if (!(f = Open((STRPTR)arg[0], MODE_OLDFILE))) { PrintFault(IoErr(), (STRPTR)arg[0]); goto out; }
            i = Read(f, buf, SIZE); n = Read(f, buf + SIZE, 1);
            Close(f);
            if (i != SIZE || n || *(UWORD *)buf != 0x1114 || *(UWORD *)(buf + 2) != 0x4EF9 || (*(ULONG *)(buf + 4) & 0xFFF80001) != ROM || add((ULONG *)buf, SIZE / 4) != ~0UL) {
                fail("not a 512 KB Kickstart, or damaged: ", (char *)arg[0]); goto out;
            }
            if (!(p = keepmark(buf))) { fail("this image does not know how to leave its memory alone: ", (char *)arg[0]); goto out; }
            if (!gvppatch((UWORD *)buf, p, &gvp)) { fail("this image is too old for this board: ", (char *)arg[0]); goto out; }
            *p = gvp.at;
            *(ULONG *)(buf + SIZE - 24) = 0;
            *(ULONG *)(buf + SIZE - 24) = ~add((ULONG *)buf, SIZE / 4);
            Printf("SoftKick: Kickstart %ld.%ld, GVP A530, image at $%lx\n", (LONG)*(UWORD *)(buf + 12), (LONG)*(UWORD *)(buf + 14), gvp.at);
            if (arg[1]) { rc = 0; goto out; }
            Printf("SoftKick: restarting. SoftKick OFF or a power cycle: the machine's own Kickstart\n");
            Flush(Output());
            flushdisks();
            Delay(150);
            gvpgo(&gvp, buf, gvp.value);
            goto out;
        }
    }
    if (big) findextras();
    if (!regs.hastc || !translates(big)) { fail(!big && findgvp(&gvp) ? "this CPU has no MMU, and the GVP board does not show its memory in the ROM's place (memory fault? tests/gvpmem)" : "this CPU has no MMU", ""); goto out; }
    if (active()) { fail("one is running already: SoftKick OFF first", ""); goto out; }
    chip = chipend();
    if (arg[7]) {
        if (big || !(fast = tf536())) { fail("FASTMEM needs a TF536", ""); goto out; }
        fast -= SIZE;
    }
    if (chip == LOWCHIP && (arg[6] || fast)) top = LOWCHIP;
    if (chip != top) { fail(chip == LOWCHIP ? "only 1 MB of chip RAM, less than half of it would be left: add LOWMEM to do it" : "needs 2 MB of chip RAM, or 1 MB with LOWMEM", ""); goto out; }

    keeps = fast ? top : IMAGE;                         /* what we keep of chip RAM ends here */
    low = keeps - (big ? (0x3000 + 0x11000 + extras * 0x4200 + 0x3FFF) & ~0x3FFFUL : 0x4000);       /* a 16 KB border: exec's steps */
    keeps -= low;
    len = SIZE + keeps + 8192;
    if (!(buf = AllocMem(len, MEMF_FAST | MEMF_CLEAR))) { fail("needs 700 KB of fast RAM", ""); goto out; }
    if (fast && (ULONG)buf + len > fast && (ULONG)buf < fast + SIZE) {     /* not where the image goes */
        UBYTE *other = AllocMem(len, MEMF_FAST | MEMF_CLEAR);
        FreeMem(buf, len); buf = other;
        if (!buf || ((ULONG)buf + len > fast && (ULONG)buf < fast + SIZE)) { fail("needs 700 KB of fast RAM more", ""); goto out; }
    }
    keep = buf; rom = buf + keeps; go = rom + SIZE; stack = buf + len;

    if (!(f = Open((STRPTR)arg[0], MODE_OLDFILE))) { PrintFault(IoErr(), (STRPTR)arg[0]); goto out; }
    i = Read(f, rom, SIZE); n = Read(f, go, 1);
    Close(f);
    if (i != SIZE || n) { fail("not a 512 KB image: ", (char *)arg[0]); goto out; }
    if (*(UWORD *)rom != 0x1114 || *(UWORD *)(rom + 2) != 0x4EF9 || (*(ULONG *)(rom + 4) & 0xFFF80001) != ROM || add((ULONG *)rom, SIZE / 4) != ~0UL) {
        fail("not a Kickstart, or damaged: ", (char *)arg[0]); goto out;
    }

    if (fast) {                                         /* our expansion.library leaves that memory alone if it is told */
        if (!(p = keepmark(rom))) { fail("this image does not know how to leave its memory alone: ", (char *)arg[0]); goto out; }
        *p = fast;
    }

    at = low + 0x2000;                                  /* behind the page that shows the ROM: code, ExecBase, tables */
    CopyMem(soft_stay, keep + 0x2000, stay);
    d = (struct Data *)(keep + 0x2000 + (soft_data - soft_stay));
    fake = (struct ExecBase *)(keep + 0x2400);
    n = at + 0x1000;                                    /* the tables */
    i = big ? tables40(keep + 0x3000, n, low) : tables30(keep + 0x3000, n, low);
    if (0x3000 + i > keeps) { fail("internal: tables too big", ""); goto out; }
    ((ULONG *)(keep + 0x2800))[0] = LOGMAGIC;
    ((ULONG *)(keep + 0x2800))[1] = 3;                  /* SoftKick's own steps */
    d->cpu = big ? 40 : 30;
    d->try = arg[5] ? *(LONG *)arg[5] : 0;              /* docs/softkick.md, "When it stops" */
    d->branch = regs.has60 ? 0x00400000 : 0;
    for (w = (UWORD *)ROM; w < (UWORD *)(ROM + 0x8000); w++) if (!memcmp(w, re, sizeof re)) d->reset = (ULONG)w;
    d->entry = *(ULONG *)(rom + 4);
    d->base = at + 0x400;
    d->capture = at;
    if (big) { d->tc = 0xC000; d->a = d->b = n; d->tt[0] = 0x40BFC000; d->tt[1] = 0x0807C000; }
    else { d->tc = 0x80C07760; d->a = 0x80000002; d->b = n; }
    if ((why = patch(rom, at + 4, n, big))) { fail("this image cannot be used: ", why); goto out; }

    for (n = 0; n < SIZE / 4; n++) ((ULONG *)(keep + 0x2700))[n >> 13] += ((ULONG *)rom)[n];      /* its 16 parts, for the log */

    if (d->try == 3) { d->try = 0; rom[0x54321] ^= 0x10; }     /* a damaged image: must end in the machine's own ROM */

    fake->ColdCapture = (APTR)at;                       /* exec accepts it if these two are right */
    fake->ChkBase = ~d->base;
    for (s = 0, w = &fake->SoftVer; w < &fake->ChkSum; w++) s += *w;
    fake->ChkSum = ~s;

    Printf("SoftKick: Kickstart %ld.%ld, 680%s, image at $%lx, chip RAM ends at $%lx\n", (LONG)*(UWORD *)(rom + 12), (LONG)*(UWORD *)(rom + 14),
           (LONG)(regs.has60 ? "60" : big ? "40" : "30"), IMAGE, low);
    if (arg[1]) { rc = 0; goto out; }
    Printf("SoftKick: restarting. Left mouse button: the machine's own Kickstart\n");
    Flush(Output());

    flushdisks();
    Delay(150);                                         /* PFS3 writes late */
    CopyMem(soft_go, go, soft_go_end - soft_go);
    g = (struct Go *)(go + 512);
    g->n = 2;
    g->c[0].from = (ULONG)keep + 0x2000; g->c[0].to = low + 0x2000; g->c[0].longs = (keeps - 0x2000) / 4;
    g->c[1].from = (ULONG)rom; g->c[1].to = IMAGE; g->c[1].longs = SIZE / 4;
    g->restart = at + 4;
    CacheClearU();
    { register ULONG d0 __asm("d0") = d->cpu; register APTR a0 __asm("a0") = g; register APTR a1 __asm("a1") = stack; register APTR a2 __asm("a2") = go;
      register struct ExecBase *a6 __asm("a6") = SysBase;
      __asm volatile("move.l a5,-(sp); move.l a2,a5; jsr -30(a6); move.l (sp)+,a5" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory"); }
out:
    if (buf) FreeMem(buf, len);
    FreeArgs(ra);
    return rc;
}
