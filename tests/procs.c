/* SPDX-License-Identifier: MPL-2.0 */
/* procs - every process: state, what it waits for, requesters on or off, the first longs on its stack
 * that point into its own code or into the ROM (who called whom). CLI, 68020. */
#include <exec/types.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
extern struct ExecBase *SysBase;
struct S { char name[40], cmd[60]; ULONG st, wait, win, sp, num; ULONG stk[80]; } s[40];
static int n;
static void take(struct List *l)
{
    struct Node *t;
    for (t = l->lh_Head; t->ln_Succ && n < 40; t = t->ln_Succ) {
        struct Process *p = (struct Process *)t; struct S *q = &s[n]; int i;
        if (t->ln_Type != NT_PROCESS) continue;
        strncpy(q->name, t->ln_Name ? t->ln_Name : "", 39);
        q->st = p->pr_Task.tc_State; q->wait = p->pr_Task.tc_SigWait; q->win = (ULONG)p->pr_WindowPtr;
        q->sp = (ULONG)p->pr_Task.tc_SPReg; q->num = p->pr_TaskNum;
        if (p->pr_CLI) { UBYTE *b = BADDR(((struct CommandLineInterface *)BADDR(p->pr_CLI))->cli_CommandName);
            if (b) { i = b[0] < 59 ? b[0] : 59; memcpy(q->cmd, b + 1, i); } }
        for (i = 0; i < 80 && q->sp + 4 * i < (ULONG)p->pr_Task.tc_SPUpper; i++) q->stk[i] = ((ULONG *)q->sp)[i];
        n++;
    }
}
int main(void)
{
    int i, k;
    Disable(); take(&SysBase->TaskReady); take(&SysBase->TaskWait); Enable();
    for (i = 0; i < n; i++) {
        printf("%-22s cli %ld %-34s st %ld wait %08lx win %08lx\n", s[i].name, s[i].num, s[i].cmd, s[i].st, s[i].wait, s[i].win);
        if (strstr(s[i].cmd, "PrismNet")) { for (k = 0; k < 80; k++) if ((s[i].stk[k] >> 16) >= 0xf8 && (s[i].stk[k] >> 16) <= 0xff) printf(" %06lx", s[i].stk[k]); printf("\n"); }
    }
    return 0;
}
