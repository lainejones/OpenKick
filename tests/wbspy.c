/* SPDX-License-Identifier: MPL-2.0 */
/* wbspy LOAD FILE | ON | SHOW | LOOK | PIC FILE: LOAD puts a library file in before the ROM's is made; ON logs every call into workbench.library through its table, with registers and caller; the patches stay until the reset.
 * SHOW prints them. LOOK prints what can be seen of the Workbench from outside: process, screen, windows, gadgets, menus, public ports */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <dos/dosextens.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <workbench/startup.h>
#include <stdio.h>
#include <string.h>
#define MAX 200
struct rec { UWORD off; LONG r[15]; APTR from; char task[32]; };
struct keep { struct Library *base; LONG count; APTR old[40]; UWORD code[40][10]; struct rec recs[MAX]; };
static struct keep *k;
/* the patched entry: push the offset, then into the logger of the first program run (memory is kept) */
extern UBYTE stub[], stub_end[], stub_keep[];
__asm__("	.text\n	.balign 4\n	.globl _stub,_stub_end,_stub_keep\n"
"_stub:	movem.l d0-d7/a0-a6,-(sp)\n	move.l _stub_keep(pc),a2\n	move.l 60(sp),d7\n"          /* d7: number */
"	move.l 4.w,a6\n	jsr -132(a6)\n"
"	move.l 4(a2),d0\n	cmp.l #200,d0\n	bcc.s 3f\n	addq.l #1,4(a2)\n	mulu.w #98,d0\n	lea 968(a2),a3\n	add.l d0,a3\n	move.w d7,(a3)+\n"
"	move.l sp,a0\n	moveq #14,d1\n1:	move.l (a0)+,(a3)+\n	dbf d1,1b\n	move.l 64(sp),(a3)+\n"
"	move.l 276(a6),a0\n	move.l 10(a0),a0\n	moveq #30,d1\n2:	move.b (a0)+,(a3)+\n	dbeq d1,2b\n"
"3:	jsr -138(a6)\n	add.w d7,d7\n	add.w d7,d7\n	move.l 8(a2,d7.w),60(sp)\n	movem.l (sp)+,d0-d7/a0-a6\n	rts\n"
"	.balign 4\n_stub_keep:	.long 0\n_stub_end:\n");
static const char *names[] = { "-6 Open", "-12 Close", "-18 Expunge", "-24", "-30 UpdateWorkbench", "-36 private1", "-42 private2", "-48 AddAppWindow", "-54 RemoveAppWindow", "-60 AddAppIcon", "-66 RemoveAppIcon", "-72 AddAppMenuItem", "-78 RemoveAppMenuItem", "-84 private3", "-90 WBInfo", "-96", "-102", "-108", "-114", "-120" };
static void str(ULONG a) { UBYTE *p = (UBYTE *)a; int i; if (a < 0x1000 || a > 0x7ffffff || !TypeOfMem((APTR)a)) return; for (i = 0; i < 24 && p[i] >= 32 && p[i] < 127; i++) ; if (i > 1 && !p[i]) printf(" '%s'", p); }
static void gad(struct Gadget *g) { for (; g; g = g->NextGadget) { printf("    gadget %d,%d %dx%d flags %04x act %04x type %04x id %d\n", g->LeftEdge, g->TopEdge, g->Width, g->Height, g->Flags, g->Activation, g->GadgetType, g->GadgetID); if (((g->GadgetType & 0xf) == 3 || ((g->GadgetType & 0xf) == 5 && (g->GadgetID == 1 || g->GadgetID == 2))) && g->SpecialInfo) { struct PropInfo *q = g->SpecialInfo; printf("     knob pot %d,%d body %d,%d\n", q->HorizPot, q->VertPot, q->HorizBody, q->VertBody); } } }
static void menu(struct Menu *m)
{
    struct MenuItem *i, *s;
    for (; m; m = m->NextMenu) {
        printf("   menu '%s' %d,%d %dx%d flags %x\n", m->MenuName, m->LeftEdge, m->TopEdge, m->Width, m->Height, m->Flags);
        for (i = m->FirstItem; i; i = i->NextItem) {
            printf("     %d,%d %dx%d flags %04x mx %lx key %c '%s'\n", i->LeftEdge, i->TopEdge, i->Width, i->Height, i->Flags, i->MutualExclude, i->Command > 32 ? i->Command : '-', i->Flags & ITEMTEXT ? (char *)((struct IntuiText *)i->ItemFill)->IText : "(image)");
            for (s = i->SubItem; s; s = s->NextItem) printf("        sub %d,%d %dx%d flags %04x mx %lx key %c '%s'\n", s->LeftEdge, s->TopEdge, s->Width, s->Height, s->Flags, s->MutualExclude, s->Command > 32 ? s->Command : '-', s->Flags & ITEMTEXT ? (char *)((struct IntuiText *)s->ItemFill)->IText : "(image)");
        }
    }
}
static void proc(struct Task *t)
{
    struct Process *p = (struct Process *)t; struct CommandLineInterface *c;
    if (!strstr(t->tc_Node.ln_Name, "orkbench") && !strstr(t->tc_Node.ln_Name, "ResetWB") && !strstr(t->tc_Node.ln_Name, "IPrefs") && !strstr(t->tc_Node.ln_Name, "input.dev")) return;
    printf("task '%s' type %d pri %d stack %ld state %d wait %08lx\n", t->tc_Node.ln_Name, t->tc_Node.ln_Type, t->tc_Node.ln_Pri, (LONG)t->tc_SPUpper - (LONG)t->tc_SPLower, t->tc_State, t->tc_SigWait);
    /* what is on its stack: addresses in the ROM, and in workbench.library when that is loaded */
    { ULONG *q = (ULONG *)((ULONG)t->tc_SPReg & ~1), lib = 0; UWORD *h; struct Library *w = (struct Library *)FindName(&SysBase->LibList, "workbench.library"); int n = 0;
      if (w) lib = (ULONG)w->lib_IdString;
      printf("  stack:"); for (h = (UWORD *)q; (APTR)h < t->tc_SPUpper && n < 60; h++) { ULONG x = *(ULONG *)h; if (x & 1) continue; if (x >= 0xf80000 && x < 0x1000000) { printf(" %lx", x); n++; } else if (lib && x > lib - 0x5000 && x < lib + 0x5000) { printf(" WB%+ld", (LONG)(x - lib)); n++; } } printf("\n"); }
    if (t->tc_Node.ln_Type == NT_PROCESS) { printf("  stacksize %ld tasknum %ld cis %lx cos %lx dir %lx contask %lx windowptr %lx flags %lx homedir %lx\n", p->pr_StackSize, p->pr_TaskNum, p->pr_CIS, p->pr_COS, p->pr_CurrentDir, (LONG)p->pr_ConsoleTask, (LONG)p->pr_WindowPtr, p->pr_Flags, p->pr_HomeDir);
        if ((c = BADDR(p->pr_CLI))) printf("  cli: default stack %ld command %.*s path %lx\n", c->cli_DefaultStack * 4, *(UBYTE *)BADDR(c->cli_CommandName), (char *)BADDR(c->cli_CommandName) + 1, c->cli_CommandDir); }
}
int main(int c, char **v)
{
    struct MsgPort *mark; int i; struct Library *b;
    if (c < 2) return 20;
    if (!strcmp(v[1], "LOAD")) {
        BPTR s = LoadSeg(v[2]); UWORD *w; if (!s) return 20;
        for (w = (UWORD *)BADDR(s) + 2; ; w++) if (w[0] == 0x4afc && *(APTR *)(w + 1) == w) break;
        Forbid(); while ((b = (struct Library *)FindName(&SysBase->LibList, "workbench.library"))) { printf("taken out: %d.%d, open %d\n", b->lib_Version, b->lib_Revision, b->lib_OpenCnt); Remove(&b->lib_Node); } Permit();
        b = InitResident((struct Resident *)w, s); printf("loaded at %08lx\n", (ULONG)b); return b ? 0 : 20;
    }
    if (!strcmp(v[1], "PIC")) {         /* the front screen: width, height as words, then a byte for each pixel */
        struct Screen *s = ((struct IntuitionBase *)IntuitionBase)->FirstScreen; struct RastPort r; UBYTE *l; WORD x, y; FILE *f = fopen(v[2], "wb"); if (!f) return 20;
        l = AllocVec(s->Width + 32, MEMF_PUBLIC); fwrite(&s->Width, 2, 1, f); fwrite(&s->Height, 2, 1, f); InitRastPort(&r); r.BitMap = s->RastPort.BitMap;
        for (y = 0; y < s->Height; y++) { int p; for (x = 0; x < s->Width; x++) l[x] = 0; for (p = 0; p < r.BitMap->Depth; p++) { UBYTE *q = r.BitMap->Planes[p] + (LONG)y * r.BitMap->BytesPerRow; for (x = 0; x < s->Width; x++) if (q[x >> 3] & (0x80 >> (x & 7))) l[x] |= 1 << p; } fwrite(l, 1, s->Width, f); }
        fclose(f); return 0;
    }
    if (!strcmp(v[1], "ON")) {
        if (!(b = OpenLibrary("workbench.library", 0))) return 20;
        k = AllocVec(sizeof(*k), MEMF_PUBLIC | MEMF_CLEAR); k->base = b; { UBYTE *s = AllocVec(stub_end - stub, MEMF_PUBLIC); CopyMem(stub, s, stub_end - stub); *(struct keep **)(s + (stub_keep - stub)) = k;
        printf("version %d.%d neg %d pos %d, records at %d\n", b->lib_Version, b->lib_Revision, b->lib_NegSize, b->lib_PosSize, (int)((UBYTE *)k->recs - (UBYTE *)k)); Forbid();
        for (i = 0; i < b->lib_NegSize / 6; i++) { UWORD *w = k->code[i]; if (i == 2 || i == 3) continue; w[0] = 0x2f3c; w[1] = 0; w[2] = i; w[3] = 0x4ef9; *(APTR *)(w + 4) = s; CacheClearU(); k->old[i] = SetFunction(b, -6 * (i + 1), (APTR)w); } CacheClearU(); Permit(); }
        mark = AllocVec(sizeof(*mark) + 16, MEMF_PUBLIC | MEMF_CLEAR); mark->mp_Node.ln_Name = (char *)(mark + 1); strcpy((char *)(mark + 1), "wbspy.port"); mark->mp_Flags = PA_IGNORE; mark->mp_SigTask = (APTR)k; AddPort(mark); return 0;
    }
    if (!strcmp(v[1], "SHOW")) {
        Forbid(); mark = FindPort("wbspy.port"); Permit(); if (!mark) return 5; k = (struct keep *)mark->mp_SigTask;
        for (i = 0; i < k->count; i++) { struct rec *r = &k->recs[i]; int j; printf("%-20s by '%s' at %08lx\n  d", r->off < 20 ? names[r->off] : "?", r->task, (ULONG)r->from); for (j = 0; j < 8; j++) printf(" %lx", r->r[j]); printf("\n  a"); for (; j < 13; j++) { printf(" %lx", r->r[j]); str(r->r[j]); } printf("\n"); }
        return 0;
    }
    { struct Node *n; struct List *l; struct Screen *s; struct Window *w; ULONG lock = 0; static struct Task *ts[200]; int nt = 0;
      Forbid(); for (l = &SysBase->TaskReady, i = 0; i < 2; i++, l = &SysBase->TaskWait) for (n = l->lh_Head; n->ln_Succ; n = n->ln_Succ) if (nt < 200) ts[nt++] = (struct Task *)n; Permit();
      for (i = 0; i < nt; i++) proc(ts[i]);
      Forbid(); for (n = SysBase->PortList.lh_Head; n->ln_Succ; n = n->ln_Succ) printf("port '%s'\n", n->ln_Name); Permit();
      (void)lock; for (s = ((struct IntuitionBase *)IntuitionBase)->FirstScreen; s; s = s->NextScreen) { printf("screen '%s' %dx%d flags %x\n", s->Title, s->Width, s->Height, s->Flags);
        for (w = s->FirstWindow; w; w = w->NextWindow) { printf(" window '%s' %d,%d %dx%d min %dx%d max %dx%d flags %08lx idcmp %08lx port '%s' of '%s'\n  screen title '%s'\n", w->Title ? (char *)w->Title : "-", w->LeftEdge, w->TopEdge, w->Width, w->Height, w->MinWidth, w->MinHeight, (UWORD)w->MaxWidth, (UWORD)w->MaxHeight, w->Flags, w->IDCMPFlags, w->UserPort && w->UserPort->mp_Node.ln_Name ? w->UserPort->mp_Node.ln_Name : "", w->UserPort && w->UserPort->mp_SigTask ? ((struct Task *)w->UserPort->mp_SigTask)->tc_Node.ln_Name : "", w->ScreenTitle ? (char *)w->ScreenTitle : "");
          gad(w->FirstGadget); if (w->MenuStrip) menu(w->MenuStrip); } } }
    return 0;
}
