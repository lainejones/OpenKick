/* SPDX-License-Identifier: MPL-2.0 */
/* the input handler: what it keeps between two events. It runs in the task of input.device; ib->lock is held for all of these */
#include <devices/inputevent.h>
#include <intuition/cghooks.h>
#include <intuition/sghooks.h>
enum { IDLE, GADGET, SYSTEM, DRAG, SIZE, SCREENBAR, SCREENDEPTH, VERIFY, MENU, REQWAIT };       /* what the mouse is doing */
#define ECHOS 32
struct inp {
    UBYTE state, shown, right, left, ticks, moved, pad[2]; UWORD qual;                 /* right, left: these buttons are down as Amiga and Alt */
    struct Window *w; struct Gadget *g; struct Requester *r; struct Screen *s;          /* whose it is */
    struct Gadget *knob;                    /* the slider whose knob is held */
    WORD x, y, gx, gy, dx, dy, rx, ry, hx, hy, waited; struct Rectangle lim; UBYTE limited, sel; struct IBox out;               /* where it began, how far the pointer may go (in the screen), the outline */
    struct RastPort rp; struct Window *want, *zip; struct IntuiMessage *ver;            /* a window to make active, one to zoom, a message that has to come back first */
    UBYTE *work; ULONG room; struct Hook *edit, std; struct Window *helpw; APTR help; UWORD helpcode;
    struct InputEvent echo[ECHOS]; UWORD put, got;                                      /* events of our own for the handlers below */
    struct Window *mw; struct Menu *strip, *menu; struct MenuItem *item, *sub; UWORD first, last, mpen, bpen; UBYTE mask, waits, mup, hot; struct Layer_Info *li; struct Image *key;      /* menus */
    struct box { struct BitMap *under; struct Layer *l; struct IBox b; } box[3]; struct MenuItem *hi;
    struct Window *dmw, *late; ULONG dms, dmm; WORD dmx, dmy;                                          /* the right button went down in this window, which has a double menu requester; a MENUNULL that waits until it is no double click */
};
void i_event(struct IntBase *ib, UWORD cls, UWORD sub, UWORD code, APTR addr);          /* for the handlers below */
void i_abort(struct IntBase *ib);               /* the active gadget goes, whatever it does */
void i_gone(struct IntBase *ib, struct Window *w); /* this window closes */
void i_want(struct IntBase *ib, struct Window *w);      /* this one is to be active, as soon as nothing is held */
LONG i_count(struct Window *w, ULONG cls, UWORD qual);  /* messages that are still out */
BOOL i_back(struct inp *in);                    /* the message came back, or none is out */
BOOL i_key(struct IntBase *ib, struct InputEvent *e, UBYTE *c);        /* a key that is one character */
ULONG i_go(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *g, struct InputEvent *e);     /* 0: it stays active */
struct Gadget *i_hit(struct IntBase *ib, struct Window *w, struct Requester **r, BOOL help);      /* r: gets the requester that it is in */
/* gadact.c: the three old kinds. what: GM_GOACTIVE, GM_HANDLEINPUT, GM_GOINACTIVE */
ULONG i_act(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, ULONG what, struct InputEvent *e, WORD mx, WORD my, LONG *term);
BOOL i_knob(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, WORD mx, WORD my, BOOL start);
ULONG i_type(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, struct InputEvent *e, WORD mx, WORD my, LONG *term, ULONG what);
void i_paint(struct IntBase *ib, struct GadgetInfo *gi, struct Gadget *g, LONG how);
struct Hook *i_stdedit(struct IntBase *ib);
BOOL i_twice(struct IntBase *ib);               /* the right button now would be a double click */
/* menu.c */
/* v >> by. In assembler, as amiga-gcc 6.5 makes a shift of all 32 bits of it (asr.l) without filling the upper half first, and what was there comes down into the value: tools/halfcheck.py */
static inline WORD i_shr(WORD v, WORD by) { __asm("asr.w %1,%0" : "+d" (v) : "d" (by) : "cc"); return v; }
void i_menudown(struct IntBase *ib, struct Window *w); void i_menumove(struct IntBase *ib); void i_menuclick(struct IntBase *ib, BOOL down); void i_menuup(struct IntBase *ib); void i_menuexpired(struct IntBase *ib); void i_menupoll(struct IntBase *ib); BOOL i_menukey(struct IntBase *ib, struct Window *w, struct InputEvent *e);
/* others */
LONG i_DoubleClick(register ULONG s R(d0), register ULONG u R(d1), register ULONG s2 R(d2), register ULONG u2 R(d3), IB);
void i_scale(const struct Screen *s, WORD *x, WORD *y);
void i_tick(IB); void i_MoveWindow(register struct Window *w R(a0), register WORD dx R(d0), register WORD dy R(d1), IB); void i_SizeWindow(register struct Window *w R(a0), register WORD dx R(d0), register WORD dy R(d1), IB); void i_ZipWindow(register struct win *w R(a0), IB);
void i_WindowToFront(register struct Window *w R(a0), IB); void i_WindowToBack(register struct Window *w R(a0), IB); void i_MoveScreen(register struct Screen *s R(a0), register WORD dx R(d0), register WORD dy R(d1), IB); LONG i_WBenchToFront(IB);
void i_DisplayBeep(register struct scr *s R(a0), IB); void i_GadgetMouse(register struct Gadget *g R(a0), register struct GadgetInfo *gi R(a1), register WORD *at R(a2), IB);
