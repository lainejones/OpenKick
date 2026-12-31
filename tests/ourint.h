/* SPDX-License-Identifier: MPL-2.0 */
/* our intuition calls beside 3.1's in one machine: setup() makes a base of our own. For scrcmp and wincmp; include it after the proto headers */
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase; struct Library *LayersBase;
unsigned long __stack = 40000;
#include <exec/semaphores.h>
#include <intuition/classes.h>
#include <intuition/imageclass.h>
#include <devices/timer.h>
#include <proto/utility.h>
struct Library *UtilityBase;
#include "../src/intuition/calls.h"
#define X(n, o) extern void i_##n(void);
CALLS
#undef X
struct ours { struct IntuitionBase pub; struct GfxBase *gfx; struct Library *utility; struct timeval dblclick; const char *sysreq; struct MinList classes;
    struct Library *layers; struct SignalSemaphore lock; struct List pubs; struct PubScreenNode *defpub; ULONG monitor; UWORD pubmodes; struct Preferences prefs; Class *gadgets; void *in; struct Library *keymap; struct MsgPort *wbport; void *ptr; UBYTE running, pad; UBYTE set[256]; };     /* as in intuition.h */
static struct IntuitionBase *rom, *ours;
static void stop(void) { printf("a call that is not ours\n"); }
#define CALL(f) { register struct ours *a6 __asm("a6") = b; __asm volatile ("jsr _" f : : "r" (a6) : "d0", "d1", "a0", "a1", "cc", "memory"); }
static void setup(void)
{
    static const struct { WORD off; void (*f)(void); } c[] = {
#define X(n, o) { o, i_##n },
        CALLS { 0 } };
#undef X
    UBYTE *m = AllocMem(1500 + sizeof(struct ours), MEMF_PUBLIC | MEMF_CLEAR); struct ours *b = (struct ours *)(m + 1500); int i;
    rom = IntuitionBase; ours = (struct IntuitionBase *)b; for (i = 6; i < 1500; i += 6) { *(UWORD *)((UBYTE *)b - i) = 0x4ef9; *(APTR *)((UBYTE *)b - i + 2) = stop; } for (i = 0; c[i].off; i++) *(APTR *)((UBYTE *)b - c[i].off + 2) = c[i].f; CacheClearU();
    b->pub.LibNode = rom->LibNode; b->gfx = GfxBase; b->utility = UtilityBase; b->layers = LayersBase; b->keymap = OpenLibrary((STRPTR)"keymap.library", 37); b->in = AllocMem(4000, MEMF_PUBLIC | MEMF_CLEAR); CALL("i_classes") CALL("i_screens") GetPrefs(&b->prefs, sizeof(b->prefs)); b->dblclick = *(struct timeval *)&b->prefs.DoubleClick; b->pub.ViewLord.DxOffset = rom->ViewLord.DxOffset; b->pub.ViewLord.DyOffset = rom->ViewLord.DyOffset; IntuitionBase = ours;
}
static void tick(void) { WaitTOF(); if (ours) { struct ours *b = (struct ours *)ours; CALL("i_tick") } }
