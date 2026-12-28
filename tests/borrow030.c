/* SPDX-License-Identifier: MPL-2.0 */
/* borrow030 look | go COMMAND... - on a running 68030 system whose MMU belongs to somebody else (mmu.library).
 * look: what the registers and tables say, and whether the machine would be the same without translation. Changes nothing.
 * go:   if so, MMU off, the commands (each one argument), the registers back as they were. okmmu.library stays
 *       in memory; its CachePreDMA/PostDMA then hand on to the ones found.
 * Load okmmu.library only inside "go": it must meet an MMU that is off. See docs/mmu.md. */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>

extern LONG ok_super(void (*f)(), APTR arg);
extern void ok_probe(), ok_load30(), t_off(), t_on();
struct Load { ULONG tc, crp[2], srp[2], tt[2], pad; };
static struct { ULONG pcr; struct Load l; UBYTE fpu_, pad_[3]; ULONG vec[260]; } R;     /* ok_probe's: tt[4] = srp, tt0, tt1; then has60 hastc fpu */
static struct { struct Load *off, *on; ULONG at, sum; } T;

static ULONG *root;                                     /* the CRP or SRP to walk */
static ULONG walk(ULONG va, ULONG *phys, ULONG *span)   /* 0 = invalid; else bit 0 valid, 2 protected, 6 not cached */
{
    ULONG tc = R.l.tc, dt = root[0] & 3, a = root[1] & ~15UL, left = 32 - ((tc >> 16) & 15), sh = 16, bits, d, w = 0, i;
    while (dt != 1 && sh) {
        sh -= 4;
        if (!(bits = (tc >> sh) & 15)) {
            d = *(ULONG *)a; a = dt == 3 ? ((ULONG *)a)[1] : d;
            w |= d & 0x44; dt = d & 3; break;
        }
        left -= bits;
        i = (va >> left) & ((1UL << bits) - 1);
        if (dt == 3) { d = ((ULONG *)a)[i * 2]; a = ((ULONG *)a)[i * 2 + 1]; } else a = d = ((ULONG *)a)[i];
        dt = d & 3; w |= d & 0x44;
        *span = 1UL << left;
        if (!dt) return 0;
        if (dt != 1) a &= ~15UL;
    }
    if (dt != 1) return 0;
    i = (1UL << left) - 1;
    *span = i + 1;
    *phys = (a & ~0xFFUL & ~i) | (va & i);
    return w | 1;
}

/* is there memory in this 256 KB, or is it below 16 MB? Elsewhere one look per 256 KB is enough */
static BOOL fine(ULONG a)
{
    struct MemHeader *m;
    a &= ~0x3FFFFUL;
    if (a < 0x1000000) return TRUE;
    for (m = (APTR)SysBase->MemList.lh_Head; m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ)
        if (a < (ULONG)m->mh_Upper && a + 0x3FFFF >= (ULONG)m->mh_Lower) return TRUE;
    return FALSE;
}
#define BLANK 0x80000000UL                              /* in m: many addresses, one page */
static void line(ULONG a, ULONG e, ULONG m, ULONG d)
{
    if (m & BLANK) printf("  $%08lx-%08lx not memory, sent to $%08lx\n", a, e, d);
    else if (!m) printf("  $%08lx-%08lx invalid\n", a, e);
    else {
        printf("  $%08lx-%08lx %s%s", a, e, m & 0x40 ? "not cached" : "cached", m & 4 ? ", protected" : "");
        if (d) printf(", is at $%08lx", a + d);
        printf("\n");
    }
}
static ULONG bad, moved, blank;

/* only memory and the Kickstart are ever read without translation: elsewhere there may be hardware, or nothing that ends the bus cycle */
static BOOL ours(ULONG a)
{
    struct MemHeader *m;
    if (a >= 0xF80000 && a < 0x1000000) return TRUE;
    for (m = (APTR)SysBase->MemList.lh_Head; m->mh_Node.ln_Succ; m = (APTR)m->mh_Node.ln_Succ)
        if (a >= (ULONG)m->mh_Lower && a + 1023 < (ULONG)m->mh_Upper) return TRUE;
    return FALSE;
}
static void tree(const char *name)
{
    ULONG va = 0, ph, span = 1024, m, pm = ~0UL, pd = 0, d, start = 0, n = 0, i, on;
    printf("%s:\n", name);
    do {
        m = walk(va, &ph, &span);
        span -= va & (span - 1);
        if (span < 0x40000 && !(va & 0x3FFFF) && !fine(va)) span = 0x40000;
        d = m ? ph - va : 0;
        if (d && !ours(va)) { m |= BLANK; d = ph & ~1023UL; }
        if (m != pm || d != pd) {
            if (n++) line(start, va - 1, pm, pd);
            start = va; pm = m; pd = d;
        }
        if (m & BLANK) blank += span >> 10;
        else if (d) for (i = 0; i < span; i += 1024) {
            moved++;
            T.at = va + i;
            Forbid(); ok_super(t_on, &T); on = T.sum; ok_super(t_off, &T); Permit();
            if (T.sum != on && bad++ < 20) printf("  $%08lx: other contents without translation\n", va + i);
        }
        va += span;
    } while (va);
    line(start, ~0UL, pm, pd);
}

int main(int argc, char **argv)
{
    ULONG ph, span, i;
    static struct Load off;
    if (argc < 2 || !(SysBase->AttnFlags & AFF_68030) || (SysBase->AttnFlags & AFF_68040)) { puts("borrow030: look | go COMMAND..., on a 68030"); return 20; }
    ok_super(ok_probe, &R);
    printf("TC $%08lx CRP $%08lx %08lx SRP $%08lx %08lx TT $%08lx %08lx\n", R.l.tc, R.l.crp[0], R.l.crp[1], R.l.srp[0], R.l.srp[1], R.l.tt[0], R.l.tt[1]);
    if (!(R.l.tc & 0x80000000)) { puts("borrow030: the MMU is off, nothing to borrow"); return 5; }
    if (R.l.tc & 0x01000000) { puts("borrow030: function codes: not done here"); return 20; }
    off = R.l; off.tc = 0;
    T.off = &off; T.on = &R.l;
    root = R.l.crp; tree("user");
    if (R.l.tc & 0x02000000) { root = R.l.srp; tree("supervisor"); }
    ph = 0; walk((ULONG)SysBase->SysStkLower, &ph, &span);
    if (ph != (ULONG)SysBase->SysStkLower) bad++;
    printf("%lu KB moved, %lu of them differ; %lu KB of nothing sent elsewhere\n", moved, bad, blank);
    if (strcmp(argv[1], "go")) return bad ? 10 : 0;
    if (bad) { puts("borrow030: not safe, nothing done"); return 10; }
    fflush(stdout);
    ok_super(ok_load30, &off);
    for (i = 2; i < (ULONG)argc; i++) { printf("== %s\n", argv[i]); fflush(stdout); Execute(argv[i], 0, Output()); }
    ok_super(ok_load30, &R.l);
    { struct Load was = R.l; ok_super(ok_probe, &R);
      printf("== given back: %s\n", !memcmp(&was, &R.l, 28) ? "same registers" : "NOT THE SAME"); }
    return 0;
}
