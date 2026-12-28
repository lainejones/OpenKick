/* SPDX-License-Identifier: MPL-2.0 */
/* iconlist - what icon.library does with a FreeList: empty, made with NewList, and by GetIcon; sizes of what it takes. For any machine with icons in SYS: */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
void call(APTR base, LONG lvo, ULONG *r);
static struct Library *l;
static ULONG go(int lvo, APTR a0, APTR a1, APTR a2) { ULONG r[16]; memset(r, 0, sizeof(r)); r[8] = (ULONG)a0; r[9] = (ULONG)a1; r[10] = (ULONG)a2; call(l, -lvo, r); return r[0]; }
static ULONG defob(int t) { ULONG r[16]; memset(r, 0, sizeof(r)); r[0] = t; call(l, -120, r); return r[0]; }
static void hex(const char *s, APTR p) { UWORD *w = p; int i; printf("%s:", s); for (i = 0; i < 8; i++) printf(" %04x", w[i]); puts(""); }
static void walk(struct FreeList *f)
{
    struct Node *n; int i, k = 0;
    if (!f->fl_MemList.lh_Head) { puts("  no list"); return; }
    for (n = f->fl_MemList.lh_Head; n && n->ln_Succ && k < 5; n = n->ln_Succ, k++) { struct MemList *m = (struct MemList *)n; printf("  %d entries type %d pri %d:", m->ml_NumEntries, n->ln_Type, n->ln_Pri); for (i = 0; i < m->ml_NumEntries && i < 12; i++) printf(" %lx+%ld", (ULONG)m->ml_ME[i].me_Addr, m->ml_ME[i].me_Length); puts(""); }
}
int main(void)
{
    static struct { struct DiskObject d; struct FreeList f; UWORD pad[8]; } o; struct FreeList f; int i; struct DiskObject *d; const char *names[] = { "SYS:Prefs", "SYS:System", "SYS:Disk" };
    l = OpenLibrary("icon.library", 0); printf("%s", (char *)l->lib_IdString);
    memset(&f, 0, sizeof(f)); for (i = 0; i < 3; i++) { APTR m = AllocMem(24, 0); printf("add %lx: %ld ", (ULONG)m, go(72, &f, m, (APTR)24)); hex("list", &f); } walk(&f);
    for (i = 0; i < 4; i++) {
        memset(&o, 0, sizeof(o)); if (i & 1) { o.f.fl_MemList.lh_Head = (struct Node *)&o.f.fl_MemList.lh_Tail; o.f.fl_MemList.lh_TailPred = (struct Node *)&o.f.fl_MemList.lh_Head; }
        hex(i & 1 ? "GetIcon, NewList" : "GetIcon, zeros", &o.f); printf("  %ld ", go(42, (APTR)names[i / 2], &o.d, &o.f)); hex("after", &o.f); walk(&o.f); printf("  drawer %lx render %lx tooltypes %lx\n", (ULONG)o.d.do_DrawerData, (ULONG)o.d.do_Gadget.GadgetRender, (ULONG)o.d.do_ToolTypes);
        go(54, &o.f, 0, 0); hex("  freed", &o.f);
    }
    for (i = 0; i < 3; i++) if ((d = (struct DiskObject *)go(78, (APTR)names[i], 0, 0))) { printf("object %lx, drawer %lx ", (ULONG)d, (ULONG)d->do_DrawerData); hex("list", d + 1); walk((struct FreeList *)(d + 1));
        if (d->do_DrawerData) { UWORD *w = (UWORD *)d->do_DrawerData; int j, k = 0; for (j = 31; j < 236; j++) if (w[j]) k++; printf("  words not 0 behind the 62 bytes: %d\n", k); for (j = 0; j < 236; j++) if (w[j]) printf("  +%d %04x", j * 2, w[j]); puts(""); } go(90, d, 0, 0); }
    { ULONG a = AvailMem(0), b; d = (struct DiskObject *)go(78, 0, 0, 0); b = AvailMem(0); printf("an empty object takes %ld\n", a - b); hex("list", d + 1); go(90, d, 0, 0); printf("given back %ld\n", AvailMem(0) - b); }
    for (i = 1; i < 6; i++) if ((d = (struct DiskObject *)defob(i))) { UWORD *w = (UWORD *)d->do_DrawerData; int j; printf("default %d ", i); hex("list", d + 1); walk((struct FreeList *)(d + 1)); if (w) { printf(" at %lx", (ULONG)w); for (j = 31; j < 236; j++) if (w[j]) printf("  +%d %04x", j * 2, w[j]); puts(""); } go(90, d, 0, 0); }
    return 0;
}
