/* SPDX-License-Identifier: MPL-2.0 */
/* what a window of ours has behind the public part. Programs see struct Window only */
struct win {
    struct Window w; struct IntuiMessage *msgs; struct MsgPort *port; struct Window *lend; struct Image *key; APTR pointer; ULONG size; WORD zx, zy, zw, zh; WORD mouseq, rptq; UBYTE keeppos, notify, busy, delay, tablet, help, menuhelp, pad;
    struct ExtGadget gad[0];                    /* as many as it has: depth, zoom, size, close, drag */
};
struct pointer { struct BitMap *bitmap; WORD x, y; UWORD words; UBYTE xres, yres, pad[2]; };       /* what an object of pointerclass has */
struct ext { struct ExtIntuiMessage m; ULONG dead; };              /* as we allocate messages: with the dead keys of a RAWKEY */
#define WIN(w) ((struct win *)(w))
#define TITLED(w) ((w)->BorderTop > (w)->WScreen->WBorTop && ((w)->Title || (w)->Flags & (WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_HASZOOM)))
#define GZZ(w) ((w)->Flags & WFLG_GIMMEZEROZERO)
/* the lock is held for all of these */
void i_border(struct IntBase *ib, struct Window *w, WORD how);      /* the border with all gadgets; TITLE: the title and the gadgets in the upper border; STATE: active or not: the gadgets that touch the border */
#define TITLE 1
#define STATE 2
LONG i_post(struct IntBase *ib, struct Window *w, ULONG cls, UWORD code, APTR addr);
void i_damage(struct IntBase *ib, struct Screen *s, struct Window *done);   /* after every change to the layers of a screen: draws borders again, tells programs. `done`: its border is right already */
void i_activate(struct IntBase *ib, struct Window *w);
struct Window *i_OpenWindowTagList(register const struct NewWindow *nw R(a0), register struct TagItem *tags R(a1), IB); void i_CloseWindow(register struct Window *w R(a0), IB);
/* request.c */
LONG i_request(struct IntBase *ib, struct Requester *r, struct Window *w, BOOL menu); void i_EndRequest(register struct Requester *r R(a0), register struct Window *w R(a1), IB);
struct Requester *i_rof(struct Window *w, struct Layer *l); void i_rfresh(struct IntBase *ib, struct Requester *r);     /* whose layer this is; what is damaged of it is drawn */
void i_rplace(struct IntBase *ib, struct Window *w); void i_rdepth(struct IntBase *ib, struct Window *w, BOOL front); void i_rbefore(struct IntBase *ib, struct Window *w); void i_rclose(struct IntBase *ib, struct Window *w); struct Layer *i_toplayer(struct Window *w);
void i_drain(struct IntBase *ib, struct win *w);
struct Image *i_picture(struct IntBase *ib, struct scr *s, ULONG which, BOOL lores);
