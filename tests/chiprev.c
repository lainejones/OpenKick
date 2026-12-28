/* SPDX-License-Identifier: MPL-2.0 */
/* what graphics.library says about the chips and the display, for tests/straptest.py */
#include <stdio.h>
#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
struct GfxBase *GfxBase; struct IntuitionBase *IntuitionBase;
int main(void)
{
    struct Screen *s; ULONG f = 0; GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); s = LockPubScreen("Workbench"); if (s) { f = GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH); }
    printf("chips %02x want %02x display %02x beam %d rows %d vblank %d mode8000 %lx superhires-ham %lx doubled %lx ehb %lx/%lx screen %dx%d depth %ld monitor %s\n", GfxBase->ChipRevBits0, GfxBase->WantChips, GfxBase->DisplayFlags, GfxBase->current_tot_rows, GfxBase->NormalDisplayRows, (*(struct ExecBase **)4)->VBlankFrequency, ModeNotAvailable(0x8000), ModeNotAvailable(0x8820), ModeNotAvailable(8), ModeNotAvailable(0x80), ModeNotAvailable(0x8080), s ? s->Width : 0, s ? s->Height : 0, f, GfxBase->default_monitor->ms_Node.xln_Name);
    if (s) UnlockPubScreen(NULL, s); return 0;
}
