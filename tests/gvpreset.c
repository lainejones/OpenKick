/* SPDX-License-Identifier: MPL-2.0 */
/* gvpreset GO | SHOW: what is left of a GVP A530's ROM mapping after a reset? GO copies the running ROM to $980000 with one unused long changed, shows it at
 * $F80000 and restarts. ColdCapture brings the ROM back to us before it looks at memory and boards: we look, configure the two boards by hand, look again,
 * switch the mapping off and on, leave notes all over chip RAM and restart once more. SHOW prints the notes. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <libraries/configvars.h>
#include <proto/exec.h>
#include <proto/expansion.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
struct ExpansionBase *ExpansionBase;
extern UBYTE st[], st_sig[], st_reset[], st_end[];
#define MAGIC 0x47565052
__asm__(
"	.text\n	.even\n	.globl _st,_st_sig,_st_reset,_st_end\n"
"_st:	ori.w #0x0700,sr\n	move.w #0x00FF,0xDFF180\n	lea 9f(pc),a0\n	move.l #0x47565052,(a0)\n	move.l _st_sig(pc),a1\n"
"	move.l #0x0808,d0\n	movec d0,cacr\n"
"	move.l (a1),4(a0)\n"                                            /* 1: right after the reset */
"	move.w 0xE80000,8(a0)\n	move.w 0xE80002,10(a0)\n"
"	move.b #0x00,0xE8004A\n	move.b #0x20,0xE80048\n	nop\n"          /* 8 MB at $200000 */
"	move.l (a1),12(a0)\n"
"	move.w 0xE80000,16(a0)\n	move.w 0xE80002,18(a0)\n"
"	move.b #0x90,0xE8004A\n	move.b #0xE9,0xE80048\n	nop\n"          /* the SCSI board at $E90000 */
"	move.l (a1),20(a0)\n"                                           /* 2: boards there, BANK not touched */
"	move.l a1,d1\n	sub.l #0x600000,d1\n	move.l d1,a2\n	move.l (a2),24(a0)\n"   /* the copy itself */
"	move.w #0x0E,0xE90068\n	nop\n	move.l (a1),28(a0)\n"           /* 3: on */
"	move.w #0,0xE90068\n	nop\n	move.l (a1),32(a0)\n"             /* 4: off */
"	lea 0x980000,a2\n	lea 0xF80000,a3\n	moveq #0,d1\n	move.l #0x20000,d2\n"
"1:	move.l (a2)+,d0\n	cmp.l (a3)+,d0\n	beq.s 2f\n	addq.l #1,d1\n2:	subq.l #1,d2\n	bne.s 1b\n	move.l d1,36(a0)\n"     /* longs that changed: 1 is right */
"	lea 0x28000,a2\n3:	move.l a0,a3\n	move.l a2,a4\n	moveq #15,d0\n4:	move.l (a3)+,(a4)+\n	dbf d0,4b\n	add.l #0x8000,a2\n	cmp.l #0x1F8000,a2\n	bcs.s 3b\n"
"	move.w #0x0F80,0xDFF180\n	move.l _st_reset(pc),a0\n	jmp (a0)\n"
"	.balign 4\n_st_sig:	.long 0\n_st_reset:	.long 0\n9:	.space 64\n_st_end:\n");
static const UWORD re[10] = { 0x41F9, 0x0100, 0x0000, 0x91E8, 0xFFEC, 0x2068, 0x0004, 0x5588, 0x4E70, 0x4ED0 };
int main(int c, char **v)
{
    ULONG i, *p, *sig = 0, reset = 0; UBYTE *m; UWORD s, *w; struct ConfigDev *cd;
    if (c > 1 && !strcmp(v[1], "SHOW")) {
        for (i = 0x28000; i < 0x1F8000; i += 0x8000) if (*(p = (ULONG *)i) == MAGIC) {
            printf("notes at %06x\n1 after the reset:      %08x (e80000: %08x)\n  memory configured:    %08x (e80000: %08x)\n2 both configured:      %08x\n  the copy itself:      %08x\n3 BANK = 0E:            %08x\n4 BANK = 0:             %08x\nlongs that differ: %u\n", i, p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9]);
            return 0;
        }
        printf("no notes\n"); return 5;
    }
    for (p = (ULONG *)0xF90000; p < (ULONG *)0xFFFF00; p++) if (p[0] == p[1] && p[1] == p[2] && p[2] == p[3] && p[3] == p[4] && p[4] == p[5] && p[5] == p[6] && p[6] == p[7] && (p[0] == 0 || p[0] == ~0U)) { sig = p + 4; break; }
    for (w = (UWORD *)0xF80000; w < (UWORD *)0xF88000; w++) if (!memcmp(w, re, sizeof re)) reset = (ULONG)w;
    ExpansionBase = (struct ExpansionBase *)OpenLibrary("expansion.library", 0);
    cd = FindConfigDev(0, 2017, 11);
    printf("unused long at %08x, restart code at %08x, board at %08x\n", (ULONG)sig, reset, cd ? (ULONG)cd->cd_BoardAddr : 0);
    if (!sig || !reset || !cd || (ULONG)cd->cd_BoardAddr != 0xE90000) return 10;
    if (c < 2 || strcmp(v[1], "GO")) return 0;
    if (!AllocAbs(0x80000, (APTR)0x980000)) { printf("the top 512 KB are in use\n"); return 10; }
    if (!(m = AllocMem(1024, MEMF_CHIP | MEMF_CLEAR))) return 20;
    CopyMemQuick((APTR)0xF80000, (APTR)0x980000, 0x80000);
    *(ULONG *)((ULONG)sig - 0x600000) = 0xC0DE1234;
    memcpy(m, st, st_end - st);
    *(ULONG *)(m + (st_sig - st)) = (ULONG)sig; *(ULONG *)(m + (st_reset - st)) = reset;
    printf("restarting\n"); fflush(stdout);
    Delay(250);
    Disable();
    SysBase->ColdCapture = (APTR)m;
    SysBase->ChkSum = 0;
    for (s = 0, w = &SysBase->SoftVer; w < &SysBase->ChkSum; w++) s += *w;
    SysBase->ChkSum = ~s;
    CacheClearU();
    *(volatile UWORD *)0xE90068 = 0x0E;
    ColdReboot();
    return 0;
}
