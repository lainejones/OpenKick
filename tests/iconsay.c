/* SPDX-License-Identifier: MPL-2.0 */
/* iconsay DRAWER [42] - what the running icon.library says about every icon of a drawer, one line each: by GetDiskObject, or with 42 as 3.1's Workbench
   asks. Run it under two systems and compare the lines */
#include <exec/types.h>
#include <exec/memory.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
void call(APTR base, LONG lvo, ULONG *r);
static struct Library *icon;
static LONG go(LONG lvo, APTR a0, APTR a1, APTR a2) { ULONG r[16]; memset(r, 0, sizeof(r)); r[8] = (ULONG)a0; r[9] = (ULONG)a1; r[10] = (ULONG)a2; call(icon, lvo, r); return r[0]; }
int main(int argc, char **argv)
{
    static struct FileInfoBlock fib __attribute__((aligned(4))); static struct { struct DiskObject d; struct FreeList f; } own; BPTR l; char p[200]; int wb = argc > 2; struct DateStamp a, b; LONG ticks = 0, n = 0;
    icon = OpenLibrary("icon.library", 0);
    if (!icon || argc < 2 || !(l = Lock(argv[1], SHARED_LOCK))) return 20;
    printf("icon.library %d.%d\n", icon->lib_Version, icon->lib_Revision);
    Examine(l, &fib);
    while (ExNext(l, &fib)) {
        struct DiskObject *d = &own.d; struct List *m = &own.f.fl_MemList; int len = strlen(fib.fib_FileName), i = 0; ULONG s = 0; STRPTR *t;
        if (len < 6 || strcmp(fib.fib_FileName + len - 5, ".info")) continue;
        sprintf(p, "%s%s", argv[1], fib.fib_FileName); p[strlen(p) - 5] = 0;
        DateStamp(&a);
        if (wb) { memset(&own, 0, sizeof(own)); m->lh_Head = (struct Node *)&m->lh_Tail; m->lh_TailPred = (struct Node *)&m->lh_Head; if (!go(-42, p, d, &own.f)) d = NULL; }
        else d = (struct DiskObject *)go(-78, p, 0, 0);
        DateStamp(&b); ticks += (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick; n++;
        if (!d) printf("%s no %ld\n", fib.fib_FileName, IoErr());
        else {
            if ((t = d->do_ToolTypes)) for (; *t; t++, i++) { const UBYTE *c = (const UBYTE *)*t; while (*c) s = s * 33 + *c++; }
            printf("%s type %d at %lx,%lx stack %ld tool \"%s\" types %d %lx", fib.fib_FileName, d->do_Type, d->do_CurrentX, d->do_CurrentY, d->do_StackSize, d->do_DefaultTool ? (char *)d->do_DefaultTool : "", i, s);
            if (d->do_DrawerData) { struct NewWindow *w = &d->do_DrawerData->dd_NewWindow; printf(" window %d,%d %dx%d flags %lx view %x", w->LeftEdge, w->TopEdge, w->Width, w->Height, d->do_DrawerData->dd_Flags, d->do_DrawerData->dd_ViewModes); }
            printf(" size %dx%d\n", d->do_Gadget.Width, d->do_Gadget.Height);
        }
        if (d) { if (wb) go(-54, &own.f, 0, 0); else go(-90, d, 0, 0); }
    }
    printf("%ld icons, %ld ticks\nended\n", n, ticks);
    UnLock(l); CloseLibrary(icon);
    return 0;
}
