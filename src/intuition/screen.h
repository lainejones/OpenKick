/* SPDX-License-Identifier: MPL-2.0 */
/* what a screen of ours has behind the public part. Programs see struct Screen only */
#include <graphics/displayinfo.h>
#include <graphics/videocontrol.h>
#include <graphics/monitor.h>
#include <graphics/view.h>
#include <graphics/rpattr.h>
#include <graphics/layers.h>
#include <utility/hooks.h>
#define PENS 12                                 /* as in 3.1; the NDK counts one more */
struct scr {
    struct Screen s; struct DrawInfo di; UWORD pens[PENS + 1]; struct RasInfo ras, ras2; struct TextAttr font; struct ViewPortExtra *vpe; struct Rectangle clip; BOOL fine; struct PubScreenNode *pub; struct scr *parent; /* below: how far under it */
    struct ExtGadget depth, bar; struct Image *img, *wimg[4]; /* wimg: its windows' depth, zoom, size, close */ ULONG id, monitor; WORD below; UBYTE beep, made, fixed, exclusive, tight, speed, lores, lines; /* the last three: pointers in it, i_speed(): how long a pixel is and one of 320 across, 1 = 140, 2 = 70, 3 = 35 ns; how many lines are one of 256, as a shift */
    UBYTE plain; /* it has the font of the Workbench (SA_SysFont 1), its windows then have the default font */
};
#define SCR(s) ((struct scr *)(s))
#define BEEPTICKS 7                             /* frames the background flashes */
LONG i_rethink(struct IntBase *ib, BOOL all);   /* works out who is visible, builds and shows the display; the lock is held */
void i_speed(struct IntBase *ib, struct scr *s); BOOL i_ptrres(struct IntBase *ib);     /* pointer.c */
void i_keep(struct scr *s); void i_place(struct scr *s, LONG x, LONG y);
void i_title(struct IntBase *ib, struct scr *s);
void i_order(struct IntBase *ib, struct scr *s, BOOL front);
struct Screen *i_wbench(struct IntBase *ib);    /* the Workbench screen if it is open */
struct PubScreenNode *i_pubnode(struct IntBase *ib, const char *name);
void i_nopub(struct IntBase *ib, struct scr *s);
struct Screen *i_OpenWorkBench(IB); void i_DrawImageState(register struct RastPort *rp R(a0), register struct Image *im R(a1), register WORD x R(d0), register WORD y R(d1), register ULONG state R(d2), register struct DrawInfo *di R(a2), IB);
APTR i_NewObjectA(register Class *cl R(a0), register char *id R(a1), register struct TagItem *tags R(a2), IB); ULONG i_SetAttrsA(register APTR o R(a0), register struct TagItem *tags R(a1), IB); void i_DisposeObject(register APTR o R(a0), IB);
struct Screen *i_LockPubScreen(register const char *name R(a0), IB); void i_UnlockPubScreen(register const char *name R(a0), register struct scr *s R(a1), IB);
LONG i_CloseScreen(register struct scr *s R(a0), IB); void i_ScreenDepth(register struct scr *s R(a0), register ULONG flags R(d0), register APTR res R(a1), IB);
#define LOCK ObtainSemaphore(&ib->lock)
#define UNLOCK ReleaseSemaphore(&ib->lock)
