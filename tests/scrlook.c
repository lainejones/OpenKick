/* SPDX-License-Identifier: MPL-2.0 */
/* scrlook: screens in many modes for tests/scrlook.py, scene n from frame 1000 + 150 n on (1500 + 300 n with SLOW; TELL: what there is to know) */
#include <stdio.h>
#include <string.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/displayinfo.h>
#include <graphics/sprite.h>
#include <graphics/gels.h>
#include <graphics/copper.h>
#include <hardware/custom.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
struct GfxBase *GfxBase; struct IntuitionBase *IntuitionBase; extern struct Custom custom;
static UWORD *chip;
static void upto(ULONG n) { while (GfxBase->VBCounter < n) WaitTOF(); }
static void draw(struct Screen *s, BOOL many)
{
    struct RastPort *r = &s->RastPort; int w = s->Width, h = s->Height, i, d = GetBitMapAttr(r->BitMap, BMA_DEPTH), n = d >= 8 ? 256 : 1 << d; char b[80]; SetRast(r, 0); for (i = 0; i < n; i++) { SetAPen(r, i); RectFill(r, (LONG)w * i / n, h / 4, (LONG)w * (i + 1) / n - 1, h / 2); }
    for (i = 0; i < 12; i++) { SetAPen(r, 1 + i % (n - 1)); DrawEllipse(r, w / 2, h * 2 / 3, w / 3 - i * w / 60, h / 5 - i * 2); Move(r, 0, i * h / 12); Draw(r, w - 1, h - 1 - i * h / 12); } SetAPen(r, 1); Move(r, 0, 0); Draw(r, w - 1, 0); Draw(r, w - 1, h - 1); Draw(r, 0, h - 1); Draw(r, 0, 0);
    SetAPen(r, n - 1); sprintf(b, "%d x %d x %d", w, h, d); Move(r, 20, 30); Text(r, b, strlen(b)); (void)many;
}
static void colours(struct Screen *s, int how)
{
    int i, n = s->ViewPort.ColorMap->Count; static ULONG l[256 * 3 + 2]; static UWORD c[32]; if (how == 0) { for (i = 0; i < 32; i++) c[i] = i * 0x135 & 0xfff; LoadRGB4(&s->ViewPort, c, n < 32 ? n : 32); }
    else if (how == 1) { l[0] = (ULONG)n << 16; for (i = 0; i < n; i++) l[1 + 3 * i] = (ULONG)i * 0x01010101, l[2 + 3 * i] = (ULONG)(255 - i) * 0x01010101, l[3 + 3 * i] = (ULONG)(i * 7 & 255) * 0x01010101; l[1 + 3 * n] = 0; LoadRGB32(&s->ViewPort, l); } else for (i = 0; i < n; i++) i & 1 ? SetRGB4(&s->ViewPort, i, i, 15 - i % 16, i / 2 & 15) : SetRGB32(&s->ViewPort, i, i * 0x0e000000UL, 0x33333333, ~(i * 0x07000000UL));
}
static struct Screen *open(ULONG id, int w, int h, int d, int top) { struct Screen *s = OpenScreenTags(NULL, SA_DisplayID, id, SA_Width, w, SA_Height, h, SA_Depth, d, SA_Top, top, SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Draggable, TRUE, TAG_DONE); if (!s) printf("no screen %lx\n", id); return s; }
static void tell(int n)
{
    struct View *v = GfxBase->ActiView; struct ViewPort *p; int k; printf("scene %d view %d,%d modes %x\n", n, v->DxOffset, v->DyOffset, v->Modes); for (p = v->ViewPort; p; p = p->Next) { struct ViewPortExtra *e = p->ColorMap ? p->ColorMap->cm_vpe : NULL; struct CopList *l = p->DspIns; printf(" vp %d,%d %dx%d modes %x ras %d,%d", p->DxOffset, p->DyOffset, p->DWidth, p->DHeight, p->Modes, p->RasInfo->RxOffset, p->RasInfo->RyOffset); if (e) printf(" clip %d,%d-%d,%d origin %d,%d", e->DisplayClip.MinX, e->DisplayClip.MinY, e->DisplayClip.MaxX, e->DisplayClip.MaxY, e->Origin[0].x, e->Origin[0].y); if (!l) printf(" no list"); else for (k = 0; k < l->Count; k++) { struct CopIns *i = l->CopIns + k; UWORD o = i->OpCode & 3; if (o == 1) printf("\n   w%d,%d", i->VWAITPOS, i->HWAITPOS); else if (!o && ((i->DESTADDR & 0xfff) < 0x120 && (i->DESTADDR & 0xfff) >= 0x80 || (i->DESTADDR & 0xfff) == 0x1fc)) printf(" %03x=%04x", i->DESTADDR & 0xfff, (UWORD)i->DESTDATA); } printf("\n"); }
    { UWORD *w = (UWORD *)GfxBase->copinit; printf(" copinit"); for (k = 0; k < (int)sizeof(struct copinit) / 2; k++) printf(" %04x", w[k]); printf("\n lof %d shf %d modes %x\n", GfxBase->LOFlist == v->LOFCprList->start, GfxBase->SHFlist != NULL, GfxBase->Modes); }
    if (v->LOFCprList) { UWORD *w = v->LOFCprList->start; printf(" merged:"); for (k = 0; k < v->LOFCprList->MaxCount; k++, w += 2) { if (w[0] & 1) printf("\n   %04x,%04x:", w[0], w[1]); else printf(" %03x=%04x", w[0], w[1]); if (w[0] == 0xffff) break; } printf("\n"); }
}
int main(int argc, char **argv)
{
    static const struct { ULONG id; WORD w, h, d, how, top; } m[] = { { PAL_MONITOR_ID | LORES_KEY, 320, 256, 5, 0, 0 }, { PAL_MONITOR_ID | HIRESLACE_KEY, 640, 512, 4, 2, 0 }, { PAL_MONITOR_ID | HIRES_KEY, 640, 256, 8, 1, 0 }, { PAL_MONITOR_ID | HAM_KEY, 320, 256, 8, 1, 0 }, { PAL_MONITOR_ID | SUPER_KEY, 1280, 256, 3, 2, 0 }, { PAL_MONITOR_ID | EXTRAHALFBRITE_KEY, 320, 256, 6, 0, 0 }, { PAL_MONITOR_ID | LORES_KEY, 336, 270, 4, 2, 90 }, { PAL_MONITOR_ID | LORESLACE_KEY, 320, 512, 5, 0, 60 }, { PAL_MONITOR_ID | LORES_KEY, 640, 400, 5, 0, 0 }, { PAL_MONITOR_ID | SUPERLACE_KEY, 1280, 512, 6, 2, 0 }, { NTSC_MONITOR_ID | HIRES_KEY, 640, 200, 3, 2, 0 }, { PAL_MONITOR_ID | LORES_KEY, 320, 256, 8, 1, 0 }, { PAL_MONITOR_ID | LORES_KEY, 320, 256, 4, 0, 0 }, { PAL_MONITOR_ID | HIRES_KEY, 640, 256, 2, 2, 0 } };
    int i, k, n = sizeof(m) / sizeof(*m); struct Screen *s, *old = NULL; struct SimpleSprite sp[2]; ULONG at = 1000, slot = 150; BOOL say = FALSE; GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39); chip = AllocMem(4000, MEMF_CHIP | MEMF_CLEAR);
    for (k = 1; k < argc; k++) if (*argv[k] == 't') say = TRUE; else slot = 300, at = 1500;
    for (k = 0; k < 2; k++) { UWORD *d = chip + k * 100; for (i = 0; i < 16; i++) d[2 + 2 * i] = 0xff00 >> (i & 7), d[3 + 2 * i] = 0x0ff0 << (i & 3); sp[k].posctldata = d; sp[k].height = 16; sp[k].x = sp[k].y = 0; sp[k].num = 0; } printf("begins at frame %ld of %ld\n", GfxBase->VBCounter, at); printf("sprites %d", GetSprite(&sp[0], 2)); printf(" %d\n", GetSprite(&sp[1], -1));
    for (i = 0; i < n; i++, at += slot) {
        upto(at); s = open(m[i].id, m[i].w, m[i].h, m[i].d, m[i].top); if (s) { static struct VSprite v[12], head, tail; static struct GelsInfo gi; static WORD next[8]; static WORD *last[8]; static WORD col[4][3] = { { 0xf00, 0xff0, 0xfff }, { 0x0f0, 0x0ff, 0xfff }, { 0x00f, 0xf0f, 0xfff }, { 0xf80, 0x08f, 0xfff } }; struct UCopList *u;
            colours(s, m[i].how); { ULONG a = GfxBase->VBCounter; draw(s, FALSE); a = GfxBase->VBCounter - a; if (say) printf("scene %d drawn in %ld frames\n", i, a); } if (i == 8) { s->ViewPort.RasInfo->RxOffset = 37; s->ViewPort.RasInfo->RyOffset = 51; ScrollVPort(&s->ViewPort); } if (i == 4) ScreenPosition(s, SPOS_RELATIVE, 0, 40, 0, 0);
            if (i == 0 || i == 6 || i == 11 || i == 13) { MoveSprite(&s->ViewPort, &sp[0], 100, 80); MoveSprite(&s->ViewPort, &sp[1], 160, 120); } else { MoveSprite(&s->ViewPort, &sp[0], 0, 2000); MoveSprite(&s->ViewPort, &sp[1], 0, 2000); }
            if (i == 12) { memset(&gi, 0, sizeof(gi)); gi.sprRsrvd = 0xf0; gi.nextLine = next; gi.lastColor = last; InitGels(&head, &tail, &gi); s->RastPort.GelsInfo = &gi; for (k = 0; k < 12; k++) { v[k].Flags = VSPRITE; v[k].X = 10 + k * 24; v[k].Y = 5 + k * 13; v[k].Height = 16; v[k].Width = 1; v[k].Depth = 2; v[k].ImageData = (WORD *)chip + 2; v[k].SprColors = col[k & 3]; v[k].PlanePick = 3; AddVSprite(&v[k], &s->RastPort); } SortGList(&s->RastPort); DrawGList(&s->RastPort, &s->ViewPort); RethinkDisplay(); }
            if (i == 13 && (u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR))) { CINIT(u, 100); for (k = 0; k < 40; k++) { CWAIT(u, k * 6, 0); CMOVE(u, custom.color[0], k * 0x111 & 0xfff); } CEND(u); Forbid(); s->ViewPort.UCopIns = u; Permit(); RethinkDisplay(); } }
        if (say && s && (i == 0 || i == 6 || i == 9)) { WaitTOF(); WaitTOF(); tell(i); }
        if (old && i != 7) CloseScreen(old), old = NULL; else if (old) { upto(at + slot - 10); CloseScreen(old); } old = s; }
    upto(at); if (old) CloseScreen(old); FreeSprite(sp[0].num); FreeSprite(sp[1].num); printf("free chip %ld\n", AvailMem(MEMF_CHIP)); printf("ended\n"); return 0;
}
