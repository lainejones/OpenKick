/* SPDX-License-Identifier: MPL-2.0 */
/* firstcli [LATER] - what the process that runs this has in pr_Flags, and the list of CLIs. From the Startup-Sequence: the first process. LATER: only the list, each entry looked for among exec's tasks. */
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
static int alive(struct Task *t)
{
    struct Node *n; int r = t == SysBase->ThisTask;
    Disable();
    for (n = SysBase->TaskReady.lh_Head; n->ln_Succ; n = n->ln_Succ) r |= n == (struct Node *)t;
    for (n = SysBase->TaskWait.lh_Head; n->ln_Succ; n = n->ln_Succ) r |= n == (struct Node *)t;
    Enable();
    return r;
}
int main(int argc, char **argv)
{
    struct Process *me = (struct Process *)FindTask(0); ULONG *a = BADDR(DOSBase->dl_Root->rn_TaskArray), i;
    if (argc < 2) printf("number %ld flags %08lx cli %s\n", me->pr_TaskNum, me->pr_Flags, me->pr_CLI ? "yes" : "no");
    for (i = 1; i <= a[0]; i++) if (a[i]) printf("%ld: %s\n", i, alive((struct Task *)(a[i] - sizeof(struct Task))) ? "a process" : "NOT THERE ANY MORE");
    return 0;
}
