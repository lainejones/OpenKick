/* SPDX-License-Identifier: MPL-2.0 */
/* swprobe - from outside: how does exec keep the FPU of a task that waits? Vectors, flags, and what lies at tc_SPReg.
 * A child loads fp0-fp7 with marks (when there is an FPU) and D/A registers with others, then waits. */
#include <stdio.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include <dos/dostags.h>
static struct Task *kid; static volatile LONG use;
static void child(void)
{
    kid = FindTask(0);
    if (use) __asm volatile(".chip 68040\n fmove.l #0x1111,fp0\n fmove.l #0x2222,fp1\n fmove.l #0x7777,fp7\n .chip 68020\n" ::: "cc");
    Wait(SIGBREAKF_CTRL_C);
}
int main(int argc, char **argv)
{
    int k, r; UWORD at = SysBase->AttnFlags;
    printf("AttnFlags $%04x\n", at);
    for (k = -36; k >= -60; k -= 6) { UWORD *p = (UWORD *)((char *)SysBase + k); UWORD *t = *(UWORD **)(p + 1); printf("%d: %04x -> %08lx\n", k, p[0], (ULONG)t); }
    for (r = 0; r < 2; r++) {
        if (r && !(at & (AFF_68881 | AFF_FPU40))) break;
        use = r; kid = 0;
        CreateNewProcTags(NP_Entry, (ULONG)child, NP_Name, (ULONG)"swkid", NP_StackSize, 8192, TAG_END);
        Delay(10);
        if (kid) { ULONG *s = kid->tc_SPReg; printf("%s: sp %08lx upper %08lx flags %02x\n", r ? "used FPU" : "no FPU use", (ULONG)s, (ULONG)kid->tc_SPUpper, kid->tc_Flags);
            for (k = 0; k < 64; k++) printf("%08lx%s", s[k], k % 8 == 7 ? "\n" : " "); Signal(kid, SIGBREAKF_CTRL_C); Delay(5); }
    }
    return 0;
}
