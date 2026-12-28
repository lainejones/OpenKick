// SPDX-License-Identifier: MPL-2.0
/* bootmark TEXT - append a line to DH0:OpenKick/boot.log and flush the file system, so that it is there after a hang. Always returns 0. */
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#define LOG "DH0:OpenKick/boot.log"
int main(int c, char **v)
{
    char s[160]; struct DateStamp d; BPTR f; struct Process *me = (struct Process *)FindTask(NULL); APTR w = me->pr_WindowPtr;
    char *t = c > 1 ? v[1] : "?";
    me->pr_WindowPtr = (APTR)-1; DateStamp(&d);
    if (!strcmp(t, "NEW")) { if ((f = Open(LOG, MODE_OLDFILE))) { LONG n; Seek(f, 0, OFFSET_END); n = Seek(f, 0, OFFSET_BEGINNING); Close(f); if (n > 20000) { DeleteFile(LOG ".old"); Rename(LOG, LOG ".old"); } } t = "--- start"; }
    sprintf(s, "%ld %02ld:%02ld:%02ld.%02ld exec %ld.%ld %.80s\n", (long)d.ds_Days, (long)(d.ds_Minute / 60), (long)(d.ds_Minute % 60), (long)(d.ds_Tick / 50), (long)(d.ds_Tick % 50 * 2), (long)SysBase->LibNode.lib_Version, (long)SysBase->LibNode.lib_Revision, t);
    if ((f = Open(LOG, MODE_READWRITE))) { struct MsgPort *p = ((struct FileHandle *)BADDR(f))->fh_Type; Seek(f, 0, OFFSET_END); Write(f, s, strlen(s)); Close(f); if (p) DoPkt(p, ACTION_FLUSH, 0, 0, 0, 0, 0); }
    me->pr_WindowPtr = w; return 0;
}
