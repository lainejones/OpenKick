/* SPDX-License-Identifier: MPL-2.0 */
/* AllocSpriteData at its limits: heights and widths that make no sense, by the bitmap and by tag */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <graphics/sprite.h>
#include <stdio.h>
int main(void)
{
    static const WORD hs[] = { 0, 1, 2, 511, 512, 600 }, ws[] = { 0, 1, 16, 17, 33, 64, 65, 100, -1 }; int i; UBYTE *p = AllocMem(4096, MEMF_CHIP | MEMF_CLEAR); struct BitMap b; struct ExtSprite *e; InitBitMap(&b, 2, 16, 4); b.Planes[0] = p; b.Planes[1] = p + 2048;
    #define SHOW(...) printf(__VA_ARGS__); if (e) { UWORD *d = e->es_SimpleSprite.posctldata; printf(" ok h %d w %d fl %x data %d %04x %04x %04x %04x\n", e->es_SimpleSprite.height, e->es_wordwidth, e->es_flags, d != 0, d[0], d[1], d[2], d[3]); FreeSpriteData(e); } else printf(" NULL\n")
    for (i = 0; i < 6; i++) { b.Rows = hs[i]; e = AllocSpriteData(&b, TAG_DONE); SHOW("rows %d", hs[i]); } b.Rows = 4;
    for (i = 0; i < 6; i++) { e = AllocSpriteData(&b, SPRITEA_OutputHeight, (LONG)hs[i], TAG_DONE); SHOW("height %d", hs[i]); }
    for (i = 0; i < 6; i++) { e = AllocSpriteData(&b, SPRITEA_Width, (LONG)ws[i], TAG_DONE); SHOW("width %d", ws[i]); }
    for (i = -4; i < 5; i++) { e = AllocSpriteData(&b, SPRITEA_XReplication, (LONG)i, TAG_DONE); SHOW("xrep %d", i); e = AllocSpriteData(&b, SPRITEA_YReplication, (LONG)i, TAG_DONE); SHOW("yrep %d", i); }
    FreeSpriteData(NULL); return 0;
}
