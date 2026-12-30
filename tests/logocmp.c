/* SPDX-License-Identifier: MPL-2.0 */
/* logocmp: paired sprites, sprites of a covered screen, and quiet screens on a bitmap that has a picture already. The same output from 3.1 and from ours (tests/logotest.py) */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/copper.h>
#include <graphics/sprite.h>
#include <graphics/layers.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <utility/hooks.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/layers.h>
#include <stdio.h>
#include <string.h>
struct GfxBase *GfxBase; struct IntuitionBase *IntuitionBase; struct Library *LayersBase;
#define E(i) (&e[i]->es_SimpleSprite)
static struct ExtSprite *e[8];
static void say(const char *what, int n)
{
    int i, k; UWORD *s = GfxBase->copinit->sprstrtup; WaitTOF(); printf("  %-26s", what);
    for (i = 0; i < n; i++) { ULONG p = (ULONG)s[4 * (2 + i) + 1] << 16 | s[4 * (2 + i) + 3]; int who = -1; UWORD *d = E(i)->posctldata; for (k = 0; k < 8; k++) if (e[k] && (ULONG)e[k]->es_SimpleSprite.posctldata == p) who = k; printf(" [%d: %d,%d %04x %04x shows %d]", i, E(i)->x, E(i)->y, d[0], d[1], who); }
    printf(" res %02x ext %02x off %02x\n", GfxBase->SpriteReserved, GfxBase->ExtSprites, GfxBase->SprMoveDisable);
}
static ULONG called; static LONG __saveds fill(struct Hook *h __asm("a0"), struct RastPort *rp __asm("a2"), struct { struct Layer *l; struct Rectangle b; WORD x, y; } *m __asm("a1")) { called++; printf("   hook: %d,%d-%d,%d\n", m->b.MinX, m->b.MinY, m->b.MaxX, m->b.MaxY); return 0; }
int main(void)
{
    struct BitMap *bm; struct Screen *s, *c; int i, j, k; GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); LayersBase = OpenLibrary("layers.library", 39); if (!GfxBase || !IntuitionBase) return 20;
    /* 1. sprites */
    if (GfxBase->ChipRevBits0 & GFXF_AA_LISA) for (k = 0; k < 4; k++) {       /* k & 1: the screen has 98 lines, k & 2: with GSTAG_ATTACHED */
        s = OpenScreenTags(NULL, SA_Width, 640, SA_Height, k & 1 ? 98 : 200, SA_Top, k & 1 ? 60 : 0, SA_Depth, 2, SA_DisplayID, HIRES_KEY, SA_Quiet, TRUE, TAG_DONE); if (!s) return 5; printf("sprites %d\n", k);
        bm = AllocBitMap(32, 16, 4, BMF_CLEAR, NULL); for (i = 0; i < 4; i++) memset(bm->Planes[i], 0x55 + i, 16 * bm->BytesPerRow);
        for (i = 0; i < 8; i++) e[i] = AllocSpriteData(bm, SPRITEA_Width, 32, i & 1 ? SPRITEA_Attached : TAG_IGNORE, TRUE, TAG_DONE), E(i)->x = E(i)->y = E(i)->num = 0;
        if (k & 2) { i = GetExtSprite(e[0], GSTAG_SPRITE_NUM, 2, GSTAG_ATTACHED, (ULONG)e[1], TAG_DONE); j = E(1)->num; } else i = GetExtSprite(e[0], GSTAG_SPRITE_NUM, 2, TAG_DONE), j = GetExtSprite(e[1], GSTAG_SPRITE_NUM, 3, TAG_DONE);
        printf(" got %d %d\n", i, j); RemakeDisplay(); say("got", 2); MoveSprite(&s->ViewPort, E(0), 100, 20); say("first moved", 2); MoveSprite(&s->ViewPort, E(1), 60, 30); say("second moved", 2); MoveSprite(&s->ViewPort, E(0), 110, 25); say("first again", 2);
        MoveSprite(&s->ViewPort, E(1), 60, 250); say("second below", 2); MoveSprite(&s->ViewPort, E(0), 110, 26); say("first again", 2); MoveSprite(&s->ViewPort, E(0), 110, 250); say("first below", 2); MoveSprite(&s->ViewPort, E(1), 60, 30); say("second back", 2); MoveSprite(&s->ViewPort, E(0), 110, 25); say("first back", 2);
        i = ChangeExtSprite(&s->ViewPort, e[0], e[2], TAG_DONE); j = ChangeExtSprite(&s->ViewPort, e[1], e[3], TAG_DONE); { struct ExtSprite *t = e[0]; e[0] = e[2]; e[2] = t; t = e[1]; e[1] = e[3]; e[3] = t; } printf(" changed %d %d\n", i, j); say("changed", 2); MoveSprite(&s->ViewPort, E(0), 50, 40); say("first moved", 2); MoveSprite(&s->ViewPort, E(1), 70, 50); say("second moved", 2); ChangeExtSprite(&s->ViewPort, e[0], e[2], TAG_DONE); { struct ExtSprite *t = e[0]; e[0] = e[2]; e[2] = t; } say("first changed", 2); E(1)->posctldata[1] &= ~0x80; MoveSprite(&s->ViewPort, E(0), 51, 40); say("no longer a pair", 2); E(1)->posctldata[1] |= 0x80; MoveSprite(&s->ViewPort, E(0), 50, 40); say("a pair", 2);
        c = OpenScreenTags(NULL, SA_Depth, 1, SA_Quiet, TRUE, TAG_DONE); printf(" covered: modes %04x\n", s->ViewPort.Modes & 0x2000); say("covered", 2); MoveSprite(&s->ViewPort, E(0), 52, 41); say("moved", 2); ChangeExtSprite(&s->ViewPort, e[0], e[2], TAG_DONE); { struct ExtSprite *t = e[0]; e[0] = e[2]; e[2] = t; } say("changed", 2); MoveSprite(NULL, E(0), 52, 41); say("moved without vp", 2); MoveSprite(&s->ViewPort, E(0), 52, 41); MoveSprite(&c->ViewPort, E(1), 9, 9); say("other vp", 2);
        CloseScreen(c); say("open again", 2); MoveSprite(&s->ViewPort, E(0), 60, 42); say("moved", 2);
        { static struct SimpleSprite z; static UWORD __chip d[40]; d[2] = 0xffff; z.posctldata = d; z.height = 8; for (i = 0; i < 8; i++) FreeSprite(i == 0 ? 7 : i + 1 > 7 ? 7 : i + 1); i = GetSprite(&z, 4); { struct ExtSprite *t = e[4]; UWORD *old = E(4)->posctldata; e[4]->es_SimpleSprite = z; printf(" simple %d\n", i); c = OpenScreenTags(NULL, SA_Depth, 1, SA_Quiet, TRUE, TAG_DONE); MoveSprite(&s->ViewPort, &z, 5, 5); { UWORD *p = &GfxBase->copinit->sprstrtup[16]; printf(" covered simple shows %d\n", ((ULONG)p[1] << 16 | p[3]) == (ULONG)d); } CloseScreen(c); FreeSprite(4); E(4)->posctldata = old; (void)t; } }
        for (i = 0; i < 8; i++) FreeSpriteData(e[i]), e[i] = NULL; FreeBitMap(bm); CloseScreen(s); }
    /* 2. a bitmap with a picture: what is left of it. k: SA_BackFill none, 0, 1, a hook; j & 1: quiet, j & 2: ShowTitle 0, j & 4: a backdrop window without backfill */
    for (k = 0; k < 4; k++) for (j = 0; j < 16; j++) { static struct Hook h; struct Window *w = NULL; struct RastPort rp; LONG y, run = 0, was = -1; h.h_Entry = (ULONG (*)())fill; bm = AllocBitMap(640, 98, 2, BMF_DISPLAYABLE, NULL); InitRastPort(&rp); rp.BitMap = bm; SetRast(&rp, 3);
        if ((j & 12) == 8) { FreeBitMap(bm); continue; } printf("back %d quiet %d title %d window %d simple %d:\n", k, j & 1, !(j & 2), j >> 2 & 1, j >> 3); s = OpenScreenTags(NULL, SA_Width, 640, SA_Height, 98, SA_Depth, 2, SA_DisplayID, HIRES_KEY, SA_BitMap, (ULONG)bm, SA_Quiet, j & 1, SA_ShowTitle, !(j & 2), k ? SA_BackFill : TAG_IGNORE, k == 1 ? (ULONG)LAYERS_BACKFILL : k == 2 ? (ULONG)LAYERS_NOBACKFILL : (ULONG)&h, SA_Behind, TRUE, TAG_DONE); if (!s) { printf(" no screen\n"); continue; }
        if (j & 4) w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Backdrop, TRUE, WA_Borderless, TRUE, WA_BackFill, (ULONG)LAYERS_NOBACKFILL, j & 8 ? WA_SimpleRefresh : TAG_IGNORE, TRUE, TAG_DONE);
        for (y = 0; y <= 98; y++) { LONG p = y < 98 ? ReadPixel(&rp, 639 - 100, y) : -2; if (p != was) { if (run) printf(" %ldx%ld", run, was); was = p; run = 0; } run++; } printf(" bar %d flags %04x\n", s->BarHeight, s->Flags & 0xfff); if (w) CloseWindow(w); CloseScreen(s); FreeBitMap(bm); }
    printf("end\n"); return 0;
}
