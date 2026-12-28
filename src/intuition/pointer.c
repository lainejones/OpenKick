/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library: the pointer on the screen: sprite 0. Which picture it has is up to the active window; without one of its own it is that of the settings. And the key repeat, another thing that they decide */
#include "intuition.h"
#include "screen.h"
#include "window.h"
#include "input.h"
#include <graphics/sprite.h>
#include <intuition/pointerclass.h>
#include <devices/input.h>

struct ptr { ULONG res, yres; BOOL exact, twice; struct ExtSprite two[2], *now; struct ExtSprite *made; UWORD *own, *busy; WORD x, y; BOOL on; struct { struct ExtSprite *s; WORD x, y; struct BitMap *from; } set[2]; };     /* res, yres: of an object of pointerclass, whose offsets are exact; twice: each of its lines is shown twice, where the monitor can; now: the sprite that is held, one of the two: graphics.library remembers where it is, and a change needs the old and the new one; made: from a pointerclass object; set: from the settings, the usual one and that of a busy program */
/* as IPrefs hands it over: 0 or 1, the usual one or that of a busy program */
struct ptrset { struct BitMap *bitmap; WORD x, y; UWORD words, size; ULONG which; };
/* How wide a sprite's pixel is, stands in each viewport (AGA only): 1 = 140, 2 = 70, 3 = 35 ns. A pointer is as wide as pixels of 320 across, also where the lines run faster, unless an object of pointerclass says something else: 0 to 3 as they are, 4 like the screen, 5 as usual, 6 half of it; these three twice as wide if the lines come out twice as high as wanted and its shape matters */
static UWORD wide(const struct ptr *p, const struct scr *s)
{
    UWORD r = p->res, y = p->yres; if (r <= 3) return r; r = r == POINTERXRESN_SCREENRES ? s->speed : r == POINTERXRESN_HIRES ? s->lores + 1 : s->lores; if (r > 3) r = 3;
    if (r > 1 && (y == POINTERYRESN_HIGHASPECT && s->lores < 2 || y == POINTERYRESN_SCREENRESASPECT && s->lines > (s->lores > 1))) r--; return r;
}
void i_speed(struct IntBase *ib, struct scr *s)
{
    struct DisplayInfo d; s->speed = s->lores = 1; s->lines = 0; if (!GetDisplayInfoData(NULL, &d, sizeof(d), DTAG_DISP, s->id)) return; s->speed = d.PixelSpeed >= 140 ? 1 : d.PixelSpeed >= 70 ? 2 : 3; { WORD n = s->speed - (d.Resolution.x >= 44 ? 0 : d.Resolution.x >= 22 ? 1 : 2); s->lores = n < 1 ? 1 : n; } s->lines = d.Resolution.y > 33 ? 0 : d.Resolution.y > 16 ? 1 : 2;
}
/* TRUE: some screen has to be made again */
BOOL i_ptrres(struct IntBase *ib)
{
    struct scr *s; BOOL change = FALSE; const struct ptr *p = ib->ptr; if (!p || !(ib->gfx->ChipRevBits0 & GFXF_AA_LISA)) return FALSE;
    for (s = SCR(ib->pub.FirstScreen); s; s = SCR(s->s.NextScreen)) {
        struct ColorMap *cm = s->s.ViewPort.ColorMap; UBYTE k = wide(p, s); if (cm && cm->SpriteResDefault != k) { struct TagItem t[2]; t[0].ti_Tag = VTAG_DEFSPRITERESN_SET; t[0].ti_Data = k; t[1].ti_Tag = TAG_DONE; VideoControl(cm, t); s->made = FALSE; change = TRUE; }
    } return change;
}
/* a program is busy: an hourglass */
static const UWORD glass[] = { 0, 0,  0xfff8, 0xfff8,  0x8008, 0xfff8,  0x7ff0, 0x4010,  0x5550, 0x4010,  0x2aa0, 0x2020,  0x1540, 0x1040,  0x0a80, 0x0880,  0x0500, 0x0500,  0x0500, 0x0500,  0x0880, 0x0a80,  0x1040, 0x1240,  0x2020, 0x2720,  0x4010, 0x4f90,  0x5fd0, 0x5fd0,  0x8008, 0xfff8,  0xfff8, 0xfff8,  0, 0 };
#define GLASS 16
/* The place counts in the pixels of the screen below it; the few lines between two screens belong to the front one already, for the one behind it ends there. NULL: there is no screen */
static struct scr *under(struct IntBase *ib) { struct Screen *s; WORD x, y, m; for (s = ib->pub.FirstScreen; s; s = s->NextScreen) { i_scale(s, &x, &y); m = i_shr(ib->pub.MouseY, y); if (!(s->ViewPort.Modes & VP_HIDE) && m >= s->TopEdge - 3) return SCR(s); } return SCR(ib->pub.FirstScreen); }
/* Old pointers have offsets in pixels of 320 across, counted from -1; objects in their own pixels. In y it is always lines of 256, on fast monitors half of them if the sprite's lines are not doubled */
static struct ViewPort *where(struct IntBase *ib, const struct ptr *p, WORD *x, WORD *y)
{
    struct scr *s = under(ib); WORD r, dx = p->x, dy = p->y, xs, ys; if (!s) { *x = (ib->pub.MouseX >> 1) + dx; *y = (ib->pub.MouseY >> 1) + dy; return NULL; } if (!p->exact) dx = dx + 1 << s->speed - s->lores;
    else { r = !(ib->gfx->ChipRevBits0 & GFXF_AA_LISA) ? 0 : wide(p, s); if (!r) r = s->speed == 3 || s->lores == 2 ? 2 : 1; dx = dx << 3 - r >> 3 - s->speed; }
    dy <<= s->lines; if (s->lores > 1 && !p->twice) dy >>= 1; i_scale(&s->s, &xs, &ys); *x = (xs < 0 ? ib->pub.MouseX << -xs : i_shr(ib->pub.MouseX, xs)) - s->s.LeftEdge + dx; *y = i_shr(ib->pub.MouseY, ys) - s->s.TopEdge + dy; return &s->s.ViewPort;
}
/* the pointer has moved, or what is below it has */
void i_pmove(struct IntBase *ib) { struct ptr *p = ib->ptr; WORD x, y; struct ViewPort *vp; if (!p || !p->on) return; vp = where(ib, p, &x, &y); MoveSprite(vp, &p->now->es_SimpleSprite, x, y); }
/* another window is active, or its pointer is another one now, or the settings are */
void i_pshow(struct IntBase *ib)
{
    struct ptr *p = ib->ptr; struct win *w = WIN(ib->pub.ActiveWindow); struct ExtSprite n, *new, *made = NULL; ULONG res = POINTERXRESN_LORES, yres = 0; BOOL exact = FALSE, again = FALSE; struct ViewPort *vp; struct TagItem t[3]; const struct Preferences *pr = &ib->prefs; WORD i, x = 0, y = 0; if (!p) return; for (i = 0; i < sizeof(n); i++) ((UBYTE *)&n)[i] = 0;
    n.es_wordwidth = 1; if (w && w->busy && p->set[1].s) { n = *p->set[1].s; x = p->set[1].x; y = p->set[1].y; exact = TRUE; } else if (w && w->busy) { n.es_SimpleSprite.posctldata = p->busy; n.es_SimpleSprite.height = GLASS; x = -6; y = -7; }
    else if (w && w->pointer) { const struct pointer *o = INST_DATA(OCLASS(w->pointer), w->pointer); x = o->x; y = o->y; t[0].ti_Tag = SPRITEA_Width; t[0].ti_Data = o->words * 16; t[1].ti_Tag = TAG_DONE; if (o->bitmap && (made = AllocSpriteDataA(o->bitmap, t))) n = *made, res = o->xres, yres = o->yres, exact = TRUE; }
    else if (w && w->w.Pointer) { n.es_SimpleSprite.posctldata = w->w.Pointer; n.es_SimpleSprite.height = w->w.PtrHeight; x = w->w.XOffset; y = w->w.YOffset; }
    if (!n.es_SimpleSprite.posctldata && p->set[0].s) { n = *p->set[0].s; x = p->set[0].x; y = p->set[0].y; exact = TRUE; }
    if (!n.es_SimpleSprite.posctldata) { CopyMem((APTR)pr->PointerMatrix, p->own, sizeof(pr->PointerMatrix)); p->own[0] = p->own[1] = p->own[POINTERSIZE - 2] = p->own[POINTERSIZE - 1] = 0; n.es_SimpleSprite.posctldata = p->own; n.es_SimpleSprite.height = (POINTERSIZE - 4) / 2; x = pr->XOffset; y = pr->YOffset; }
    p->x = x; p->y = y; p->exact = exact; { struct scr *s; again = p->res != res || p->yres != yres; p->res = res; p->yres = yres; s = under(ib); p->twice = yres == POINTERYRESN_HIGH || yres == POINTERYRESN_HIGHASPECT ? FALSE : yres > 3 ? !s || !s->lines : TRUE; vp = where(ib, p, &x, &y); } n.es_SimpleSprite.x = p->now->es_SimpleSprite.x = x; n.es_SimpleSprite.y = p->now->es_SimpleSprite.y = y; n.es_SimpleSprite.num = 0; new = p->now == p->two ? p->two + 1 : p->two; *new = n; t[0].ti_Tag = TAG_DONE;
    if (!p->on) { t[0].ti_Tag = GSTAG_SPRITE_NUM; t[0].ti_Data = 0; t[1].ti_Tag = TAG_DONE; if (GetExtSpriteA(new, t) != 0) { if (made) FreeSpriteData(made); return; } p->on = TRUE; t[0].ti_Tag = TAG_DONE; }
    t[0].ti_Tag = GSTAG_SCANDOUBLED; t[0].ti_Data = p->twice; t[1].ti_Tag = TAG_DONE; ChangeExtSpriteA(vp, p->now, new, t); p->now = new; if (p->made) { WaitTOF(); FreeSpriteData(p->made); } p->made = made; i_pmove(ib); if (again) { if (i_ptrres(ib)) i_rethink(ib, FALSE); i_pmove(ib); }
}
void i_pinit(struct IntBase *ib)
{
    struct ptr *p = AllocMem(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR); UWORD *m = AllocMem(POINTERSIZE * 2 + sizeof(glass), MEMF_CHIP | MEMF_CLEAR); if (!p || !m) return; p->own = m; p->busy = m + POINTERSIZE; CopyMem((APTR)glass, p->busy, sizeof(glass)); p->res = POINTERXRESN_LORES; p->now = p->two; ib->ptr = p; i_pshow(ib);
}
/* What comes back is the bitmap that is not needed any more: that of the usual pointer at once, for the sprite is a copy; that of the busy one when the next comes, -1 if there was none. 0: did not work */
ULONG i_newpointer(struct IntBase *ib, const APTR data)
{
    const struct ptrset *d = data; struct ptr *p = ib->ptr; struct ExtSprite *s, *old; struct TagItem t[2]; struct BitMap *was; WORD k = d->which != 0; if (!p || !d->bitmap) return 0;
    t[0].ti_Tag = SPRITEA_Width; t[0].ti_Data = d->words * 16; t[1].ti_Tag = TAG_DONE; if (!(s = AllocSpriteDataA(d->bitmap, t))) return 0; old = p->set[k].s; was = p->set[k].from; p->set[k].s = s; p->set[k].x = d->x; p->set[k].y = d->y; p->set[k].from = d->bitmap; i_pshow(ib); if (old) { WaitTOF(); FreeSpriteData(old); }
    return k ? was ? (ULONG)was : ~0UL : (ULONG)d->bitmap;
}
void i_oldpointer(struct IntBase *ib) { struct ptr *p = ib->ptr; struct ExtSprite *old; if (!p || !(old = p->set[0].s)) return; p->set[0].s = NULL; i_pshow(ib); WaitTOF(); FreeSpriteData(old); }

/* the times of the settings go to input.device */
void i_repeat(struct IntBase *ib)
{
    struct MsgPort *p; struct timerequest *r; if (!ib->running || !(p = CreateMsgPort())) return;
    if ((r = CreateIORequest(p, sizeof(*r)))) {
        if (!OpenDevice("input.device", 0, (struct IORequest *)r, 0)) {
            r->tr_node.io_Command = IND_SETTHRESH; r->tr_time = *(struct timeval *)&ib->prefs.KeyRptDelay; DoIO((struct IORequest *)r); r->tr_node.io_Command = IND_SETPERIOD; r->tr_time = *(struct timeval *)&ib->prefs.KeyRptSpeed; DoIO((struct IORequest *)r); CloseDevice((struct IORequest *)r);
        } DeleteIORequest((struct IORequest *)r);
    } DeleteMsgPort(p);
}
