/* SPDX-License-Identifier: MPL-2.0 */
#define PROCS
#include "cmd.h"
COMMAND("changetaskpri", "PRI=PRIORITY/A/N,PROCESS/K/N")
static LONG start(struct Cmd *b)
{
    LONG pri = NUM(0); struct Process *p = b->me;
    if (pri < -128 || pri > 127) { PutStr("Priority out of range (-128 to +127)\n"); return FAIL; }
    Forbid();
    if (b->a[1]) p = FindCliProc(NUM(1));
    if (p) SetTaskPri(&p->pr_Task, pri);
    Permit();
    return p ? 0 : NOPROC(NUM(1));
}
