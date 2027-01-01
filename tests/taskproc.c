/* SPDX-License-Identifier: MPL-2.0 */
/* taskproc: what a process gets that a process made, and one that a plain task made, and that both can look for files that are not there. Test:taskproc.txt */
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
static FILE *f; static volatile LONG stage, done;  static LONG err[6]; static ULONG fst, con, cd, home, hnd, cin, cout, cli, shp, flg, grp; static LONG viatask;
static void make(void);
static void kid(void)
{
    char b[256]; BPTR h; struct Process *t = (APTR)FindTask(NULL); 
    fst = (ULONG)t->pr_FileSystemTask; con = (ULONG)t->pr_ConsoleTask; cd = t->pr_CurrentDir; home = t->pr_HomeDir; hnd = t->pr_Arguments; cin = t->pr_CIS; cout = t->pr_COS; cli = t->pr_CLI; shp = (ULONG)t->pr_ShellPrivate; flg = t->pr_Flags; grp = t->pr_TaskNum;
    stage = 1; h = Open("SYS:g/nothere", MODE_OLDFILE); err[0] = IoErr(); if (h) Close(h);
    stage = 2; h = Open("nothere", MODE_OLDFILE); err[1] = IoErr(); if (h) Close(h);
    stage = 3; h = Open("LOCALE:Help/nothere", MODE_OLDFILE); err[2] = IoErr(); if (h) Close(h);
    stage = 4; err[3] = GetVar("AmigaGuide/Path", b, 256, GVF_GLOBAL_ONLY);
    stage = 5; h = Open("NOVOLUME:x", MODE_OLDFILE); err[4] = IoErr(); if (h) Close(h);
    stage = 6; Forbid(); done = 1;
}
static void make(void) { CreateNewProcTags(NP_Entry, (ULONG)kid, NP_Name, (ULONG)"kid", NP_StackSize, 8192, NP_WindowPtr, -1, NP_CopyVars, FALSE, TAG_DONE); }
static void tsk(void) { make(); Forbid(); viatask = 2; }
static UBYTE st[8192];
int main(int c, char **v)
{
    LONG i, r; if (!(f = fopen("Test:taskproc.txt", "w"))) return 20;
    for (r = 0; r < 2; r++) {
        done = stage = 0; for (i = 0; i < 6; i++) err[i] = -1;
        if (!r) make(); else { static struct Task t; t.tc_Node.ln_Type = NT_TASK; t.tc_Node.ln_Name = "tsk"; t.tc_SPLower = st; t.tc_SPUpper = st + 8192; t.tc_SPReg = st + 8192; t.tc_MemEntry.lh_Head = (APTR)&t.tc_MemEntry.lh_Tail; t.tc_MemEntry.lh_TailPred = (APTR)&t.tc_MemEntry.lh_Head; AddTask(&t, tsk, 0); }
        for (i = 0; i < 400 && !done; i++) Delay(1);
        fprintf(f, "%s: stage %ld errors %ld %ld %ld %ld %ld\n   fs %s con %s dir %s home %s in %s out %s cli %lx flags %lx num %ld\n", r ? "from a task" : "from a process", stage, err[0], err[1], err[2], err[3], err[4], fst ? fst == (ULONG)DOSBase->dl_Root->rn_BootProc ? "boot" : "other" : "0", con ? "set" : "0", cd ? "set" : "0", home ? "set" : "0", cin ? "set" : "0", cout ? "set" : "0", cli, flg, grp); fflush(f);
    }
    fclose(f); return 0;
}
