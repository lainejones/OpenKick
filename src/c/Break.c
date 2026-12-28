/* SPDX-License-Identifier: MPL-2.0 */
#define PROCS
#include "cmd.h"
COMMAND("break", "PROCESS/A/N,ALL/S,C/S,D/S,E/S,F/S")
static LONG start(struct Cmd *b)
{
    LONG i, mask = b->a[1] ? 15 : 0; struct Process *p;
    for (i = 0; i < 4; i++) if (b->a[2 + i]) mask |= 1 << i;
    Forbid();
    if ((p = FindCliProc(NUM(0)))) Signal(&p->pr_Task, (mask ? mask : 1) << SIGBREAKB_CTRL_C);
    Permit();
    return p ? 0 : NOPROC(NUM(0));
}
