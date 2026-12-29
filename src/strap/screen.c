/* SPDX-License-Identifier: MPL-2.0 */
#include "screen.h"
#include "art.h"
#define DX 456                          /* the drive */
#define DY 40
#define COLOURS 16
static const UWORD colours[] = { PALETTE };

void s_box(struct pic *p, WORD x0, WORD y0, WORD x1, WORD y1, WORD pen) { SetAPen(&p->rp, pen); RectFill(&p->rp, x0, y0, x1, y1); }
void s_boxes(struct pic *p, const UBYTE *b, WORD n, WORD x, WORD y) { for (; n > 0; n -= 5, b += 5) s_box(p, x + b[0], y + b[1], x + b[2], y + b[3], b[4]); }
void s_text(struct pic *p, WORD x, WORD y, WORD pen, const char *t, WORD width)
{
    WORD n; for (n = 0; t[n]; n++) ; SetAPen(&p->rp, pen); SetDrMd(&p->rp, JAM1); if (width) { s_box(p, x, y - 6, x + width * 8 - 1, y + 1, BACK); SetAPen(&p->rp, pen); } Move(&p->rp, x, y); Text(&p->rp, (STRPTR)t, n);
}
/* runs of one pen, see tools/strapart.py */
static void picture(struct pic *p, const UBYTE *d, WORD x0, WORD y0, WORD w, WORD h)
{
    WORD x, y, n; UBYTE c; for (y = 0; y < h; y++) for (x = 0; x < w; x += n) { c = *d++; if (!(n = c & 15)) n = *d++; if (c >> 4) s_box(p, x0 + x, y0 + y, x0 + x + n - 1, y0 + y, c >> 4); }
}
void s_close(struct pic *p)
{
    WORD i; if (p->on) { LoadView(p->old); WaitTOF(); *(volatile UWORD *)0xdff096 = 0x8020; WaitTOF(); p->on = FALSE; } FreeVPortCopLists(&p->vp); if (p->v.LOFCprList) FreeCprList(p->v.LOFCprList); if (p->v.SHFCprList) FreeCprList(p->v.SHFCprList); p->v.LOFCprList = p->v.SHFCprList = NULL;
    if (p->vp.ColorMap) FreeColorMap(p->vp.ColorMap); p->vp.ColorMap = NULL; for (i = 0; i < 4; i++) if (p->bm.Planes[i]) { FreeMem(p->bm.Planes[i], 16000); p->bm.Planes[i] = NULL; }
}
void s_font(struct pic *p)
{
    struct TextAttr a; struct TextFont *f; a.ta_Name = "topaz.font"; a.ta_YSize = 8; a.ta_Style = 0; a.ta_Flags = FPF_ROMFONT; if ((f = OpenFont(&a))) SetFont(&p->rp, f);
}
void s_word(struct pic *p, WORD x, WORD y) { picture(p, pic_word, x, y, 288, 36); }
struct UCopList *s_sky(struct pic *p, WORD top)
{
    WORD i; struct UCopList *u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR); if (!u) return NULL; CINIT(u, 2 * sizeof(sky) / 4 + 4); for (i = 0; i < sizeof(sky) / 2; i += 2) { CWAIT(u, sky[i] + top, 0); CMOVE(u, *(UWORD *)0xdff180, sky[i + 1]); } CEND(u); return u;
}
void s_colours(struct pic *p, struct ViewPort *vp) { WORD i; for (i = 0; i < COLOURS; i++) SetRGB4(vp, i, colours[i] >> 8, colours[i] >> 4 & 15, colours[i] & 15); }
char *s_add(char *o, const char *t) { while ((*o = *t++)) o++; return o; }
char *s_number(char *o, UWORD n) { char b[6]; WORD i = 0; do { b[i++] = '0' + n % 10; n /= 10; } while (n); while (i) *o++ = b[--i]; *o = 0; return o; }
BOOL s_open(struct pic *p)
{
    WORD i; InitBitMap(&p->bm, 4, 640, 200); for (i = 0; i < 4; i++) p->bm.Planes[i] = NULL; InitView(&p->v); InitVPort(&p->vp); p->on = FALSE;
    for (i = 0; i < 4; i++) if (!(p->bm.Planes[i] = AllocMem(16000, MEMF_CHIP | MEMF_CLEAR))) goto fail;
    if (!(p->vp.ColorMap = GetColorMap(16))) goto fail;
    p->ri.Next = NULL; p->ri.BitMap = &p->bm; p->ri.RxOffset = p->ri.RyOffset = 0; p->vp.RasInfo = &p->ri; p->vp.DWidth = 640; p->vp.DHeight = 200; p->vp.Modes = HIRES; p->v.ViewPort = &p->vp; p->v.Modes = 0;
    p->v.DxOffset = 0x81; p->v.DyOffset = p->gfx->DisplayFlags & PAL ? 0x2c + 28 : 0x2c;
    InitRastPort(&p->rp); p->rp.BitMap = &p->bm; s_font(p); for (i = 0; i < 16; i++) SetRGB4CM(p->vp.ColorMap, i, colours[i] >> 8, colours[i] >> 4 & 15, colours[i] & 15);
    p->vp.UCopIns = s_sky(p, 0);
    if (MakeVPort(&p->v, &p->vp) || MrgCop(&p->v)) goto fail;
    picture(p, pic_emblem, 40, 28, 112, 54); s_word(p, 160, 38); s_text(p, 160, 86, QUIET, "A free Kickstart for the Amiga", 0);
    p->old = p->gfx->ActiView; LoadView(&p->v); WaitTOF(); *(volatile UWORD *)0xdff096 = 0x20;
    for (i = 0; i < 8; i++) *(volatile ULONG *)(0xdff144 + 8 * i) = 0;     /* no sprites: with 200 lines the pointer stood in the corner, black */
    p->on = TRUE; return TRUE;
fail: s_close(p); return FALSE;
}
void s_disk(struct pic *p) { s_boxes(p, box_drive, sizeof(box_drive), DX, DY); s_boxes(p, box_disk, sizeof(box_disk), DX + 24, DY + 26); }
/* 61 steps: up over the front of the drive and into its slot (lines 11 to 14). Only the disk's own lines move, and what it leaves gets the drive's colour again. Then it waits with the lamp on; at last a new one appears below */
void s_move(struct pic *p, WORD step)
{
    WORD top, last; if (step < 50) return; step -= 50;
    if (step < 61) {
        top = 25 - step; last = top + 48; if (top > 18) top = 18; if (top < 13) top = 13;
        if (last > top) ScrollRaster(&p->rp, 0, 1, DX + 24, DY + top, DX + 119, DY + last);
        s_box(p, DX + 24, DY + last, DX + 119, DY + last, last > 17 || last < 15 ? BACK : last == 15 ? DRIVE2 : DRIVE);
    }
    else if (step == 61) s_box(p, DX + 16, DY + 5, DX + 23, DY + 6, RING3);
    else if (step == 110) s_box(p, DX + 16, DY + 5, DX + 23, DY + 6, RING2); else if (step == 111) s_boxes(p, box_disk, sizeof(box_disk), DX + 24, DY + 26);
}
