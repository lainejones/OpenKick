/* SPDX-License-Identifier: MPL-2.0 */
/* cpuvecs: how the processor is set up (68040 and 68060 for all of it): VBR, caches, MMU registers, the exception vectors and whose code they lead to, what exec knows */
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <stdio.h>
#include <string.h>
static ULONG r[12]; extern ULONG get040(), get060(), get010();
__asm("	.text\n	.even\n"
"	.chip 68020\n_get010: movec %vbr,%d0; move.l %d0,_r; movec %cacr,%d0; move.l %d0,_r+4; rte\n"
"	.chip 68040\n_get040: movec %tc,%d0; move.l %d0,_r+8; movec %urp,%d0; move.l %d0,_r+12; movec %srp,%d0; move.l %d0,_r+16; movec %itt0,%d0; move.l %d0,_r+20; movec %itt1,%d0; move.l %d0,_r+24; movec %dtt0,%d0; move.l %d0,_r+28; movec %dtt1,%d0; move.l %d0,_r+32; rte\n"
"_get060: .word 0x4e7a,0x0808; move.l %d0,_r+36; .word 0x4e7a,0x0008; move.l %d0,_r+40; rte\n	.chip 68020\n");
static void who(ULONG a)
{
    struct Node *n; struct MemHeader *m; Forbid(); for (n = SysBase->LibList.lh_Head; n->ln_Succ; n = n->ln_Succ) if (a >= (ULONG)n - ((struct Library *)n)->lib_NegSize && a < (ULONG)n + ((struct Library *)n)->lib_PosSize) { printf(" in %s", n->ln_Name); break; } Permit();
    if (a >= 0xf80000 && a < 0x1000000) printf(" ROM"); else if (a >= 0xf00000 && a < 0xf80000) printf(" F00000"); else for (m = (struct MemHeader *)SysBase->MemList.lh_Head; m->mh_Node.ln_Succ; m = (struct MemHeader *)m->mh_Node.ln_Succ) if (a >= (ULONG)m->mh_Lower && a < (ULONG)m->mh_Upper) printf(" memory");
    if (!(a & 1) && a > 0x400) { UWORD i; printf(" ["); for (i = 0; i < 10; i++) printf("%04x", ((UWORD *)a)[i]); printf("]"); }
}
int main(void)
{
    static const UBYTE v[] = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 24, 25, 27, 30, 31, 32, 47, 48, 54, 55, 56, 57, 58, 60, 61 }; UWORD i, f = SysBase->AttnFlags; ULONG *t;
    if (!(f & AFF_68010)) return 5; Supervisor((APTR)get010); if (f & AFF_68040) Supervisor((APTR)get040); if (f & 0x80) Supervisor((APTR)get060);
    printf("attn %04x vbr %08lx cacr %08lx tc %04lx urp %08lx srp %08lx itt %08lx %08lx dtt %08lx %08lx pcr %08lx buscr %08lx\n", f, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10]);
    printf("CacheControl %08lx, ex_MMULock %08lx, trap code %08lx, SysStk %08lx..%08lx\n", CacheControl(0, 0), ((ULONG *)SysBase)[0x274 / 4], *(ULONG *)((UBYTE *)SysBase + 0x130), (ULONG)SysBase->SysStkLower, (ULONG)SysBase->SysStkUpper); t = (ULONG *)r[0];
    for (i = 0; i < sizeof(v); i++) { printf("%3d %08lx", v[i], t[v[i]]); who(t[v[i]]); printf("\n"); }
    { static const WORD l[] = { 30, 150, 156, 628, 634, 640, 646, 762, 768, 54, 60, 66 }; for (i = 0; i < sizeof(l) / 2; i++) { ULONG a = *(ULONG *)((UBYTE *)SysBase - l[i] + 2); printf("exec -%d %08lx", l[i], a); who(a); printf("\n"); } } return 0;
}
