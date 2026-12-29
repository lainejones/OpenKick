/* SPDX-License-Identifier: MPL-2.0 */
/* inherit: pr_WindowPtr (no requesters) and other fields that a new process has from the one that starts it: CreateNewProc, System() waiting and not, RunCommand, CreateProc, Execute */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static volatile ULONG got[4]; static struct Task *me;
static void look(void)
{
    struct Process *p = (struct Process *)FindTask(0); got[0] = (ULONG)p->pr_WindowPtr; got[1] = (ULONG)p->pr_ConsoleTask; got[2] = (ULONG)p->pr_FileSystemTask; got[3] = p->pr_Flags | p->pr_Task.tc_Node.ln_Pri << 24; Signal(me, SIGBREAKF_CTRL_E);
}
__asm("	.text\n	.even\n	.long 16\n_seg: .long 0\n_segcode: jmp _look\n"); extern ULONG seg[];
static void say(const char *s) { static struct Process *p; p = (APTR)me; printf("%-34s window %s, console %s, file system %s, flags+pri %08lx\n", s, got[0] == 0xffffffff ? "-1" : got[0] == 0 ? "0" : got[0] == 0x1234 ? "1234" : "other", got[1] == (ULONG)p->pr_ConsoleTask ? "same" : got[1] ? "other" : "0", got[2] == (ULONG)p->pr_FileSystemTask ? "same" : got[2] ? "other" : "0", got[3]); }
int main(int argc, char **argv)
{
    static const ULONG w[] = { 0, 0xffffffff }; UWORD i, k; APTR old; struct Process *p; char cmd[160], name[100];
    if (argc > 1) {         /* as a command: the caller's fields by address */
        ULONG a = strtoul(argv[1], 0, 16); struct { struct Task *t; ULONG g[4]; } *r = (APTR)a; p = (struct Process *)FindTask(0); r->g[0] = (ULONG)p->pr_WindowPtr; r->g[1] = (ULONG)p->pr_ConsoleTask; r->g[2] = (ULONG)p->pr_FileSystemTask; r->g[3] = p->pr_Flags | p->pr_Task.tc_Node.ln_Pri << 24; Signal(r->t, SIGBREAKF_CTRL_E); return 0;
    }
    me = FindTask(0); p = (APTR)me; old = p->pr_WindowPtr; if (!GetProgramName(name, 100)) return 20;
    for (i = 0; i < 2; i++) {
        static struct { struct Task *t; ULONG g[4]; } r; r.t = me; p->pr_WindowPtr = (APTR)w[i]; printf("-- parent's window %s\n", i ? "-1" : "0"); SetSignal(0, SIGBREAKF_CTRL_E);
        for (k = 0; k < 2; k++) { char c2[60]; LONG e; sprintf(c2, "Status >T:st%d FULL", k); e = SystemTags(c2, k ? SYS_Asynch : TAG_IGNORE, TRUE, NP_StackSize, 12000, NP_Name, (ULONG)"other name", NP_Priority, 3, k ? SYS_Input : TAG_IGNORE, k ? Open("NIL:", MODE_OLDFILE) : 0, k ? SYS_Output : TAG_IGNORE, k ? Open("NIL:", MODE_NEWFILE) : 0, TAG_DONE); Delay(50);
            printf("stack, name, priority given, %s: %ld\n", k ? "asynch" : "waits", e); fflush(stdout); sprintf(c2, "Type T:st%d", k); SystemTags(c2, TAG_DONE); }
        if (CreateNewProcTags(NP_Entry, (ULONG)look, NP_Name, (ULONG)"x", TAG_DONE)) { Wait(SIGBREAKF_CTRL_E); say("CreateNewProc"); }
        if (CreateNewProcTags(NP_Entry, (ULONG)look, NP_Name, (ULONG)"x", NP_Cli, TRUE, TAG_DONE)) { Wait(SIGBREAKF_CTRL_E); say("CreateNewProc, NP_Cli"); }
        if (CreateNewProcTags(NP_Entry, (ULONG)look, NP_Name, (ULONG)"x", NP_WindowPtr, 0x1234, TAG_DONE)) { Wait(SIGBREAKF_CTRL_E); say("CreateNewProc, NP_WindowPtr"); }
        if (CreateProc("x", 0, MKBADDR(seg), 4000)) { Wait(SIGBREAKF_CTRL_E); say("CreateProc"); }
        for (k = 0; k < 5; k++) {
            static const char *n[] = { "System, waits", "System, SYS_Asynch", "System, SYS_Asynch, UserShell", "System, SYS_Asynch, NP_WindowPtr", "Execute \"Run\"" }; LONG e; BPTR in = k && k < 4 ? Open("NIL:", MODE_OLDFILE) : 0, out = k && k < 4 ? Open("NIL:", MODE_NEWFILE) : 0;
            sprintf(cmd, "%s%s %lx", k == 4 ? "Run >NIL: " : "", name, (ULONG)&r); memset(&r.g, 0x55, 16);
            e = k == 4 ? !Execute(cmd, 0, Output()) : k == 0 ? SystemTags(cmd, TAG_DONE) : k == 1 ? SystemTags(cmd, SYS_Asynch, TRUE, SYS_Input, in, SYS_Output, out, TAG_DONE) : k == 2 ? SystemTags(cmd, SYS_Asynch, TRUE, SYS_UserShell, TRUE, SYS_Input, in, SYS_Output, out, TAG_DONE) : SystemTags(cmd, SYS_Asynch, TRUE, NP_WindowPtr, 0x1234, SYS_Input, in, SYS_Output, out, TAG_DONE);
            if (e) { printf("%s: error %ld\n", n[k], e); continue; } Wait(SIGBREAKF_CTRL_E); memcpy((void *)got, r.g, 16); say(n[k]);
        }
    }
    p->pr_WindowPtr = old; printf("end\n"); return 0;
}
