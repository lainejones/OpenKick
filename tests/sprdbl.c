/* SPDX-License-Identifier: MPL-2.0 */
/* sprdbl MODE...: which sprites have doubled lines on a screen in such a mode: simple and extended ones, soft, with GSTAG_SCANDOUBLED; got before or after the screen */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/sprite.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <stdlib.h>
static UWORD __chip d[8][4 * 14];
static void words(const char *n, struct ExtSprite *e, int k) { UWORD *p = d[k]; int w = e->es_wordwidth; struct GfxBase *g = (struct GfxBase *)GfxBase; UWORD c = p[w > 1 ? w : 1]; int y = p[0] >> 8 | (c >> 2 & 1) << 8, z = c >> 8 | (c >> 1 & 1) << 8; printf("  %s: %04x %04x x %d y %d high %d bit %d scan %02x\n", n, p[0], c, (p[0] & 127) << 1 | c & 1, y, z - y, p[0] >> 7 & 1, g->ScanDoubledSprites); }
int main(int c, char **v)
{
    int m, k, w, vpo; static struct ExtSprite e[8]; struct ExtSprite n; struct TagItem t[4];
    for (m = 1; m < c; m++) { struct Screen *s = OpenScreenTags(NULL, SA_DisplayID, strtoul(v[m], 0, 16), SA_Depth, 1, TAG_DONE); printf("%s:%s\n", v[m], s ? "" : " none"); if (!s) continue;
        for (k = 0; k < 8; k++) for (vpo = 0; vpo < 2; vpo++) { char name[60]; LONG r; struct ViewPort *vp = vpo ? &s->ViewPort : NULL; for (w = 0; w < 56; w++) d[2][w] = 0; w = 1; e[0].es_SimpleSprite.posctldata = d[2]; e[0].es_SimpleSprite.height = 10; e[0].es_SimpleSprite.x = 20; e[0].es_SimpleSprite.y = 30; e[0].es_wordwidth = w; e[0].es_flags = 0;
            if (!k) r = GetSprite(&e[0].es_SimpleSprite, 2); else { int i = 0; t[i].ti_Tag = GSTAG_SPRITE_NUM; t[i++].ti_Data = 2; if (k & 2) t[i].ti_Tag = GSTAG_SOFTSPRITE, t[i++].ti_Data = TRUE; if (k & 4) t[i].ti_Tag = GSTAG_SCANDOUBLED, t[i++].ti_Data = TRUE; t[i].ti_Tag = TAG_DONE; if (k == 1 || k & 6 && !(k & 1)) r = GetExtSpriteA(&e[0], t); else continue; }
            sprintf(name, "%s%s%s %s got %ld", !k ? "simple" : "ext", k & 2 ? " soft" : "", k & 4 ? " doubled" : "", vpo ? "vp" : "no vp", r); if (r < 0) { printf("  %s\n", name); continue; }
            MoveSprite(vp, &e[0].es_SimpleSprite, 20, 30); words(name, e, 2); n = e[0]; t[0].ti_Tag = TAG_DONE; if (!k) ChangeSprite(vp, &e[0].es_SimpleSprite, d[2]); else ChangeExtSpriteA(vp, &e[0], &n, t); words("  changed", e, 2); MoveSprite(vp, !k ? &e[0].es_SimpleSprite : &n.es_SimpleSprite, 21, 31); words("  moved", e, 2); if (k) { struct ExtSprite o = n; t[0].ti_Tag = GSTAG_SCANDOUBLED; t[0].ti_Data = TRUE; t[1].ti_Tag = TAG_DONE; ChangeExtSpriteA(vp, &n, &o, t); words("  changed to doubled", e, 2); MoveSprite(vp, &o.es_SimpleSprite, 22, 32); words("  moved", e, 2); } FreeSprite(2); }
        CloseScreen(s); fflush(stdout); }
    return 0;
}
