/* SPDX-License-Identifier: MPL-2.0 */
/* gfxlook: what the start of graphics.library left behind: base, vectors, fonts, execbase's fields about the display, monitors. For two ROMs side by side */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <exec/execbase.h>
#include <exec/resident.h>
#include <graphics/gfxbase.h>
#include <graphics/monitor.h>
#include <graphics/text.h>
#include <graphics/copper.h>
#include <stdio.h>
#include <string.h>
#include "../src/graphics/calls.h"
struct GfxBase *GfxBase;
static const char *node(const struct Node *n) { return n->ln_Name ? n->ln_Name : "-"; }
int main(void)
{
    static const UWORD known[] = { 6, 12, 18, 24,
#define X(n, o) o,
        CALLS
#undef X
        0 }; struct ExecBase *S = *(struct ExecBase **)4; struct GfxBase *g = GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 0); struct Library *l = (struct Library *)g; struct Resident *r = FindResident("graphics.library"); struct Node *n; int i, k; UWORD *w = (UWORD *)g;
    printf("lib %d.%d neg %d pos %d flags %x pri %d type %d name %s id %s", l->lib_Version, l->lib_Revision, l->lib_NegSize, l->lib_PosSize, l->lib_Flags, l->lib_Node.ln_Pri, l->lib_Node.ln_Type, node(&l->lib_Node), l->lib_IdString ? (char *)l->lib_IdString : "-\n");
    if (r) printf("tag flags %x version %d type %d pri %d name %s id %s", r->rt_Flags, r->rt_Version, r->rt_Type, r->rt_Pri, r->rt_Name, r->rt_IdString);
    printf("exec vblank %d power %d eclock %ld attn %x sysflags\n", S->VBlankFrequency, S->PowerSupplyFrequency, S->ex_EClockFrequency, S->AttnFlags);
    printf("unnamed:"); for (i = 6; i <= l->lib_NegSize; i += 6) { for (k = 0; known[k] && known[k] != i; k++) ; if (!known[k]) { UBYTE *j = (UBYTE *)l - i; printf(" %x%s", i, *(UWORD *)j == 0x4ef9 ? "" : "?"); } } printf("\n");
    for (i = 0; i < l->lib_PosSize / 2; i++) { if (!(i & 15)) printf("%s%03x:", i ? "\n" : "", i * 2); printf(" %04x", w[i]); } printf("\n");
    for (n = g->TextFonts.lh_Head; n->ln_Succ; n = n->ln_Succ) { struct TextFont *f = (struct TextFont *)n; struct TextFontExtension *e = (struct TextFontExtension *)f->tf_Extension; UWORD *loc = f->tf_CharLoc;
        printf("font %s type %d pri %d y %d style %x flags %x x %d base %d bold %d acc %d lo %d hi %d mod %d space %d kern %d msg %d%s\n", node(n), n->ln_Type, n->ln_Pri, f->tf_YSize, f->tf_Style, f->tf_Flags, f->tf_XSize, f->tf_Baseline, f->tf_BoldSmear, f->tf_Accessors, f->tf_LoChar, f->tf_HiChar, f->tf_Modulo, f->tf_CharSpace != 0, f->tf_CharKern != 0, f->tf_Message.mn_Length, f == g->DefaultFont ? " DEFAULT" : "");
        printf(" loc"); for (i = 0; i <= f->tf_HiChar - f->tf_LoChar + 1; i++) printf(" %x,%d", loc[2 * i], loc[2 * i + 1]); printf("\n"); if (e && (ULONG)e != 0xffffffff) printf(" ext match %x flags %x/%x backptr %d tags %d\n", e->tfe_MatchWord, e->tfe_Flags0, e->tfe_Flags1, e->tfe_BackPtr == f, e->tfe_Tags != 0); if (e && (ULONG)e != 0xffffffff && e->tfe_Tags) { struct TagItem *q; for (q = e->tfe_Tags; q->ti_Tag; q++) printf(" tag %lx %lx\n", q->ti_Tag, q->ti_Data); } }
    for (n = g->MonitorList.lh_Head; n->ln_Succ; n = n->ln_Succ) { printf("monitor %s type %d count %d\n", node(n), n->ln_Type, ((struct MonitorSpec *)n)->ms_OpenCount); w = (UWORD *)n; for (i = 0; i < (int)sizeof(struct MonitorSpec) / 2; i++) { if (!(i & 15)) printf("%s ms%02x:", i ? "\n" : "", i * 2); printf(" %04x", w[i]); } printf("\n"); }
    for (i = 0; i < 16; i++) { struct Interrupt *v = (struct Interrupt *)S->IntVects[i].iv_Node; printf("int %d node %s\n", i, v ? node(&v->is_Node) : "none"); } for (n = ((struct List *)S->IntVects[5].iv_Data)->lh_Head; n->ln_Succ; n = n->ln_Succ) printf("vblank server %s pri %d type %d\n", node(n), n->ln_Pri, n->ln_Type);
    w = (UWORD *)g->copinit; for (i = 0; i < (int)sizeof(struct copinit) / 2; i++) { if (!(i & 15)) printf("%scop %03x:", i ? "\n" : "", i * 2); printf(" %04x", w[i]); } printf("\n"); return 0;
}
