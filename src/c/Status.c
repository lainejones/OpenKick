/* SPDX-License-Identifier: MPL-2.0 */
#define PROCS
#include "cmd.h"
COMMAND("status", "PROCESS/N,FULL/S,TCB/S,CLI=ALL/S,COM=COMMAND/K")
static LONG start(struct Cmd *b)
{
    LONG n = b->a[0] ? NUM(0) : 1, last = b->a[0] ? n : MaxCli(), found = 0;
    for (; n <= last; n++) {
        struct Process *p; char name[256]; LONG stack = 0, pri = 0, gv = 0, loaded = 0, i;
        Forbid();
        if ((p = n > 0 ? FindCliProc(n) : NULL)) {
            struct CommandLineInterface *c = BADDR(p->pr_CLI); UBYTE *s = BADDR(c->cli_CommandName);
            for (i = 0; s && i < s[0]; i++) name[i] = s[i + 1];
            name[s ? s[0] : 0] = 0; loaded = c->cli_Module && name[0]; gv = p->pr_GlobVec ? *(LONG *)p->pr_GlobVec : 0; stack = c->cli_DefaultStack * 4; pri = p->pr_Task.tc_Node.ln_Pri;
        }
        Permit();
        if (!p) { if (b->a[0]) return NOPROC(n); continue; }
        if (b->a[4]) { if (loaded && c_same(name, STR(4))) { say("%2ld\n", n); found = 1; } continue; }
        found = 1;
        say("Process %2ld: ", n);
        if (b->a[1] || b->a[2]) say("stk %5ld, gv %3ld, pri %3ld ", stack, gv, pri);
        if (b->a[1] || !b->a[2]) say(loaded ? "Loaded as command: %s" : "No command loaded", name);
        PutStr("\n");
    }
    return found ? 0 : 5;
}
