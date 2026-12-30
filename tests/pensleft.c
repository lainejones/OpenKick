/* SPDX-License-Identifier: MPL-2.0 */
/* pensleft: which pens of a screen are free, shared (with their count) or owned, for the Workbench and for screens of 1 to 8 planes, opened in several ways */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/screens.h>
#include <graphics/view.h>
#include <stdio.h>
struct IntuitionBase *IntuitionBase; struct GfxBase *GfxBase;
static void look(const char *n, struct Screen *s)
{
    struct ColorMap *cm = s->ViewPort.ColorMap; struct PaletteExtra *p = cm->PalExtra; int i, c = 1 << s->RastPort.BitMap->Depth; ULONG t[3];
    if (c > 32) c = 32;
    printf("%s depth %d", n, s->RastPort.BitMap->Depth); if (!p) { printf(" no extra\n"); return; }
    printf(" sharable %d free %d shared %d\n  ", p->pe_SharableColors, p->pe_NFree, p->pe_NShared);
    for (i = 0; i < c; i++) { LONG x = ObtainPen(cm, i, 0, 0, 0, PENF_EXCLUSIVE | PENF_NO_SETCOLOR); if (x >= 0) { printf(" free"); ReleasePen(cm, x); } else { UWORD *r = (UWORD *)p->pe_RefCnt; printf(" %d", r[i]); } }
    printf("\n  "); for (i = 0; i < c && i < 8; i++) { GetRGB32(cm, i, 1, t); printf(" %02x%02x%02x", t[0] >> 24, t[1] >> 24, t[2] >> 24); } 
    if (c == 32) { c = 1 << s->RastPort.BitMap->Depth; printf(" ptr"); for (i = 17; i < 20; i++) { GetRGB32(cm, i, 1, t); printf(" %02x%02x%02x", t[0] >> 24, t[1] >> 24, t[2] >> 24); } }
    printf(" top"); for (i = c - 4 < 0 ? 0 : c - 4; i < c; i++) { LONG x = ObtainPen(cm, i, 0, 0, 0, PENF_EXCLUSIVE | PENF_NO_SETCOLOR); if (x >= 0) ReleasePen(cm, x); GetRGB32(cm, i, 1, t); printf(" %s%02x%02x%02x", x >= 0 ? "free " : "", t[0] >> 24, t[1] >> 24, t[2] >> 24); } printf("\n");
}
int main(void)
{
    static UWORD none[] = { 0xffff }, some[] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, 0xffff }; struct Screen *s; int d, k; char b[80];
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    if ((s = LockPubScreen("Workbench"))) { look("Workbench", s); UnlockPubScreen(NULL, s); }
    for (k = 0; k < 6; k++) for (d = 1; d <= 8; d++) {
        static const char *n[] = { "plain", "share", "share pens", "like", "like share", "share full" };
        s = OpenScreenTags(NULL, SA_Depth, d, SA_Title, "x", k == 3 || k == 4 ? SA_LikeWorkbench : TAG_IGNORE, TRUE, k && k != 3 ? SA_SharePens : TAG_IGNORE, TRUE, k == 2 ? SA_Pens : k == 1 ? SA_Pens : TAG_IGNORE, (ULONG)(k == 2 ? some : none), k == 5 ? SA_FullPalette : TAG_IGNORE, TRUE, TAG_DONE);
        if (s) { sprintf(b, "%s %d", n[k], d); look(b, s); CloseScreen(s); }
    }
    return 0;
}
