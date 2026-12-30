/* SPDX-License-Identifier: MPL-2.0 */
/* okmmu.library - page tables for the 68030, 68040 and 68060. See docs/mmu.md
 *
 * One layout for all three: 4 KB pages, 7 + 7 + 6 bits (128 x 32 MB, 128 x 256 KB, 64 x 4 KB).
 * The 68030 can stop the search early, so large areas cost it nothing there. The 68040 and 68060
 * cannot: what is not RAM, ROM or a board shares one pointer table and one page table, which
 * lead to one blank page.
 * No global data: everything is in the library base. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/semaphores.h>
#include <libraries/configvars.h>
#define EXEC_BASE_NAME (*(struct ExecBase **)4L)
#include <inline/exec.h>
#define EXPANSION_BASE_NAME ExpansionBase
#include <inline/expansion.h>
#include "../../include/okmmu.h"

#define PAGE   4096UL
#define PMASK  (~(PAGE - 1))
#define L1SIZE 0x02000000UL
#define L2SIZE 0x00040000UL
#define CHUNK  0x10000UL                /* page tables are made in pieces of this size */
#define ROM    0xF80000UL
#define ROMLEN 0x80000UL
#define REG(r, d) register d __asm(#r)

struct Regs {                           /* see ok_probe, ok_load40, ok_load30 */
    ULONG pcr;
    ULONG tc, urp, srp, tt[4];          /* 68030: tc, crp (2 longs), srp (2 longs), tt0, tt1 */
    UBYTE has60, hastc, fpu, pad;       /* also the place of `branch' while loading */
    ULONG vec[256];
};
struct Load { ULONG tc, urp, srp, tt[4], branch; };

struct Fast { ULONG pcr, on, off; };

/* CACR of the 68060: store buffer, branch cache, clear the branch cache */
#define STORE  0x20000000UL
#define BRANCH 0x00800000UL
#define CLEARB 0x00400000UL

struct Chunk { struct Chunk *next; APTR mem; ULONG size, start, used; UWORD marked, pad; };

/* a transfer into copyback memory that begins or ends inside a cache line, between CachePreDMA and CachePostDMA */
struct Hold { ULONG va, page[2]; UWORD count, pad; };
#define HOLDS 64
#define HELD  0x860UL                   /* in a descriptor: bit 11 (free for the system) + not cached */

struct Base {
    struct Library lib;
    UWORD pad;
    struct OkMMUInfo info;
    struct SignalSemaphore sem;
    struct Chunk *chunks;               /* the one in use first */
    ULONG *root, *noPtr, *noPage;       /* the shared empty ones: 68040 and 68060 only */
    ULONG blank;                        /* the blank page */
    ULONG branch;                       /* CACR bit that clears the 68060's branch cache */
    UWORD early, pad2;                  /* 68030: a search can stop early */
    APTR romMem;
    ULONG romCopy;
    ULONG romPhys, romMode, softRoot;   /* where the Kickstart really is: SoftKick's image, or the ROM */
    struct Load ours, before;
    struct { ULONG bits; APTR old; } cc;        /* for ok_cachecontrol */
    UWORD stub[6];                      /* pea cc; jmp ok_cachecontrol */
    struct { ULONG bits; APTR old; } cr;        /* for ok_coldreboot */
    UWORD crstub[6];
    ULONG wasPcr, wasCacr;
    struct { struct Base *b; APTR old; ULONG on; APTR f; UWORD stub[6]; } dma[2];       /* for ok_dma */
    struct Hold hold[HOLDS];
    struct Regs regs;
};
typedef char basefits[sizeof(struct Base) <= 3072 ? 1 : -1];

extern LONG ok_super(void (*f)(), APTR arg);
extern void ok_probe(), ok_load40(), ok_load30(), ok_flush40(), ok_flush30(), ok_trial(), ok_fast(), ok_cachecontrol(), ok_coldreboot(), ok_dma(), ok_push(), ok_page(), ok_clear30();
extern char romtag[], m_end[], m_name[], m_id[];

static void *zero(void *p, ULONG n) { ULONG *l = p; for (n >>= 2; n; n--) *l++ = 0; return p; }

/* ---- what the machine does now */

/* was this Kickstart started by SoftKick? Its restart code: jmp x.l, "OKSK", where the image is, SoftKick's tables */
static void where(struct Base *b)
{
    const UWORD *p = (const UWORD *)ROM, *e = p + 0x4000;
    b->romPhys = ROM; b->romMode = OKM_THROUGH;
    for (; p < e; p++)
        if (*p == 0x4EF9 && *(const ULONG *)(p + 3) == 0x4F4B534BUL) {
            b->romPhys = *(const ULONG *)(p + 5);
            b->softRoot = *(const ULONG *)(p + 7);
            b->romMode = OKM_THROUGH | OKM_PROTECT;     /* chip RAM: a stray write would change it */
            return;
        }
}

static void look(struct Base *b)
{
    struct Regs *r = &b->regs;
    ULONG on;
    ok_super(ok_probe, r);
    if (!r->hastc || b->info.cpu < 30) { b->info.state = OKS_NONE; return; }
    on = b->early ? r->tc & 0x80000000 : r->tc & 0x8000;
    if (!on) b->info.state = b->info.mmu ? OKS_OFF : OKS_NONE;
    else if (b->root && (b->early ? r->srp : r->urp) == (ULONG)b->root) b->info.state = OKS_OURS;
    /* SoftKick's own tables only show its image: ours do that too, so they may take over. Off = back to those */
    else if (b->softRoot && (b->early ? r->srp : r->urp) == b->softRoot) b->info.state = OKS_OFF;
    else b->info.state = OKS_FOREIGN;
}

/* ---- tables */

static ULONG *table(struct Base *b, ULONG size)         /* cleared, aligned to its size */
{
    struct Chunk *c = b->chunks;
    ULONG o = c ? (c->used + size - 1) & -size : 0;
    if (!c || o + size > CHUNK) {
        if (!(c = AllocMem(sizeof *c, MEMF_PUBLIC | MEMF_CLEAR))) return 0;
        c->size = CHUNK + PAGE;
        if (!(c->mem = AllocMem(c->size, MEMF_PUBLIC))) { FreeMem(c, sizeof *c); return 0; }
        c->start = ((ULONG)c->mem + PAGE - 1) & PMASK;
        c->next = b->chunks;
        b->chunks = c;
        b->info.tableMem += c->size;
        o = 0;
    }
    c->used = o + size;
    return zero((APTR)(c->start + o), size);
}

/* the descriptor of a page */
static ULONG desc(struct Base *b, ULONG phys, ULONG mode)
{
    static const UBYTE cm[4] = { 0x40, 0x00, 0x20, 0x60 };
    if (mode & OKM_INVALID) return 0;
    if (mode & OKM_BLANK) { phys = b->blank; mode = OKM_NOCACHE_NS; }
    /* used and modified are set from the start: then the search never writes to the tables */
    if (b->early) {
        phys |= 0x19;
        if ((mode & OKM_CACHE) == OKM_NOCACHE || (mode & OKM_CACHE) == OKM_NOCACHE_NS) phys |= 0x40;
    } else
        phys |= 0x19 | cm[mode & OKM_CACHE];
    return mode & OKM_PROTECT ? phys | 4 : phys;
}

/* the table an entry leads to; made if it is not there or is a shared one */
static ULONG *down(struct Base *b, ULONG *e, ULONG n, ULONG step)
{
    ULONG d = *e, i, *t, *old = (ULONG *)(d & ~0x1FFUL);
    ULONG shared = 0;
    if (n == 64) old = (ULONG *)(d & ~0xFFUL);
    if ((d & 3) == 2) {
        shared = !b->early && (old == b->noPtr || old == b->noPage);
        if (!shared) return old;
    }
    if (!(t = table(b, n * 4))) return 0;
    if (shared) for (i = 0; i < n; i++) t[i] = old[i];
    else if (d & 3) for (i = 0; i < n; i++) t[i] = d + i * step;    /* 68030: one large page so far */
    *e = (ULONG)t | 0x0A;
    return t;
}

static LONG range(struct Base *b, ULONG va, ULONG phys, ULONG pages, ULONG mode)
{
    BOOL large = b->early && !(mode & OKM_BLANK);
    while (pages) {
        ULONG *e = &b->root[va >> 25], n = 1;
        if (large && pages >= L1SIZE / PAGE && !((va | phys) & (L1SIZE - 1)) && (*e & 3) != 2) {
            *e = desc(b, phys, mode);
            n = L1SIZE / PAGE;
        } else {
            if (!(e = down(b, e, 128, L2SIZE))) return OKE_NOMEM;
            e += (va >> 18) & 127;
            if (large && pages >= L2SIZE / PAGE && !((va | phys) & (L2SIZE - 1)) && (*e & 3) != 2) {
                *e = desc(b, phys, mode);
                n = L2SIZE / PAGE;
            } else {
                if (!(e = down(b, e, 64, PAGE))) return OKE_NOMEM;
                e[(va >> 12) & 63] = desc(b, phys, mode);
            }
        }
        va += n * PAGE; phys += n * PAGE; pages -= n;
    }
    return OKE_OK;
}

static LONG same(struct Base *b, ULONG from, ULONG to, ULONG mode)      /* 1:1, `to' not included */
{
    from &= PMASK;
    to = (to + PAGE - 1) & PMASK;
    return range(b, from, from, (to - from) >> 12, mode);
}

/* the search goes past the data cache on a 68060: its tables must not stay in there */
static LONG mark(struct Base *b)
{
    struct Chunk *c;
    LONG e;
again:
    if (!b->early)
        for (c = b->chunks; c; c = c->next)
            if (!c->marked) {
                c->marked = 1;
                if ((e = same(b, c->start, c->start + CHUNK, OKM_NOCACHE))) return e;
                goto again;                             /* that may have made another one */
            }
    return OKE_OK;
}

static void flush(struct Base *b)
{
    ok_super(b->early ? ok_flush30 : ok_flush40, (APTR)b->branch);
}

static LONG build(struct Base *b)
{
    struct MemHeader *m;
    struct ConfigDev *cd = 0;
    struct Library *ExpansionBase;
    ULONG lo, hi, i;
    LONG e = 0;

    if (!(b->root = table(b, 512)) || !(b->blank = (ULONG)table(b, PAGE))) return OKE_NOMEM;
    if (b->early)                                       /* everything as it is, not cached */
        e = range(b, 0, 0, 0x100000, OKM_NOCACHE);
    else {
        if (!(b->noPtr = table(b, 512)) || !(b->noPage = table(b, 256))) return OKE_NOMEM;
        for (i = 0; i < 64; i++) b->noPage[i] = desc(b, 0, OKM_BLANK);
        for (i = 0; i < 128; i++) b->noPtr[i] = (ULONG)b->noPage | 0x0A;
        for (i = 0; i < 128; i++) b->root[i] = (ULONG)b->noPtr | 0x0A;
        e = same(b, 0, 0x1000000, OKM_NOCACHE);
    }
    if (!e && (ExpansionBase = OpenLibrary("expansion.library", 0))) {
        while (!e && (cd = FindConfigDev(cd, -1, -1)))
            if ((ULONG)cd->cd_BoardAddr >= 0x1000000 && cd->cd_BoardSize)
                e = same(b, (ULONG)cd->cd_BoardAddr, (ULONG)cd->cd_BoardAddr + cd->cd_BoardSize, OKM_NOCACHE);
        CloseLibrary(ExpansionBase);
    }
    /* memory: first its surroundings up to 256 KB, where an accelerator may have hidden something.
     * No Forbid: this allocates. The list only ever grows at the boot. */
    for (i = 0; i < 2; i++)
        for (m = (APTR)EXEC_BASE_NAME->MemList.lh_Head; !e && m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ) {
            lo = (ULONG)m->mh_Lower; hi = (ULONG)m->mh_Upper;
            if (m->mh_Attributes & MEMF_CHIP) continue;
            if (!i) {
                if (lo >= 0x1000000) e = same(b, lo & -L2SIZE, (hi + L2SIZE - 1) & -L2SIZE, OKM_NOCACHE);
            } else e = same(b, lo, hi, OKM_THROUGH);
        }
    if (!e) e = range(b, ROM, b->romPhys, ROMLEN >> 12, b->romMode);
    return e ? e : mark(b);
}

/* does it really translate? an EC type accepts the instructions too */
static BOOL works(struct Base *b)
{
    struct { struct Load *n, *o; ULONG *addr; ULONG value; void (*load)(); } t;
    ULONG *a = table(b, PAGE), *c = table(b, PAGE);
    if (!a || !c || mark(b)) return FALSE;
    a[0] = 0x11111111; c[0] = 0x22222222;
    if (range(b, (ULONG)a, (ULONG)c, 1, OKM_NOCACHE)) return FALSE;
    t.n = &b->ours; t.o = &b->before; t.addr = a; t.value = 0; t.load = b->early ? ok_load30 : ok_load40;
    ok_super(ok_trial, &t);
    range(b, (ULONG)a, (ULONG)a, 1, OKM_NOCACHE);
    return t.value == 0x22222222;
}

static void drop(struct Base *b)
{
    struct Chunk *c;
    while ((c = b->chunks)) { b->chunks = c->next; FreeMem(c->mem, c->size); FreeMem(c, sizeof *c); }
    b->root = 0;
    b->info.tableMem = 0;
}

struct Base *m_init(struct Base *b)
{
    struct Regs *r = &b->regs;
    UWORD at = EXEC_BASE_NAME->AttnFlags;
    zero((UBYTE *)b + sizeof(struct Library), sizeof *b - sizeof(struct Library));
    b->lib.lib_Node.ln_Type = NT_LIBRARY;
    b->lib.lib_Node.ln_Name = m_name;
    b->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    b->lib.lib_Version = 1;
    b->lib.lib_Revision = 5;
    b->lib.lib_IdString = m_id;
    InitSemaphore(&b->sem);
    ok_super(ok_probe, r);
    b->info.cpu = r->has60 ? 60 : at & AFF_68040 ? 40 : at & AFF_68030 ? 30 : 20;
    if (r->has60) { b->info.revision = (r->pcr >> 8) & 0xFF; b->branch = CLEARB; }
    if (r->fpu) b->info.fpu = b->info.cpu >= 40 ? b->info.cpu : at & AFF_68882 ? 2 : 1;
    b->info.pageSize = PAGE;
    b->early = b->info.cpu < 40;
    if (b->info.cpu >= 30) where(b);
    look(b);
    if (b->info.state == OKS_FOREIGN) b->info.mmu = 1;  /* somebody uses it, so it is there */
    else if (r->hastc && b->info.cpu >= 30 && !build(b)) {
        b->before = *(struct Load *)&r->tc;
        b->before.branch = b->branch;
        if (b->early) {
            b->ours.tc = 0x80C07760;                    /* on, 4 KB, 7 7 6 */
            b->ours.urp = 0x80000002; b->ours.srp = (ULONG)b->root;     /* = CRP */
            b->ours.tt[0] = 0x80000002; b->ours.tt[1] = (ULONG)b->root; /* = SRP, not used */
        } else {
            b->ours.tc = 0x8000;
            b->ours.urp = b->ours.srp = (ULONG)b->root;
        }
        b->ours.branch = b->branch;
        b->info.mmu = works(b);
    }
    if (!b->info.mmu || b->info.state == OKS_FOREIGN) drop(b);
    return b;
}

/* ---- what a 68060 has besides: superscalar dispatch, store buffer, branch cache. Only with our tables: they say which
 * addresses must not go through the store buffer. Motorola's errata I14 and I15: up to revision 5 superscalar dispatch
 * needs PCR bit 5 (no store/load bypass). Interrupts are off in ok_fast. */
static void fast(struct Base *b, BOOL on)
{
    struct Fast f;
    if (b->info.cpu != 60) return;
    if (on) {
        if (!b->cc.old) {                               /* for good: nobody can take a patch out safely */
            b->stub[0] = 0x4879; b->stub[1] = (ULONG)&b->cc >> 16; b->stub[2] = (ULONG)&b->cc;
            b->stub[3] = 0x4EF9; b->stub[4] = (ULONG)ok_cachecontrol >> 16; b->stub[5] = (ULONG)ok_cachecontrol;
            Forbid();
            b->cc.old = SetFunction((struct Library *)EXEC_BASE_NAME, -648, (APTR)b->stub);
            CacheClearU();
            Permit();
        }
        f.pcr = b->regs.pcr | (b->info.revision < 6 ? 0x21 : 1);
        f.on = STORE | BRANCH | CLEARB; f.off = 0;
        ok_super(ok_fast, &f);
        b->wasPcr = f.pcr; b->wasCacr = f.on;
        b->cc.bits = STORE | BRANCH | CLEARB;
        b->info.speed |= OKF_SUPER | OKF_STORE | OKF_BRANCH;
    } else {
        b->cc.bits = 0;
        f.pcr = (b->regs.pcr & ~0x21UL) | (b->wasPcr & 0x21);
        f.on = CLEARB; f.off = (STORE | BRANCH) & ~b->wasCacr;
        ok_super(ok_fast, &f);
        b->info.speed &= OKF_COPYBACK;
    }
}

/* fast RAM that is written through now: write it back later. Only from here on, never the other way: errata S1
 * (a page must not be known as written through while the cache holds newer data) */
static void writeback(struct Base *b)
{
    struct MemHeader *m;
    ULONG va, hi, *e;
    for (m = (APTR)EXEC_BASE_NAME->MemList.lh_Head; m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ) {
        if (m->mh_Attributes & MEMF_CHIP) continue;
        hi = ((ULONG)m->mh_Upper + PAGE - 1) & PMASK;
        for (va = (ULONG)m->mh_Lower & PMASK; va < hi; va += PAGE) {
            if (b->romMem && va - b->romCopy < ROMLEN) continue;                /* it is at $F80000 as well */
            e = (ULONG *)(b->root[va >> 25] & ~0x1FFUL) + ((va >> 18) & 127);
            e = (ULONG *)(*e & ~0xFFUL) + ((va >> 12) & 63);
            if ((*e & (PMASK | 0x61)) == (va | 1)) *e |= 0x20;
        }
    }
}

/* ---- CachePreDMA() and CachePostDMA(): exec's, while our tables are in use. Also called from interrupts: no semaphore, no memory.
 * The caches of the 68040 and 68060 know physical addresses, that of the 68030 logical ones, and it always writes through. */

/* the descriptor for an address, and how much it describes */
static ULONG *entry(struct Base *b, ULONG va, ULONG *span)
{
    ULONG *e = &b->root[va >> 25];
    *span = L1SIZE;
    if ((*e & 3) != 2) return e;
    e = (ULONG *)(*e & ~0x1FFUL) + ((va >> 18) & 127);
    *span = L2SIZE;
    if ((*e & 3) != 2) return e;
    *span = PAGE;
    return (ULONG *)(*e & ~0xFFUL) + ((va >> 12) & 63);
}

/* physical address of va, how much from there on is in one piece (*len, at most what it was), and the cache modes met there */
#define SAW_CACHED 1
#define SAW_BACK   2
static ULONG piece(struct Base *b, ULONG va, ULONG *len, UWORD *saw)
{
    ULONG n = 0, first = va, span, d, p, at;
    *saw = 0;
    do {
        at = va + n;
        d = *entry(b, at, &span);
        p = (d & PMASK & -span) | (at & (span - 1));
        if (!(d & 1) || ((d & PMASK) == b->blank && !b->early)) p = at;         /* nothing of ours: not our business */
        else {
            if (n && p != first + n) break;
            if (!(d & 0x40)) *saw |= !b->early && (d & 0x20) ? SAW_CACHED | SAW_BACK : SAW_CACHED;
        }
        if (!n) first = p;
        else if (p != first + n) break;
        n += span - (at & (span - 1));
    } while (n < *len);
    if (n < *len) *len = n;
    return first;
}

static void push(ULONG phys, ULONG len)                 /* write back and forget */
{
    ULONG a[2];
    a[0] = phys & ~15UL;
    a[1] = len >= PAGE ? 0 : (((phys + len + 15) & ~15UL) - a[0]) >> 4;         /* lines; 0 = the whole cache */
    ok_super(ok_push, a);
}

/* a page that is written back later: not cached from now on, or as before. Interrupts are off */
static void setheld(struct Base *b, ULONG page, BOOL on, BOOL ever)
{
    struct { ULONG *e, d, phys; } a;
    ULONG span;
    a.e = entry(b, page, &span);
    a.d = *a.e;
    a.phys = a.d & PMASK;
    if (!(a.d & 1)) return;
    if (on) {
        if ((a.d & HELD) == HELD) { if (!ever) return; }
        else if ((a.d & 0x60) != 0x20) return;
        a.d = ever ? (a.d & ~0x800UL) | 0x60 : a.d | HELD;
    } else {
        if ((a.d & HELD) != HELD) return;               /* MMUSetMap was here */
        a.d = (a.d & ~HELD) | 0x20;
    }
    ok_super(ok_page, &a);
}

static void hold(struct Base *b, ULONG va, ULONG len)
{
    struct Hold *h, *f = 0;
    ULONG p[2], i, span, d;
    p[0] = va; p[1] = va + len;
    for (i = 0; i < 2; i++) {
        if (p[i] & 15) {
            d = *entry(b, p[i], &span);
            p[i] = (d & 1) && ((d & 0x60) == 0x20 || (d & HELD) == HELD) ? p[i] & PMASK : 0;
        } else p[i] = 0;
    }
    if (p[0] == p[1]) p[1] = 0;
    if (!(p[0] | p[1])) return;                         /* a page at 0 is never copyback */
    Disable();
    for (h = b->hold; h < b->hold + HOLDS; h++) {
        if (!h->count) { if (!f) f = h; }
        else if (h->va == va && h->page[0] == p[0] && h->page[1] == p[1]) { f = h; break; }
    }
    if (f) { f->va = va; f->page[0] = p[0]; f->page[1] = p[1]; f->count++; }
    for (i = 0; i < 2; i++) if (p[i]) setheld(b, p[i], TRUE, !f);       /* no place left: not cached for good. Slow, but right */
    Enable();
}

static void release(struct Base *b, ULONG va, ULONG len)
{
    struct Hold *h, *o;
    ULONG i, p;
    Disable();
    for (h = b->hold; h < b->hold + HOLDS; h++)
        if (h->count && (h->va == va || h->va - va < len) && !--h->count)
            for (i = 0; i < 2; i++) {
                if (!(p = h->page[i])) continue;
                for (o = b->hold; o < b->hold + HOLDS; o++) if (o->count && (o->page[0] == p || o->page[1] == p)) break;
                if (o == b->hold + HOLDS) setheld(b, p, FALSE, FALSE);
            }
    Enable();
}

/* the tables have changed: what is held must stay held */
static void again(struct Base *b)
{
    struct Hold *h;
    Disable();
    for (h = b->hold; h < b->hold + HOLDS; h++)
        if (h->count) {
            if (h->page[0]) setheld(b, h->page[0], TRUE, FALSE);
            if (h->page[1]) setheld(b, h->page[1], TRUE, FALSE);
        }
    Enable();
}

static ULONG predma(REG(a0, ULONG va), REG(a1, ULONG *len), REG(d0, ULONG flags), REG(a6, struct Base *b))
{
    UWORD saw;
    ULONG n = *len, phys = piece(b, va, &n, &saw);
    *len = n;
    __asm volatile("nop");                              /* the store buffer */
    if (n && (saw & SAW_BACK)) push(phys, n);
    if (n && !b->early && !(flags & DMA_ReadFromRAM)) hold(b, va, n);
    return phys;
}

static void postdma(REG(a0, ULONG va), REG(a1, ULONG *len), REG(d0, ULONG flags), REG(a6, struct Base *b))
{
    UWORD saw;
    ULONG at = va, left = *len, n, phys;
    if (flags & DMA_ReadFromRAM) return;
    if (!(flags & DMA_NoModify))
        for (; left; at += n, left -= n) {
            n = left;
            phys = piece(b, at, &n, &saw);
            if (!(saw & SAW_CACHED)) continue;
            if (b->early) { ok_super(ok_clear30, 0); break; }
            push(phys, n);
            if (n >= PAGE) break;                       /* that was the whole cache */
        }
    if (!b->early) release(b, va, *len);
}

static void dma(struct Base *b, BOOL on)
{
    ULONG i;
    Forbid();
    for (i = 0; i < 2; i++) {
        if (!b->dma[i].old) {                           /* for good, like CacheControl */
            UWORD *s = b->dma[i].stub;
            APTR *a = (APTR)&b->dma[i];
            b->dma[i].b = b;
            b->dma[i].f = i ? (APTR)postdma : (APTR)predma;
            s[0] = 0x4879; s[1] = (ULONG)a >> 16; s[2] = (ULONG)a;
            s[3] = 0x4EF9; s[4] = (ULONG)ok_dma >> 16; s[5] = (ULONG)ok_dma;
            CacheClearU();
            Disable();                                  /* an interrupt may call it */
            b->dma[i].old = SetFunction((struct Library *)EXEC_BASE_NAME, i ? -768 : -762, (APTR)s);
            Enable();
        }
    }
    Disable();
    b->dma[0].on = b->dma[1].on = on;
    Enable();
    CacheClearU();
    Permit();
}

/* ---- the calls */

const struct OkMMUInfo *MMUInfo(REG(a6, struct Base *b))
{
    ObtainSemaphore(&b->sem);
    look(b);
    ReleaseSemaphore(&b->sem);
    return &b->info;
}

static const UBYTE cache40[4] = { OKM_THROUGH, OKM_COPYBACK, OKM_NOCACHE, OKM_NOCACHE_NS };

static ULONG walk40(struct Base *b, ULONG va, ULONG *phys)
{
    struct Regs *r = &b->regs;
    ULONG i, d, w, big = r->tc & 0x4000;
    *phys = va;
    for (i = 2; i < 4; i++)                             /* DTT0, DTT1: supervisor or user, no difference made */
        if ((r->tt[i] & 0x8000) && !(((va ^ r->tt[i]) >> 24) & ~(r->tt[i] >> 16) & 0xFF))
            return cache40[(r->tt[i] >> 5) & 3] | (r->tt[i] & 4 ? OKM_PROTECT : 0);
    if (!(r->tc & 0x8000)) return b->info.cpu == 60 ? cache40[(r->tc >> 8) & 3] : OKM_THROUGH;
    d = ((ULONG *)(r->urp & ~0x1FFUL))[va >> 25];
    if (!(d & 2)) return OKM_INVALID;
    w = d & 4;
    d = ((ULONG *)(d & ~0x1FFUL))[(va >> 18) & 127];
    if (!(d & 2)) return OKM_INVALID;
    w |= d & 4;
    d = big ? ((ULONG *)(d & ~0x7FUL))[(va >> 13) & 31] : ((ULONG *)(d & ~0xFFUL))[(va >> 12) & 63];
    if ((d & 3) == 2) d = *(ULONG *)(d & ~3UL);
    if (!(d & 1)) return OKM_INVALID;
    i = big ? 0x1FFF : 0xFFF;
    *phys = (d & ~i) | (va & i);
    return cache40[(d >> 5) & 3] | ((w | d) & 4 ? OKM_PROTECT : 0);
}

static ULONG walk30(struct Base *b, ULONG va, ULONG *phys)
{
    struct Regs *r = &b->regs;
    ULONG i, w = 0, tc = r->tc, dt = r->urp & 3, a = r->srp & ~15UL, left = 32 - ((tc >> 16) & 15), bits, sh, idx, d, ci = 0;
    ULONG tt[2];
    *phys = va;
    tt[0] = r->tt[2]; tt[1] = r->tt[3];
    for (i = 0; i < 2; i++)
        if ((tt[i] & 0x8000) && !(((va ^ tt[i]) >> 24) & ~(tt[i] >> 16) & 0xFF))
            return tt[i] & 0x400 ? OKM_NOCACHE : OKM_THROUGH;
    if (!(tc & 0x80000000)) return OKM_THROUGH;
    for (sh = 16; dt != 1 && sh; ) {
        sh -= 4;
        if (!(bits = (tc >> sh) & 15)) {                /* past the last table: an indirect descriptor */
            d = *(ULONG *)a;
            if (dt == 3) a = ((ULONG *)a)[1]; else a = d;
            w |= d & 4; ci = d & 0x40; dt = d & 3;
            break;
        }
        left -= bits;
        idx = (va >> left) & ((1UL << bits) - 1);
        if (dt == 3) { d = ((ULONG *)a)[idx * 2]; a = ((ULONG *)a)[idx * 2 + 1]; }
        else { d = ((ULONG *)a)[idx]; a = d; }
        dt = d & 3;
        w |= d & 4;
        ci = d & 0x40;
        if (!dt) return OKM_INVALID;
        if (dt != 1) a &= ~15UL;
    }
    if (dt != 1) return OKM_INVALID;
    i = left >= 32 ? ~0UL : (1UL << left) - 1;
    *phys = (a & ~0xFFUL & ~i) | (va & i);
    return (ci ? OKM_NOCACHE : OKM_THROUGH) | (w ? OKM_PROTECT : 0);
}

ULONG MMUGetMap(REG(a0, ULONG va), REG(a1, ULONG *out), REG(a6, struct Base *b))
{
    ULONG phys = va, m = OKM_THROUGH;
    ObtainSemaphore(&b->sem);
    look(b);
    if (b->info.state == OKS_OFF && b->root) {          /* what will be there after MMUEnable */
        ULONG tc = b->regs.tc, u = b->regs.urp, s = b->regs.srp, i, tt[4];
        for (i = 0; i < 4; i++) { tt[i] = b->regs.tt[i]; b->regs.tt[i] = 0; }
        b->regs.tc = b->ours.tc; b->regs.urp = b->ours.urp; b->regs.srp = b->ours.srp;
        m = b->early ? walk30(b, va, &phys) : walk40(b, va, &phys);
        b->regs.tc = tc; b->regs.urp = u; b->regs.srp = s;
        for (i = 0; i < 4; i++) b->regs.tt[i] = tt[i];
    } else if (b->info.state != OKS_NONE)
        m = b->early ? walk30(b, va, &phys) : walk40(b, va, &phys);
    if (b->blank && !(m & OKM_INVALID) && (phys & PMASK) == b->blank && (va & PMASK) != b->blank) m = OKM_BLANK;
    ReleaseSemaphore(&b->sem);
    if (out) *out = phys;
    return m;
}

static BOOL hits(ULONG lo, ULONG hi, ULONG a, ULONG e) { return a <= hi && e > lo; }

/* would this take away what the machine, or the MMU itself, stands on? hi = last byte */
static BOOL unsafe(struct Base *b, ULONG lo, ULONG hi, BOOL moved, ULONG mode)
{
    struct ExecBase *s = EXEC_BASE_NAME;
    struct Chunk *c;
    if (!moved && !(mode & (OKM_PROTECT | OKM_INVALID | OKM_BLANK))) return FALSE;
    for (c = b->chunks; c; c = c->next)
        if (hits(lo, hi, c->start, c->start + CHUNK) || hits(lo, hi, (ULONG)c, (ULONG)(c + 1))) return TRUE;
    if (hits(lo, hi, (ULONG)b, (ULONG)(b + 1)) || hits(lo, hi, (ULONG)s, (ULONG)(s + 1))
        || hits(lo, hi, (ULONG)s->SysStkLower, (ULONG)s->SysStkUpper)) return TRUE;
    if (!moved && !(mode & (OKM_INVALID | OKM_BLANK))) return FALSE;            /* these may be write protected */
    return hits(lo, hi, 0, 0x400) || hits(lo, hi, (ULONG)romtag, (ULONG)m_end) || hits(lo, hi, ROM, ROM + ROMLEN)
        || (b->softRoot && (hits(lo, hi, b->softRoot - 0x3000, b->softRoot + 0x1000) || hits(lo, hi, b->romPhys, b->romPhys + ROMLEN)
            || (b->romPhys > b->softRoot && b->romPhys < 0x200000 && hits(lo, hi, b->softRoot, b->romPhys))));  /* SoftKick's code, its tables, the image (which may be in fast RAM) */
}

LONG MMUSetMap(REG(a0, ULONG va), REG(a1, ULONG phys), REG(d0, ULONG len), REG(d1, ULONG mode), REG(a6, struct Base *b))
{
    LONG e;
    if (mode & (OKM_INVALID | OKM_BLANK)) phys = va;    /* does not matter */
    if (!len || ((va | phys | len) & (PAGE - 1)) || (mode & ~31UL) || va + (len - 1) < va || phys + (len - 1) < phys)
        return OKE_BADARGS;
    ObtainSemaphore(&b->sem);
    look(b);
    if (b->info.state == OKS_FOREIGN) e = OKE_FOREIGN;
    else if (!b->root) e = OKE_NOMMU;
    else if (unsafe(b, va, va + (len - 1), phys != va, mode)) e = OKE_UNSAFE;
    else {
        if (b->info.state == OKS_OURS) flush(b);        /* what was written back later so far */
        e = range(b, va, phys, len >> 12, mode);
        if (!e) e = mark(b);
        if (!b->early) again(b);
        if (b->info.state == OKS_OURS) flush(b);
    }
    ReleaseSemaphore(&b->sem);
    return e;
}

/* a restart by software with our tables on: the MMU must go off before RESET. For good, like ok_cachecontrol; harmless with the MMU off */
static void restart(struct Base *b)
{
    if (b->cr.old || b->softRoot) return;
    b->crstub[0] = 0x4879; b->crstub[1] = (ULONG)&b->cr >> 16; b->crstub[2] = (ULONG)&b->cr;
    b->crstub[3] = 0x4EF9; b->crstub[4] = (ULONG)ok_coldreboot >> 16; b->crstub[5] = (ULONG)ok_coldreboot;
    Forbid();
    b->cr.old = SetFunction((struct Library *)EXEC_BASE_NAME, -726, (APTR)b->crstub);
    CacheClearU();
    Permit();
}

LONG MMUEnable(REG(a6, struct Base *b))
{
    LONG e = OKE_OK;
    ObtainSemaphore(&b->sem);
    look(b);
    if (b->info.state == OKS_FOREIGN) e = OKE_FOREIGN;
    else if (!b->root) e = OKE_NOMMU;
    else if (b->info.state != OKS_OURS) {
        b->before = *(struct Load *)&b->regs.tc;        /* may have changed since the start */
        b->before.branch = b->branch;
        restart(b);
        ok_super(b->early ? ok_load30 : ok_load40, &b->ours);
        fast(b, TRUE);
        dma(b, TRUE);
        look(b);
    }
    ReleaseSemaphore(&b->sem);
    return e;
}

LONG MMUDisable(REG(a6, struct Base *b))
{
    LONG e = OKE_OK;
    ObtainSemaphore(&b->sem);
    look(b);
    if (b->info.state == OKS_OURS) {
        dma(b, FALSE);
        fast(b, FALSE);
        ok_super(b->early ? ok_load30 : ok_load40, &b->before);
    } else e = b->info.state == OKS_FOREIGN ? OKE_FOREIGN : b->info.state == OKS_NONE ? OKE_NOMMU : OKE_OFF;
    look(b);
    ReleaseSemaphore(&b->sem);
    return e;
}

LONG MMURomToFast(REG(d0, LONG on), REG(a6, struct Base *b))
{
    LONG e = OKE_OK;
    ObtainSemaphore(&b->sem);
    look(b);
    if (b->info.state != OKS_OURS)
        e = b->info.state == OKS_FOREIGN ? OKE_FOREIGN : b->info.state == OKS_NONE ? OKE_NOMMU : OKE_OFF;
    else if (on && !b->romMem) {
        if (!(b->romMem = AllocMem(ROMLEN + PAGE, MEMF_FAST))) e = OKE_NOMEM;
        else {
            b->romCopy = ((ULONG)b->romMem + PAGE - 1) & PMASK;
            CopyMemQuick((APTR)ROM, (APTR)b->romCopy, ROMLEN);
            flush(b);                                   /* the copy must be in memory before anybody runs it */
            e = range(b, ROM, b->romCopy, ROMLEN >> 12, OKM_THROUGH | OKM_PROTECT);
            if (!e) e = same(b, b->romCopy, b->romCopy + ROMLEN, OKM_THROUGH);
            if (!e) e = mark(b);
            flush(b);
        }
    } else if (!on && b->romMem) {
        e = range(b, ROM, b->romPhys, ROMLEN >> 12, b->romMode);
        flush(b);
        FreeMem(b->romMem, ROMLEN + PAGE);
        b->romMem = 0;
        if (b->info.speed & OKF_COPYBACK) { writeback(b); flush(b); }
    }
    ReleaseSemaphore(&b->sem);
    return e;
}

LONG MMUCopyback(REG(a6, struct Base *b))
{
    LONG e = OKE_OK;
    ObtainSemaphore(&b->sem);
    look(b);
    if (b->info.state == OKS_FOREIGN) e = OKE_FOREIGN;
    else if (!b->root) e = OKE_NOMMU;
    else if (!b->early) {                               /* a 68030 always writes through */
        writeback(b);
        b->info.speed |= OKF_COPYBACK;
        if (b->info.state == OKS_OURS) flush(b);
    }
    ReleaseSemaphore(&b->sem);
    return e;
}