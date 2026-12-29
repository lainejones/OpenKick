/* SPDX-License-Identifier: MPL-2.0 */
/* rtgpen ID DEPTH: what the pens become on a screen of a graphics card with more than 256 colours */
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <intuition/screens.h>
#include <stdio.h>
#include <stdlib.h>
static void look(const char *what, struct Screen *s)
{
    WORD i; struct RastPort *rp = &s->RastPort; ULONG c[3]; printf("%s:", what); SetDrMd(rp, JAM1);
    for (i = 0; i < 9; i++) { SetAPen(rp, i); WritePixel(rp, 10 + i, 100); RectFill(rp, 20 + 4 * i, 100, 22 + 4 * i, 102); GetRGB32(s->ViewPort.ColorMap, i, 1, c); printf(" %d=%lx/%lx/%02lx%02lx%02lx", i, ReadPixel(rp, 10 + i, 100), ReadPixel(rp, 21 + 4 * i, 101), c[0] >> 24, c[1] >> 24, c[2] >> 24); } printf("\n");
}
int main(int argc, char **argv)
{
    ULONG id = strtoul(argv[1], NULL, 16); struct Screen *s = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, atoi(argv[2]), TAG_END); struct ColorMap *m; WORD i; UWORD *w; if (!s) { printf("no screen\n"); return 0; }
    { static ULONG b[12]; ULONG *r = (ULONG *)s->ViewPort.ColorMap->NormalDisplayInfo, *t; WORD k; LONG n = GetDisplayInfoData(NULL, (UBYTE *)b, 40, 0x80004000, id); printf("vec %ld:", n); for (k = 0; k < 10; k++) printf(" %lx", b[k]); printf("\nrecord id %lx more %lx %lx\n", r[4], r[5], r[6]); for (t = r + 5, k = 0; k < 8; k++) { printf("  piece %lx %lx %lx %lx\n", t[0], t[1], t[2], t[3]); if (t[0] == 2) { if (!(t = (ULONG *)t[1])) break; } else if (t[0] == 0 || t[2] != 3) break; else t += 4 + 2 * (UWORD)t[3]; }
      if (b[4]) { t = (ULONG *)b[4]; printf("table"); for (k = 0; k < 5; k++) printf(" %lx", t[k]); printf("\n"); } }
    look("fresh", s); m = s->ViewPort.ColorMap; w = (UWORD *)m; printf("map:"); for (i = 0; i < 26; i++) printf(" %04x", w[i]); printf("\nplanes:"); w = (UWORD *)s->RastPort.BitMap; for (i = 0; i < 20; i++) printf(" %04x", w[i]);
    w = (UWORD *)*(ULONG *)((UBYTE *)s->RastPort.BitMap + 12); if ((ULONG)w > 0x10000000) { printf("\nextra:"); for (i = 0; i < 100; i++) printf("%s%04x", i % 24 ? " " : "\n  ", w[i]); } printf("\n"); SetRGB32(&s->ViewPort, 2, 0xffffffff, 0, 0); look("SetRGB32 2 red", s); Delay(10); look("later", s); MakeScreen(s); RethinkDisplay(); look("after RethinkDisplay", s); SetRGB32CM(m, 3, 0, 0xffffffff, 0); look("SetRGB32CM 3 green", s); CloseScreen(s); return 0;
}
