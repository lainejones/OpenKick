/* SPDX-License-Identifier: MPL-2.0 */
/* dmaon: which calls switch display DMA on again that a program has switched off? WHDLoad leaves it off when a game ends */
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <graphics/gfxbase.h>
#include <graphics/sprite.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <stdio.h>
extern struct Custom __far custom;
#define hw ((volatile struct Custom *)0xdff000)
static struct Screen *s; static struct View *v; static int k;
static void step(int i)
{
    static UWORD __chip pic[8];
    switch (i) {
    case 0: WaitTOF(); WaitTOF(); WaitTOF(); break; case 1: LoadView(NULL); WaitTOF(); WaitTOF(); break; case 2: LoadView(v); WaitTOF(); WaitTOF(); break;
    case 3: MakeScreen(s); break; case 4: RethinkDisplay(); WaitTOF(); break; case 5: RemakeDisplay(); WaitTOF(); break; case 6: MrgCop(v); break;
    case 7: ScreenToFront(s); WaitTOF(); break; case 8: MoveScreen(s, 0, 10); WaitTOF(); break; case 9: { struct Screen *t = OpenScreenTags(NULL, SA_Depth, 1, TAG_END); WaitTOF(); if (t) CloseScreen(t); WaitTOF(); } break;
    case 10: { struct SimpleSprite sp; if (GetSprite(&sp, 3) >= 0) { sp.x = sp.y = 0; sp.height = 1; ChangeSprite(NULL, &sp, pic); MoveSprite(NULL, &sp, 20, 20); FreeSprite(3); } } break;
    case 11: { struct Window *w = OpenWindowTags(NULL, WA_CustomScreen, s, WA_Width, 90, WA_Height, 40, WA_Flags, WFLG_ACTIVATE, TAG_END); if (w) { SetPointer(w, pic, 1, 16, 0, 0); WaitTOF(); ClearPointer(w); CloseWindow(w); } } break;
    }
}
int main(void)
{
    static const char *name[] = { "WaitTOF", "LoadView NULL", "LoadView", "MakeScreen", "RethinkDisplay", "RemakeDisplay", "MrgCop", "ScreenToFront", "MoveScreen", "OpenScreen", "sprite", "pointer" }; static UWORD got[2][12][2]; int i;
    UWORD first = hw->dmaconr & 0x3ff; struct Screen *was = IntuitionBase->FirstScreen; s = OpenScreenTags(NULL, SA_Depth, 2, TAG_END); if (!s) return 20; WaitTOF(); WaitTOF(); v = ViewAddress(); k = hw->dmaconr & 0x3ff;
    for (i = 0; i < 12; i++) { Forbid(); WaitTOF(); hw->dmacon = DMAF_RASTER | DMAF_SPRITE; Permit(); step(i); got[0][i][0] = hw->dmaconr & 0x3ff; hw->dmacon = DMAF_SETCLR | DMAF_RASTER | DMAF_SPRITE; LoadView(v); }
    for (i = 0; i < 12; i++) { WaitTOF(); hw->dmacon = DMAF_COPPER; step(i); got[1][i][0] = hw->dmaconr & 0x3ff; hw->dmacon = DMAF_SETCLR | DMAF_COPPER; LoadView(v); }
    printf("at the start %x, a screen open %d, with ours %x\n", first, was != NULL, k); for (i = 0; i < 12; i++) printf("%-15s no planes and sprites %x, no copper %x\n", name[i], got[0][i][0], got[1][i][0]);
    CloseScreen(s); return 0;
}
