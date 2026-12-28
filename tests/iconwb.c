/* SPDX-License-Identifier: MPL-2.0 */
/* iconwb: what icon.library tells the Workbench when a program saves or deletes icons. UpdateWorkbench is watched with SetFunction() while the calls run */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <workbench/workbench.h>
#include <stdio.h>
struct Library *IconBase; static struct Task *me; static int n; static struct { char name[40], dir[80]; ULONG act; UWORD count, mode; } seen[16];
#define R(r) __asm(#r)
static void watch(register const char *name R(a0), register BPTR lock R(a1), register ULONG act R(d0), register struct Library *wb R(a6))
{
    int k; if (FindTask(NULL) != me || n > 15) return;
    for (k = 0; k < 39 && name && name[k]; k++) seen[n].name[k] = name[k]; if (lock) NameFromLock(lock, seen[n].dir, 80); seen[n].act = act; seen[n].count = wb->lib_OpenCnt; seen[n].mode = lock ? ((struct FileLock *)BADDR(lock))->fl_Access + 3 : 0; n++;
}
static void show(const char *what, LONG ok) { int k; LONG e = IoErr(); printf("%-34s %s ioerr %ld:", what, ok ? "yes" : "no", ok ? 0 : e); for (k = 0; k < n; k++) printf(" [%s in %s action %ld mode %d]", seen[k].name, seen[k].dir, seen[k].act, seen[k].mode); printf(n ? "\n" : " nothing\n"); for (k = 0; k < 16; k++) { int j; char *p = (char *)&seen[k]; for (j = 0; j < sizeof(seen[k]); j++) p[j] = 0; } n = 0; }
int main(void)
{
    struct Library *w = OpenLibrary("workbench.library", 0); struct DiskObject *o; APTR old; BPTR d, l; UWORD c; if (!w || !(IconBase = OpenLibrary("icon.library", 0))) return 20;
    me = FindTask(NULL); o = GetDefDiskObject(WBPROJECT); l = CreateDir("T:iw"); UnLock(l); l = CreateDir("T:iw/draw"); UnLock(l); c = w->lib_OpenCnt; Forbid(); old = SetFunction(w, -30, (APTR)watch); Permit();
    show("Put T:iw/one", PutDiskObject("T:iw/one", o)); show("Put T:iw/one again", PutDiskObject("T:iw/one", o)); show("Put T:iw/draw", PutDiskObject("T:iw/draw", o)); show("Put T:iw/draw/in", PutDiskObject("T:iw/draw/in", o));
    d = CurrentDir(Lock("T:iw", ACCESS_READ)); show("Put relative", PutDiskObject("rel", o)); show("Put Disk", PutDiskObject("T:disk", o)); show("Put into a missing drawer", PutDiskObject("T:nothere/x", o)); show("Delete relative", DeleteDiskObject("rel"));
    show("Delete missing", DeleteDiskObject("rel")); show("Delete T:iw/draw/in", DeleteDiskObject("T:iw/draw/in")); show("Delete /disk", DeleteDiskObject("/disk")); l = CurrentDir(d); UnLock(l);
    show("PutDefDiskObject", PutDefDiskObject(o)); show("Put empty name", PutDiskObject("", o));
    Forbid(); SetFunction(w, -30, old); Permit(); printf("open count %d -> %d\n", c, w->lib_OpenCnt); FreeDiskObject(o); CloseLibrary(IconBase); CloseLibrary(w); return 0;
}
