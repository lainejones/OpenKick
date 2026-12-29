/* SPDX-License-Identifier: MPL-2.0 */
/* sysio: which input and output a command gets from System() and Execute(), given, not given and given as 0 */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <stdlib.h>
#include <string.h>
struct Got { struct Task *t; BPTR in, out, ce; ULONG win; LONG inter, back; ULONG type[2]; };
static const UWORD put[] = { 0x16c0, 0x4e75 };
static struct Got r; static BPTR mi, mo, gi, go;
static const char *who(BPTR f, ULONG type) { return !f ? "0" : f == mi && f == mo ? "mine" : f == mi ? "my input" : f == mo ? "my output" : f == gi ? "given in" : f == go ? "given out" : type ? "own, with handler" : "own, NIL:"; }
static void one(const char *what, const char *name, struct TagItem *tags, LONG execute, BPTR ei, BPTR eo)
{
    char cmd[140]; LONG e; ULONG s; Printf("%-44s ", (ULONG)what); Flush(Output()); SetSignal(0, SIGBREAKF_CTRL_E); { ULONG a[2]; a[0] = (ULONG)name; a[1] = (ULONG)&r; RawDoFmt("%s %lx", a, (void (*)())put, cmd); }
    memset(&r.in, 0, sizeof(r) - 4); e = execute ? Execute(cmd, ei, eo) : SystemTagList(cmd, tags); s = 0; if (!execute || e) { UWORD i; for (i = 0; i < 100 && !(s = SetSignal(0, 0) & SIGBREAKF_CTRL_E); i++) Delay(1); }
    Printf("%2ld ", e); if (s) Printf("in %s, out %s, error %s, interactive %ld, background %ld", (ULONG)who(r.in, r.type[0]), (ULONG)who(r.out, r.type[1]), (ULONG)who(r.ce, 1), r.inter, r.back); PutStr("\n"); Flush(Output());
}
int main(int argc, char **argv)
{
    char name[100]; r.t = FindTask(0); mi = Input(); mo = Output(); if (!GetProgramName(name, 100)) return 20;
    if (argc > 1) {
        struct Got *g = (APTR)strtoul(argv[1], 0, 16); struct Process *p = (APTR)FindTask(0); struct CommandLineInterface *c = Cli();
        g->in = mi; g->out = mo; g->ce = p->pr_CES; g->type[0] = mi ? (ULONG)((struct FileHandle *)BADDR(mi))->fh_Type : 0; g->type[1] = mo ? (ULONG)((struct FileHandle *)BADDR(mo))->fh_Type : 0; g->inter = c->cli_Interactive; g->back = c->cli_Background; Signal(g->t, SIGBREAKF_CTRL_E); return 0;
    }
#define O(n) go = Open("NIL:", MODE_NEWFILE)
#define I(n) gi = Open("NIL:", MODE_OLDFILE)
#define T(...) { struct TagItem t[] = { __VA_ARGS__, { TAG_DONE } }
    one("System, no tags", name, 0, 0, 0, 0);
    I(); T({ SYS_Input, gi }); one("System, SYS_Input", name, t, 0, 0, 0); } Close(gi); gi = 0;
    O(); T({ SYS_Output, go }); one("System, SYS_Output", name, t, 0, 0, 0); } 
    I(); T({ SYS_Input, gi }, { SYS_Output, go }); one("System, both", name, t, 0, 0, 0); } 
    T({ SYS_Input, 0 }, { SYS_Output, 0 }); one("System, both 0", name, t, 0, 0, 0); }
    T({ SYS_Input, 0 }, { SYS_Output, go }); one("System, SYS_Input 0, SYS_Output", name, t, 0, 0, 0); }
    T({ SYS_Input, gi }, { SYS_Output, 0 }); one("System, SYS_Input, SYS_Output 0", name, t, 0, 0, 0); }
    T({ SYS_UserShell, 1 }); one("System, SYS_UserShell", name, t, 0, 0, 0); }
    T({ SYS_UserShell, 1 }, { SYS_Output, 0 }); one("System, SYS_UserShell, SYS_Output 0", name, t, 0, 0, 0); }
    one("Execute 0 0", name, 0, 1, 0, 0); one("Execute 0 out", name, 0, 1, 0, go); one("Execute in 0", name, 0, 1, gi, 0);
    T({ SYS_Asynch, 1 }, { SYS_Input, gi }, { SYS_Output, go }); one("System, asynch, both", name, t, 0, 0, 0); } Delay(20);
    I(); T({ SYS_Asynch, 1 }, { SYS_Input, gi }, { SYS_Output, 0 }); one("System, asynch, SYS_Output 0", name, t, 0, 0, 0); } Delay(20);
    O(); T({ SYS_Asynch, 1 }, { SYS_Input, 0 }, { SYS_Output, go }); one("System, asynch, SYS_Input 0", name, t, 0, 0, 0); } Delay(20);
    T({ SYS_Asynch, 1 }, { SYS_Input, 0 }, { SYS_Output, 0 }); one("System, asynch, both 0", name, t, 0, 0, 0); } Delay(20);
    PutStr("end\n"); Flush(mo);
    if ((go = Open("Test:async", MODE_NEWFILE))) {      /* last: the caller's handles are closed by it. The second case not with both ROMs' own ones left */
        char cmd[140]; ULONG a[2]; LONG e; struct TagItem t[] = { { SYS_Asynch, 1 }, { TAG_DONE } }; a[0] = (ULONG)name; a[1] = (ULONG)&r; RawDoFmt("%s %lx", a, (void (*)())put, cmd); SetSignal(0, SIGBREAKF_CTRL_E);
        e = SystemTagList(cmd, t); Delay(50); FPrintf(go, "asynch without: %ld in %s, out %s\n", e, (ULONG)who(r.in, r.type[0]), (ULONG)who(r.out, r.type[1])); Close(go); Delay(100000);
    }
    return 0;
}
