/* SPDX-License-Identifier: MPL-2.0 */
/* gvpbank HEX [HEX ...]: what does $F80000 show with this value in the BANK register ($68) of a GVP A530? For each value: interrupts and caches off, from
 * chip RAM, write it, read four longs of the ROM, write 0 again. Then looks which 512 KB of memory has those longs. Run GvpCpuCtrl FASTROM first: the copy
 * at $980000 is told apart by one changed long. Can hang the machine. */
#include <exec/types.h>
#include <exec/memory.h>
#include <libraries/configvars.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct ExpansionBase *ExpansionBase;
extern UBYTE go[], go_end[];
ULONG call(void *code, ULONG *arg);
__asm__(
"	.text\n	.even\n	.globl _go,_go_end,_call\n"
"_call:	move.l a5,-(sp)\n	move.l a6,-(sp)\n	move.l 12(sp),a5\n	move.l 16(sp),a1\n	move.l 4.w,a6\n	jsr -30(a6)\n	move.l (sp)+,a6\n	move.l (sp)+,a5\n	rts\n"
/* a1: 0 board, 4 value, 8.. results */
"_go:	move.w #0x2700,sr\n	movec cacr,d1\n	move.l d1,-(sp)\n	move.l #0x0808,d0\n	movec d0,cacr\n"
"	move.l (a1),a0\n	move.w 6(a1),0x68(a0)\n	nop\n"
"	move.l 0xF80000,8(a1)\n	move.l 0xF80004,12(a1)\n	move.l 0xFC0000,16(a1)\n	move.l 0xFC0004,20(a1)\n	nop\n"
"	move.w 0x68(a0),d0\n	move.w d0,26(a1)\n"
"	move.w #0,0x68(a0)\n	nop\n	move.l 0xFC0000,28(a1)\n"
"	move.l (sp)+,d1\n	or.l #0x0808,d1\n	movec d1,cacr\n	rte\n_go_end:\n");
int main(int c, char **v)
{
    struct ConfigDev *cd;
    ULONG *a, i, m, old;
    UBYTE *code;
    volatile ULONG *mark = (volatile ULONG *)0x9C0000;
    ExpansionBase = (struct ExpansionBase *)OpenLibrary("expansion.library", 0);
    cd = FindConfigDev(0, 2017, 11);
    if (!cd || c < 2) { printf("no GVP board, or no value\n"); return 10; }
    code = AllocMem(4096, MEMF_CHIP | MEMF_CLEAR);
    if (!code) return 20;
    memcpy(code, go, go_end - go); a = (ULONG *)(code + 2048);
    CacheClearU();
    for (i = 1; i < (ULONG)c; i++) {
        memset(a, 0, 64); a[0] = (ULONG)cd->cd_BoardAddr; a[1] = strtoul(v[i], 0, 16);
        Disable(); old = *mark; *mark = 0xC0DE1234; CacheClearU();
        call(code, a);
        *mark = old; CacheClearU(); Enable();
        printf("%02x: %08x %08x %08x %08x, reads %04x, after: %08x =", a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
        if (a[4] == 0xC0DE1234) printf(" COPY AT 980000");
        else for (m = 0; m < 0xA00000; m += 0x80000) if (*(volatile ULONG *)(m + 0x40000) == a[4] && *(volatile ULONG *)(m + 0x40004) == a[5] && *(volatile ULONG *)(m + 4) == a[3]) printf(" %06x", m);
        printf("%s\n", a[4] == a[7] ? " ROM" : ""); fflush(stdout);
    }
    FreeMem(code, 4096); CloseLibrary((struct Library *)ExpansionBase);
    return 0;
}
