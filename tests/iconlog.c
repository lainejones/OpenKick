/* SPDX-License-Identifier: MPL-2.0 */
/* iconlog: counts the calls of icon.library's vectors (-30 .. -138) from now on and keeps the registers of the first ones; "iconlog show" prints them.
   Stays in memory. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
#define KEEP 60
struct Call { ULONG lvo, d0, a[4], ret; UBYTE text[36]; };
struct Log { struct MsgPort p; ULONG n[24], calls; struct Call c[KEEP]; UWORD code[24][12]; char name[8]; };
/* d0/a0-a3 are on the stack in this order */
void note(ULONG lvo, ULONG *r, struct Log *g)
{
    struct Call *c; int i; const UBYTE *s;
    g->n[lvo]++; if (g->calls >= KEEP) return;
    c = &g->c[g->calls++]; c->lvo = lvo; c->d0 = r[0]; for (i = 0; i < 4; i++) c->a[i] = r[3 + i]; c->ret = r[8];
    s = (const UBYTE *)r[3]; if (TypeOfMem((APTR)s) || (ULONG)s >= 0xF80000) for (i = 0; i < 35; i++) { UBYTE x = s[i]; if (!x) break; c->text[i] = x; if (x < 32 || x > 126) c->text[i] = '.'; }
}
__asm("  .text\n  .globl _stub\n_stub:\n"
      "  movem.l d0-d1/a0-a3/a6,-(sp)\n"           /* after it: d0 d1 .. ; we hand out d0 d1 pad a0.. */
      "  move.l 28(sp),d1\n"                       /* number, put there by the vector */
      "  move.l 32(sp),a1\n"
      "  move.l a1,-(sp)\n  pea 4(sp)\n  move.l d1,-(sp)\n  bsr _note1\n  lea 12(sp),sp\n"
      "  movem.l (sp)+,d0-d1/a0-a3/a6\n  addq.l #8,sp\n  rts\n");
extern void stub(void);
void note1(ULONG lvo, ULONG *r, struct Log *g) { ULONG q[9]; q[0] = r[0]; q[3] = r[2]; q[4] = r[3]; q[5] = r[4]; q[6] = r[5]; q[8] = r[10]; note(lvo, q, g); }
int main(int argc, char **argv)
{
    struct Library *l = OpenLibrary("icon.library", 0); struct Log *g = (struct Log *)FindPort("iconlog"); int i, j;
    if (argc > 1) {
        if (!g) return 5;
        for (i = 4; i < 23; i++) printf("-%d: %ld  ", (i + 1) * 6, g->n[i]);
        puts(""); for (i = 0; i < g->calls; i++) { struct Call *c = &g->c[i]; printf("-%ld d0 %lx a0 %lx a1 %lx a2 %lx a3 %lx from %lx \"%s\"\n", (c->lvo + 1) * 6, c->d0, c->a[0], c->a[1], c->a[2], c->a[3], c->ret, c->text); }
        return 0;
    }
    if (g || !l || !(g = AllocMem(sizeof(*g), MEMF_PUBLIC | MEMF_CLEAR))) return 10;
    strcpy(g->name, "iconlog"); g->p.mp_Node.ln_Name = g->name;
    for (i = 4; i < 23; i++) {      /* old vector, log, number on the stack; the code of this program stays loaded (run it with Resident or as here: it never ends) */
        UWORD *c = g->code[i]; APTR old;
        j = 0; c[j++] = 0x4879; *(ULONG *)(c + j) = 0; j += 2;     /* pea old */
        c[j++] = 0x4879; *(ULONG *)(c + j) = (ULONG)g; j += 2;     /* pea g */
        c[j++] = 0x4878; c[j++] = i;                               /* pea i */
        c[j++] = 0x4ef9; *(ULONG *)(c + j) = (ULONG)stub;          /* jmp stub */
        Forbid(); old = SetFunction(l, -(i + 1) * 6, (APTR)c); *(APTR *)(c + 1) = old; CacheClearU(); Permit();
    }
    AddPort(&g->p); Wait(0); return 0;
}
