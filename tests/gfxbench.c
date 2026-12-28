/* SPDX-License-Identifier: MPL-2.0 */
/* gfxbench rom|ours TICKS WHAT...: one drawing operation again and again for at least TICKS/50 s, 3 planes, no layer. Clocks of a 7.09 MHz 68000 for each. gfxbench: what there is */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <proto/exec.h>
#include <proto/graphics.h>
struct GfxBase *GfxBase;
#include "gfxcopy.h"
static struct RastPort rp; static struct BitMap bm; static UWORD *chip; static LONG n, ticks; static char str[40]; static WORD area[60];
static void letter(void) { LONG i; for (i = 0; i < n; i++) { Move(&rp, 3 + (i & 15), 12); Text(&rp, str, 1); } }
static void line18(void) { LONG i; for (i = 0; i < n; i++) { Move(&rp, 3, 12); Text(&rp, str, 18); } }
static void text8(void) { LONG i; for (i = 0; i < n; i++) { Move(&rp, 8, 12); Text(&rp, str, 18); } }
static void lines(void) { LONG i; for (i = 0; i < n; i++) { Move(&rp, 20 + (i & 31), 20); Draw(&rp, 28 + (i & 15), 25); } }
static void longs(void) { LONG i; for (i = 0; i < n; i++) { Move(&rp, 2, 2); Draw(&rp, 300, 60); } }
static void flat(void) { LONG i; for (i = 0; i < n; i++) { Move(&rp, 3, 20); Draw(&rp, 90, 20); } }
static void upright(void) { LONG i; for (i = 0; i < n; i++) { Move(&rp, 33, 5); Draw(&rp, 33, 50); } }
static void tri(void) { LONG i; for (i = 0; i < n; i++) { AreaMove(&rp, 20, 5); AreaDraw(&rp, 60, 20); AreaDraw(&rp, 30, 40); AreaEnd(&rp); } }
static void ell(void) { LONG i; for (i = 0; i < n; i++) DrawEllipse(&rp, 100, 60, 20, 12); }
static void few(void) { LONG i; for (i = 0; i < n; i++) BltBitMap(&bm, 3, 3, &bm, 100 + (i & 15), 60, 12, 10, 0xc0, 0xff, NULL); }
static void big(void) { LONG i; for (i = 0; i < n; i++) BltBitMap(&bm, 0, 0, &bm, 5, 100, 300, 90, 0xc0, 0xff, NULL); }
static void fill(void) { LONG i; for (i = 0; i < n; i++) RectFill(&rp, 10 + (i & 15), 10, 24 + (i & 15), 18); }
static void bar(void) { LONG i; for (i = 0; i < n; i++) RectFill(&rp, 5, 10, 300, 90); }
static void templ(void) { LONG i; for (i = 0; i < n; i++) BltTemplate((PLANEPTR)chip, 3, 4, &rp, 50 + (i & 15), 30, 14, 10); }
static void scroll(void) { LONG i; for (i = 0; i < n; i++) ScrollRaster(&rp, 0, 1, 10, 10, 60, 40); }
static void pattern(void) { LONG i; for (i = 0; i < n; i++) BltPattern(&rp, NULL, 10 + (i & 15), 10, 40, 20, 0); }
static void pixel(void) { LONG i; for (i = 0; i < n; i++) WritePixel(&rp, i & 255, 9); }
static const struct { const char *name; void (*f)(void); } w[] = { { "letter", letter }, { "text", line18 }, { "text8", text8 }, { "line", lines }, { "long", longs }, { "flat", flat }, { "upright", upright }, { "triangle", tri }, { "ellipse", ell }, { "copy", few }, { "bigcopy", big }, { "fill", fill }, { "bigfill", bar }, { "template", templ }, { "scroll", scroll }, { "pattern", pattern }, { "pixel", pixel }, { NULL } };
int main(int c, char **v)
{
    int i, k; static struct AreaInfo ai; static struct TmpRas tr; struct TextAttr ta = { "topaz.font", 8, 0, 0 }; ULONG t;
    if (c < 4) { for (i = 0; w[i].name; i++) printf("%s ", w[i].name); printf("\n"); return 5; } ticks = atol(v[2]); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37); chip = AllocMem(60000, MEMF_CHIP | MEMF_CLEAR); if (!chip) return 20;
    if (*v[1] == 'o') { rom = GfxBase; GfxBase = ours = copy(); }
    InitBitMap(&bm, 3, 320, 200); for (i = 0; i < 3; i++) bm.Planes[i] = (PLANEPTR)chip + 1000 + i * 8000; InitRastPort(&rp); rp.BitMap = &bm; for (i = 0; i < 500; i++) chip[i] = i * 77; for (i = 0; i < 39; i++) str[i] = 40 + i; SetFont(&rp, OpenFont(&ta)); SetAPen(&rp, 5); SetDrMd(&rp, JAM1); InitArea(&ai, area, 20); InitTmpRas(&tr, (PLANEPTR)chip + 40000, 8000); rp.AreaInfo = &ai; rp.TmpRas = &tr;
    for (k = 3; k < c; k++) for (i = 0; w[i].name; i++) if (!strcmp(v[k], w[i].name) || !strcmp(v[k], "all")) { volatile struct GfxBase *g = *v[1] == 'o' ? rom : GfxBase; for (n = 32; ; n <<= 1) { t = g->VBCounter; while (g->VBCounter == t) ; t++; w[i].f(); WaitBlit(); t = g->VBCounter - t; if (t >= ticks) break; } printf("%s %ld\n", w[i].name, t * 141855 / n); fflush(stdout); }
    FreeMem(chip, 60000); printf("ended\n"); return 0;
}
