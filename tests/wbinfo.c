/* SPDX-License-Identifier: MPL-2.0 */
/* wbinfo LOCK NAME [none]: WBInfo() from a program: when it returns, what it returns, and who has the window. The window is closed by the test's mouse */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
struct IntuitionBase *IntuitionBase; struct Library *WorkbenchBase;
static ULONG info(BPTR l, char *n, struct Screen *s) { register ULONG r __asm("d0"); register BPTR a __asm("a0") = l; register char *b __asm("a1") = n; register struct Screen *c __asm("a2") = s; register struct Library *w __asm("a6") = WorkbenchBase; __asm volatile("jsr a6@(-90:W)" : "=r"(r), "+r"(a), "+r"(b) : "r"(c), "r"(w) : "d1", "cc", "memory"); return r; }
int main(int c, char **v)
{
    struct DateStamp a, b; struct Screen *s; BPTR l; ULONG r; if (c < 3) return 20;
    IntuitionBase = (void *)OpenLibrary("intuition.library", 37); WorkbenchBase = OpenLibrary("workbench.library", 0); l = Lock(v[1], ACCESS_READ); s = LockPubScreen("Workbench"); if (c > 3) s = NULL;
    DateStamp(&a); r = info(l, v[2], s); DateStamp(&b);
    printf("WBInfo(%s, %s) = %ld after %ld ticks, IoErr %ld, open count %d\n", v[1], v[2], (long)r, (long)((b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick), (long)IoErr(), WorkbenchBase->lib_OpenCnt); fflush(stdout);
    if (s) UnlockPubScreen(NULL, s); if (l) UnLock(l); CloseLibrary(WorkbenchBase); CloseLibrary((void *)IntuitionBase); return 0;
}
