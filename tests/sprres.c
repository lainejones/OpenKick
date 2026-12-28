/* SPDX-License-Identifier: MPL-2.0 */
/* sprite resolution and pointer that intuition gives a screen in each mode there is; then the same screen with pointers of other widths and resolutions */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/sprite.h>
#include <intuition/screens.h>
#include <intuition/pointerclass.h>
#include <stdio.h>
static void show(struct Screen *s) { struct ColorMap *c = s->ViewPort.ColorMap; struct ExtSprite *e = ((struct GfxBase *)GfxBase)->SimpleSprites ? (struct ExtSprite *)((struct GfxBase *)GfxBase)->SimpleSprites[0] : NULL; printf(" res %02x/%02x", c->SpriteResolution, c->SpriteResDefault); if (e) printf(" sprite h %d wide %d", e->es_SimpleSprite.height, e->es_wordwidth); }
int main(int c, char **v)
{
    ULONG id = INVALID_ID; int n = 0; while ((id = NextDisplayInfo(id)) != INVALID_ID) {
        struct DisplayInfo d; struct Screen *s; if (ModeNotAvailable(id) || !GetDisplayInfoData(NULL, &d, sizeof(d), DTAG_DISP, id)) continue; s = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, 1, SA_Behind, FALSE, TAG_DONE); printf("%05lx speed %d tick %d,%d:", id, d.PixelSpeed, d.Resolution.x, d.Resolution.y); if (!s) { printf(" none\n"); continue; } show(s); printf("\n"); 
        if (n++ < 200 && !(id & 0x0c80)) { static UWORD bits[4 * 20]; struct BitMap b; struct Window *w = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Activate, TRUE, TAG_DONE); UWORD r, k; InitBitMap(&b, 2, 64, 10); b.Planes[0] = b.Planes[1] = (PLANEPTR)bits; b.BytesPerRow = 8; if (w) { for (k = 16; k <= 64; k *= 2) for (r = 0; r < 7; r++) { APTR p = NewObject(NULL, "pointerclass", POINTERA_BitMap, (ULONG)&b, POINTERA_WordWidth, k / 16, POINTERA_XResolution, r, TAG_DONE); if (!p) { printf("  %d,%d none\n", k, r); continue; } SetWindowPointer(w, WA_Pointer, (ULONG)p, TAG_DONE); WaitTOF(); printf("  %d,%d", k, r); show(s); printf("\n"); SetWindowPointer(w, TAG_DONE); DisposeObject(p); }
            { static UWORD __chip old[] = { 0, 0, 0x8000, 0x8000, 0x4000, 0x4000, 0, 0 }; SetPointer(w, old, 2, 16, 0, 0); WaitTOF(); printf("  old"); show(s); ClearPointer(w); WaitTOF(); printf("\n  cleared"); show(s); SetWindowPointer(w, WA_BusyPointer, TRUE, TAG_DONE); WaitTOF(); printf("\n  busy"); show(s); SetWindowPointer(w, TAG_DONE); printf("\n"); { struct Screen *b = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, 1, SA_Top, 100, TAG_DONE); if (b) { printf("  behind"); show(s); printf(" front"); show(b); printf("\n"); CloseScreen(b); } } }
            CloseWindow(w); } }
        CloseScreen(s); fflush(stdout); }
    return 0;
}
