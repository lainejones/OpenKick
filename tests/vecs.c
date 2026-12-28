/* SPDX-License-Identifier: MPL-2.0 */
/* vecs [ADDRESS] - ExecBase, its stack, the exception vectors and VBR, and 96 bytes around an address. Reads only */
#include <exec/execbase.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
static ULONG getvbr(void) { register ULONG r __asm("d0"); register struct ExecBase *a6 __asm("a6") = SysBase; __asm volatile("move.l a5,-(sp)\n lea 1f(pc),a5\n jsr -30(a6)\n bra.s 2f\n1: .word 0x4e7a,0x0801\n rte\n2: move.l (sp)+,a5" : "=d"(r) : "r"(a6) : "d1", "a0", "a1", "cc", "memory"); return r; }
int main(int argc, char **argv)
{
    ULONG *v = (ULONG *)getvbr(); int i;
    printf("ExecBase %p stack %p-%p chip end %p\nvbr %08lx", SysBase, SysBase->SysStkLower, SysBase->SysStkUpper, SysBase->MaxLocMem, (long)v); for (i = 2; i < 64; i++) printf("%s%2d %08lx", i % 6 == 2 ? "\n" : "  ", i, (long)v[i]); printf("\n");
    if (argc > 1) { UWORD *p = (UWORD *)(strtoul(argv[1], 0, 16) - 48); for (i = 0; i < 48; i++) printf("%s%04x", i % 8 ? " " : i ? "\n" : "", p[i]); printf("\n"); }
    return 0;
}
