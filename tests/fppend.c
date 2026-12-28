/* SPDX-License-Identifier: MPL-2.0 */
/* fppend - an emulated FPU instruction with its exception switched on: which of the instructions behind it takes the trap, and where?
 * log 0 with DZ, then fnop | fmove fp0,fp1 | fadd | fmove.l fpsr,d0 | nothing (fmove.l #0,fpcr) */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <exec/execbase.h>
extern ULONG runop(UWORD *, ULONG *), trappc, hasfpu; extern void optrap();
void put_string(char *s) {} void put_number(ULONG n) {}
int main(void)
{
    static UWORD c[24]; ULONG r[9]; int k, n; static const UWORD next[5][2] = { { 0xF280, 0 }, { 0xF200, 0x0080 }, { 0xF200, 0x00A2 }, { 0xF200, 0xA800 }, { 0x4E71, 0x4E71 } };
    static char *name[] = { "fnop", "fmove fp0,fp1", "fadd fp0,fp1", "fmove.l fpsr,d0", "nop" };
    APTR old = FindTask(0)->tc_TrapCode;
    hasfpu = 1; FindTask(0)->tc_TrapCode = (APTR)optrap;
    for (k = 0; k < 5; k++) {
        ULONG v; n = 0;
        c[n++] = 0xF23C; c[n++] = 0x9000; c[n++] = 0; c[n++] = 0x400;
        c[n++] = 0xF23C; c[n++] = 0x4414; c[n++] = 0; c[n++] = 0;
        c[n++] = next[k][0]; c[n++] = next[k][1];
        c[n++] = 0xF23C; c[n++] = 0x9000; c[n++] = 0; c[n++] = 0; c[n++] = 0x4E75;
        CacheClearU(); memset(r, 0, sizeof r); trappc = 0;
        v = runop(c, r); __asm volatile(".word 0xF23C,0x9000,0,0");
        printf("log 0, then %-16s: trap %ld at +%ld, d0 %08lx\n", name[k], v, v ? (long)(trappc - (ULONG)c) : 0L, r[0]);
    }
    FindTask(0)->tc_TrapCode = old;
    return 0;
}
