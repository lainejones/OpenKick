/* SPDX-License-Identifier: MPL-2.0 */
/* launch exec|execin|sys|asys - starts a shell in each way, for pktshell */
#include <proto/dos.h>
#include <dos/dostags.h>
#include <dos/stdio.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <exec/memory.h>
#include <string.h>
#include <stdio.h>
int main(int c, char **v)
{
    if (c < 2) return 20;
    if (!strcmp(v[1], "exec")) Execute("Echo a", 0, Output());
    else if (!strcmp(v[1], "execin")) Execute("Echo a", Input(), Output());
    else if (!strcmp(v[1], "sys")) SystemTags("Echo a", SYS_UserShell, TRUE, TAG_END);
    else if (!strncmp(v[1], "null", 4)) {       /* the way Run does it? */
        BPTR in = Open("NIL:", MODE_OLDFILE); struct FileHandle *f = BADDR(in); static const char t[] = "Echo a b\nEcho c\n\n"; LONG r;
        f->fh_Buf = MKBADDR(AllocVec(208, MEMF_PUBLIC)); CopyMem((APTR)t, BADDR(f->fh_Buf), sizeof t - 1); f->fh_Pos = 0; f->fh_End = sizeof t - 1;
        r = SystemTags(v[1][4] == '1' ? (APTR)-1 : NULL, SYS_Input, in, SYS_Output, Output(), SYS_UserShell, TRUE, TAG_END);
        printf("returns %ld, IoErr %ld\n", r, IoErr());
    }
    else SystemTags("Echo a", SYS_UserShell, TRUE, SYS_Asynch, TRUE, SYS_Input, Open("NIL:", MODE_OLDFILE), SYS_Output, Open("NIL:", MODE_NEWFILE), TAG_END);
    return 0;
}
