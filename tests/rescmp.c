/* SPDX-License-Identifier: MPL-2.0 */
/* rescmp: what misc.resource, potgo.resource and filesystem.resource look like and answer. The addresses are left out, so that two ROMs can be compared */
#include <exec/exec.h>
#include <exec/resident.h>
#include <resources/filesysres.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
static long call(APTR base, long off, long d0, long d1, long a1)
{
    register long r0 __asm("d0") = d0; register long r1 __asm("d1") = d1; register long ra __asm("a1") = a1; register APTR a6 __asm("a6") = base; register APTR a0 __asm("a0") = (char *)base + off;
    __asm volatile("jsr (a0)" : "+r"(r0), "+r"(r1), "+r"(ra), "+r"(a0) : "r"(a6) : "cc", "memory"); return r0;
}
static const char *s(const char *p) { static char b[4][80]; static int n; int i = 0; if (!p) return "(none)"; n = (n + 1) & 3; while (*p && i < 78) { if (*p >= ' ') b[n][i++] = *p; p++; } b[n][i] = 0; return b[n]; }
static void show(const char *name)
{
    struct Resident *t = FindResident((STRPTR)name); struct Library *l = OpenResource((STRPTR)name);
    printf("== %s\n", name);
    if (t) printf(" tag flags %02x version %d type %d pri %d name \"%s\" id \"%s\" init %d\n", t->rt_Flags, t->rt_Version, t->rt_Type, t->rt_Pri, s(t->rt_Name), s(t->rt_IdString), t->rt_Init != 0);
    if (!l) { printf(" not there\n"); return; }
    printf(" node type %d pri %d name \"%s\"\n", l->lib_Node.ln_Type, l->lib_Node.ln_Pri, s(l->lib_Node.ln_Name));
}
static void lib(struct Library *l)
{
    int i; printf(" flags %02x neg %u pos %u version %u.%u id \"%s\" open %u sum %d\n", l->lib_Flags, l->lib_NegSize, l->lib_PosSize, l->lib_Version, l->lib_Revision, s(l->lib_IdString), l->lib_OpenCnt, l->lib_Sum != 0);
    for (i = sizeof(*l); i < l->lib_PosSize; i += 2) if (*(APTR *)((char *)l + i) == SysBase) { printf(" ExecBase"); i += 2; } else printf(" %04x", *(UWORD *)((char *)l + i)); printf("\n");
}
int main(void)
{
    struct Library *l; struct FileSysResource *f; int i; static char *me = "rescmp", *you = "other"; UWORD *dff = (UWORD *)0xdff000;
    show("misc.resource"); if ((l = OpenResource("misc.resource"))) {
        lib(l);
        for (i = 0; i < 4; i++) { char *o = (char *)call(l, -6, i, 0, (long)me); printf(" unit %d: %s", i, s(o)); o = (char *)call(l, -6, i, 0, (long)you); printf(", again: %s", s(o)); if (o == me) { call(l, -12, i, 0, (long)me); o = (char *)call(l, -6, i, 0, (long)you); printf(", freed: %s", s(o)); if (!o) call(l, -12, i, 0, (long)you); } printf("\n"); }
        call(l, -12, 1, 0, 0); printf(" free twice: %s\n", s((char *)call(l, -6, 1, 0, (long)me))); call(l, -12, 1, 0, 0); lib(l);
    }
    show("potgo.resource"); if ((l = OpenResource("potgo.resource"))) {
        long a, b; UWORD had; lib(l); had = *(UWORD *)((char *)l + sizeof(*l));
        a = call(l, -6, 0xffff, 0, 0); printf(" all bits: %04lx d0 %08lx", a & 0xffff, a); b = call(l, -6, 0xffff, 0, 0); printf(", again %08lx\n", b);
        call(l, -18, 0x5555, 0, 0); lib(l);
        call(l, -18, 0xffff, a, 0); lib(l); Delay(1); printf(" potinp %04x\n", dff[0x16 / 2] & 0x5500);
        call(l, -18, 0, a & 0x0a00, 0); lib(l); call(l, -18, 1, 0, 0); lib(l); call(l, -18, 0, a, 0);
        call(l, -12, a, 0, 0); lib(l); for (i = 0; i < 16; i++) { a = call(l, -6, 1L << i, 0, 0); printf(" %x:%lx", i, a); if (a) call(l, -12, a, 0, 0); } printf("\n");
        a = call(l, -6, 0xffff0000, 0, 0); printf(" upper half %08lx\n", a); a = call(l, -6, 0xffff5003, 0, 0); printf(" with garbage %08lx\n", a); call(l, -12, a, 0, 0); lib(l);
    }
    show("FileSystem.resource"); if ((f = OpenResource("FileSystem.resource"))) {
        struct FileSysEntry *e; printf(" creator \"%s\" list type %d\n", s(f->fsr_Creator), f->fsr_FileSysEntries.lh_Type);
        for (e = (APTR)f->fsr_FileSysEntries.lh_Head; e->fse_Node.ln_Succ; e = (APTR)e->fse_Node.ln_Succ) {
            ULONG *q = (ULONG *)&e->fse_Type; int k;                  /* the fields that fse_PatchFlags does not name are not there */
            printf(" entry type %d pri %d name \"%s\" dos %08lx version %08lx patch %08lx", e->fse_Node.ln_Type, e->fse_Node.ln_Pri, s(e->fse_Node.ln_Name), e->fse_DosType, e->fse_Version, e->fse_PatchFlags);
            for (k = 0; k < 9; k++) if (e->fse_PatchFlags & 1L << k) printf(" field %d: %08lx", k, q[k]); printf("\n");
        }
    }
    printf("ended\n"); return 0;
}
