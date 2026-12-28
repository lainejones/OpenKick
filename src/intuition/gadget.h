/* SPDX-License-Identifier: MPL-2.0 */
/* gadgets, shared by gadget.c, gadclass.c and the windows */
#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <intuition/sghooks.h>
struct gi { struct GadgetInfo gi; struct RastPort rp, own; struct Region *clip; };      /* rp: as gadgets get it; own: for one gadget to spoil */
void i_ginfo(struct IntBase *ib, struct gi *c, struct Window *w, struct Requester *r, const struct Gadget *g);
void i_gbox(const struct IBox *dom, const struct Gadget *g, struct IBox *b);            /* where it is in its layer */
void i_gdraw(struct IntBase *ib, struct gi *c, struct Gadget *g, LONG how);             /* the layer is locked */
void i_glist(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *g, LONG n, UWORD only);     /* from the last to the first; only: those with one of these bits in Activation */
void i_gadded(struct IntBase *ib, struct Window *w, struct Requester *r, struct Gadget *g, LONG n);
void i_gdamage(struct IntBase *ib, struct Window *w, WORD dw, WORD dh);
void i_gsized(struct IntBase *ib, struct Window *w, WORD dw, WORD dh, BOOL before);     /* a new size: what hangs at the right or the bottom goes away, and is told its new place */
void i_system(struct IntBase *ib, struct Window *w, struct RastPort *rp, struct Gadget *g);
void i_prop(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, struct Gadget *g, LONG how);
void i_string(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, struct Gadget *g);
void i_ghost(struct IntBase *ib, const struct GadgetInfo *gi, struct RastPort *rp, const struct IBox *b);
#define RELS (GFLG_RELRIGHT | GFLG_RELBOTTOM | GFLG_RELWIDTH | GFLG_RELHEIGHT | GFLG_RELSPECIAL)
#define USERS -3                                /* for n: all but the system gadgets */
#define KIND(g) ((g)->GadgetType & GTYP_GTYPEMASK)
/* one that is in the border goes with it: another picture when the window is not active */
static inline BOOL i_pale(const struct Gadget *g, const struct GadgetInfo *gi) { return g->Activation & (GACT_RIGHTBORDER | GACT_LEFTBORDER | GACT_TOPBORDER | GACT_BOTTOMBORDER) && gi->gi_Window && !(gi->gi_Window->Flags & WFLG_WINDOWACTIVE); }
