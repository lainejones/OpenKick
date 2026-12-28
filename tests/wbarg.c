/* SPDX-License-Identifier: MPL-2.0 */
/* wbarg: started from Workbench it notes what it was given (message, arguments, process) in Test:arg-NAME.txt */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <stdio.h>
#include <string.h>
int main(int c, char **v)
{
    struct WBStartup *m = (struct WBStartup *)v; struct Process *p = (struct Process *)FindTask(NULL); char n[256], o[64]; FILE *f; int i;
    if (c) return 0;
    sprintf(o, "Test:arg-%.20s.txt", p->pr_Task.tc_Node.ln_Name); for (i = 5; o[i]; i++) if (o[i] == ':' || o[i] == '/') o[i] = '_'; f = fopen(o, "a"); if (!f) return 0; { struct DateStamp d; DateStamp(&d); fprintf(f, "time %ld\n", d.ds_Minute % 10 * 3000 + d.ds_Tick); }
    fprintf(f, "task '%s' pri %d stack %ld stacksize %ld cli %lx cis %lx cos %lx contask %d windowptr %lx flags %lx home %d tasknum %ld path? segs %d\n", p->pr_Task.tc_Node.ln_Name, p->pr_Task.tc_Node.ln_Pri, (LONG)p->pr_Task.tc_SPUpper - (LONG)p->pr_Task.tc_SPLower, p->pr_StackSize, p->pr_CLI, p->pr_CIS, p->pr_COS, p->pr_ConsoleTask != 0, (LONG)p->pr_WindowPtr, p->pr_Flags, p->pr_HomeDir != 0, p->pr_TaskNum, ((LONG *)BADDR(p->pr_SegList))[3] == m->sm_Segment);
    fprintf(f, "message len %d type %d pri %d name %lx reply '%s' process %d segment %d args %ld toolwindow '%s'\n", m->sm_Message.mn_Length, m->sm_Message.mn_Node.ln_Type, m->sm_Message.mn_Node.ln_Pri, (LONG)m->sm_Message.mn_Node.ln_Name, m->sm_Message.mn_ReplyPort && m->sm_Message.mn_ReplyPort->mp_SigTask ? ((struct Task *)m->sm_Message.mn_ReplyPort->mp_SigTask)->tc_Node.ln_Name : "-", m->sm_Process == &p->pr_MsgPort, m->sm_Segment != 0, m->sm_NumArgs, m->sm_ToolWindow ? m->sm_ToolWindow : "(null)");
    if (p->pr_CurrentDir && NameFromLock(p->pr_CurrentDir, n, 256)) fprintf(f, "current '%s' same lock as arg 0: %d\n", n, p->pr_CurrentDir == m->sm_ArgList[0].wa_Lock);
    if (p->pr_HomeDir && NameFromLock(p->pr_HomeDir, n, 256)) fprintf(f, "home '%s'\n", n);
    for (i = 0; i < m->sm_NumArgs; i++) { strcpy(n, "(no lock)"); if (m->sm_ArgList[i].wa_Lock) NameFromLock(m->sm_ArgList[i].wa_Lock, n, 256); fprintf(f, "arg %d '%s' '%s' access %ld\n", i, n, m->sm_ArgList[i].wa_Name, m->sm_ArgList[i].wa_Lock ? ((struct FileLock *)BADDR(m->sm_ArgList[i].wa_Lock))->fl_Access : 0); }
    fclose(f); if (strstr(p->pr_Task.tc_Node.ln_Name, "slow")) Delay(strstr(p->pr_Task.tc_Node.ln_Name, "never") ? 5000 : 1500);
    return 0;
}
