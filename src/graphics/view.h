/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: what the parts for views share */
#include <graphics/view.h>
#include <graphics/copper.h>
#include <graphics/monitor.h>
/* a record of the display database: the monitors under the root, their modes under them. `more` and `data` are a tag list with the pieces of data behind it. The last two are only ours */
typedef struct Record { struct Record *next, *prev, *child, *parent; ULONG id, more, *data, bits, free[2]; struct Rectangle scan; ULONG mine; UWORD absent, pad; } Record;
Record *g_FindDisplayInfo(register ULONG id R(d0), register struct GfxBase *GfxBase R(a6));
ULONG g_GetVPModeID(register struct ViewPort *vp R(a0), register struct GfxBase *GfxBase R(a6));
struct QueryHeader *g_chunk(Record *r, ULONG tag);
UWORD g_hardware(const struct ViewPort *vp);
const struct MonitorSpec *g_monitor(struct GfxBase *GfxBase, const struct View *view);
UBYTE g_chips(void);
void g_beam(struct GfxBase *GfxBase, struct MonitorSpec *m);
BOOL g_start(struct GfxBase *GfxBase, BOOL run);
BOOL g_modes(struct GfxBase *GfxBase);
struct TagItem *g_nexttag(struct TagItem **t);
struct ExtendedNode *g_GfxLookUp(register APTR p R(a0), register struct GfxBase *GfxBase R(a6));
ULONG g_VideoControl(register struct ColorMap *cm R(a0), register struct TagItem *t R(a1), register struct GfxBase *GfxBase R(a6));
/* monitors whose lines are not those of a television: the chips count them by themselves */
#define PROGRAMMED(m) ((m)->ms_Flags & REQUEST_SPECIAL)
#ifndef DOUBLE_SPRITES
#define DOUBLE_SPRITES 0x10
#endif
typedef struct { UWORD res, lace, dual, scan, planes, fm, left, right, top, bottom, start, stop, con1; WORD mod[2], row[2]; ULONG at[8]; } Geometry;
LONG g_geometry(struct GfxBase *GfxBase, const struct View *view, const struct ViewPort *vp, Geometry *g);
struct CopIns *g_fetch(const Geometry *g, struct CopIns *i);
void g_FreeCopList(register struct CopList *x0 R(a0));
void g_SetRGB4CM(register struct ColorMap *c R(a0), register WORD n R(d0), register UBYTE r R(d1), register UBYTE g R(d2), register UBYTE b R(d3));
void g_SetRGB32CM(register struct ColorMap *c R(a0), register ULONG n R(d0), register ULONG r R(d1), register ULONG g R(d2), register ULONG b R(d3));
UWORD g_lines(struct GfxBase *GfxBase, const struct MonitorSpec *m, UWORD n, UWORD modes);
ULONG g_CalcIVG(register struct View *v R(a0), register struct ViewPort *vp R(a1), register struct GfxBase *GfxBase R(a6));
BOOL g_rescroll(struct GfxBase *GfxBase, struct ViewPort *vp, Geometry *g);
LONG g_VBeamPos(void);
void g_poke(struct CopList *cl, struct CopIns *i, UWORD l, UWORD s);
struct CopList *g_UCopperListInit(register struct UCopList *u R(a0), register LONG n R(d0));
LONG g_CMove(register struct UCopList *u R(a1), register LONG a R(d0), register LONG v R(d1));
LONG g_CWait(register struct UCopList *u R(a1), register LONG v R(d0), register LONG h R(d1));
void g_CBump(register struct UCopList *u R(a1));
void g_above(struct GfxBase *GfxBase);
void g_mine(struct GfxBase *GfxBase, struct ViewPort *vp);
