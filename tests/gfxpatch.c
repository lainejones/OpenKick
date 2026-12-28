/* SPDX-License-Identifier: MPL-2.0 */
/* gfxpatch [[-]NAME...]: puts the calls of src/graphics that are done into the running graphics.library, all, the ones named or (-) all but those, and stays until the next reset. For tests under 3.1 */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <graphics/view.h>
#include <dos/dosextens.h>
#include <graphics/gfxbase.h>
#include <hardware/intbits.h>
#include <hardware/cia.h>
#include <exec/execbase.h>
#include <stdio.h>
#include <string.h>
#include "../src/graphics/calls.h"
#define X(n, o) extern void g_##n(void);
CALLS
#undef X
/* a call of the CIA resource; the NDK's macros for it do not compile with this gcc */
#define CIA(res, off, d, a) ({ register LONG _d0 __asm("d0") = (d); register APTR _a1 __asm("a1") = (a); register APTR _a6 __asm("a6") = (res); __asm volatile ("jsr %c4(%%a6)" : "+r" (_d0), "+r" (_a1) : "r" (_a6), "r" (_d0), "i" (off) : "d1", "a0", "cc", "memory"); _d0; })
/* those that need our own frame interrupt (WaitTOF, ChangeVPBitMap), or free and look up what 3.1 made before (nodes, sprite data) */
static BOOL needs(WORD o) { static const WORD n[] = { 0x10e, 0x3ae, 0x294, 0x29a, 0x2a0, 0x2be, 0x3fc, 0x408, 0 }; int i; for (i = 0; n[i]; i++) if (n[i] == o) return TRUE; return FALSE; }
extern void g_blitint(void), g_beamint(void);
int main(int argc, char **argv)
{
    static const struct { char *name; WORD off; void (*f)(void); } c[] = {
#define X(n, o) { #n, o, g_##n },
        CALLS { 0 } };
    struct Process *me = (struct Process *)FindTask(0); struct Library *g = OpenLibrary("graphics.library", 39); struct IntuitionBase *IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); int i, k, n = 0;
    BOOL but = argc > 1 && *argv[1] == '-'; if (but) argv[1]++;       /* -NAME NAME...: all except these */
    if (!g || !me->pr_CLI) return 20;
    Forbid();
    for (i = 0; c[i].name; i++) { for (k = 1; k < argc && strcmp(argv[k], c[i].name); k++) ; if (argc > 1 && (k == argc) != but || needs(c[i].off)) continue; if (argc > 1 && !but && TOGETHER(c[i].off)) { printf("%s: only with all the others\n", c[i].name); continue; } SetFunction(g, -c[i].off, (APTR)c[i].f); n++; }
    if (argc == 1 || but) { struct GfxBase *b = (struct GfxBase *)g; Disable(); b->bltsrv.is_Code = g_blitint; b->bltsrv.is_Data = b; CIA(b->cia, -12, CIAICRB_ALRM, &b->timsrv); b->timsrv.is_Code = g_beamint; b->timsrv.is_Data = b; CIA(b->cia, -6, CIAICRB_ALRM, &b->timsrv); CIA(b->cia, -18, CIAICRF_ALRM, 0);     /* the resource has a copy of the address */ SysBase->IntVects[INTB_BLIT].iv_Code = g_blitint; SysBase->IntVects[INTB_BLIT].iv_Data = b; Enable(); }
    /* the copper lists that 3.1 made are not freed by our calls: they are left, intuition makes new ones */
    if (argc == 1 || but) { struct View *v = ((struct GfxBase *)g)->ActiView; struct ViewPort *p; if (v) { for (p = v->ViewPort; p; p = p->Next) p->DspIns = p->SprIns = p->ClrIns = NULL; v->LOFCprList = v->SHFCprList = NULL; } }
    Permit(); if ((argc == 1 || but) && IntuitionBase) RemakeDisplay();
    ((struct CommandLineInterface *)BADDR(me->pr_CLI))->cli_Module = 0;     /* the shell must not unload us */
    printf("%d calls are ours\n", n); return 0;
}
