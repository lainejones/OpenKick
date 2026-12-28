/* SPDX-License-Identifier: MPL-2.0 */
/* gadtools.library, shared by its parts. No global data: this goes into a ROM. Every call has the base as `gb`, in a6 */
#define SysBase (*(struct ExecBase **)4)
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/imageclass.h>
#include <intuition/gadgetclass.h>
#include <intuition/cghooks.h>
#include <intuition/sghooks.h>
#include <intuition/screens.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/text.h>
#include <graphics/layers.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>
#include <libraries/gadtools.h>
#include <devices/inputevent.h>
#define R(r) __asm(#r)

struct GB { struct Library lib; UWORD pad; struct IntuitionBase *ib; struct GfxBase *gfx; struct Library *util; Class *img, *pal; struct Gadget *held; struct Window *win; WORD wait, pad2; };    /* held: the part that the mouse button is on, in win; there is only one mouse */
#define INTUITION_BASE_NAME gb->ib
#define GRAPHICS_BASE_NAME gb->gfx
#define UTILITY_BASE_NAME gb->util
#include <inline/exec.h>
#include <inline/graphics.h>
#include <inline/utility.h>
#include <inline/intuition.h>
#define BASE register struct GB *gb R(a6)
#define G struct GB *gb
#define T(...) ((struct TagItem *)(ULONG[]){ __VA_ARGS__, TAG_DONE })
#define DISPATCHER(n) ULONG n(register Class *cl R(a0), register Object *o R(a2), register ULONG *m R(a1))

struct vi { struct Screen *scr; struct DrawInfo *di; const UWORD *pens; };
typedef struct ExtGadget Gad;

/* a message to an object, as if it were of the class above */
static inline ULONG super(Class *c, APTR obj, APTR msg)
{
    register ULONG d0 __asm("d0"); register Class *a0 __asm("a0") = c->cl_Super; register APTR a1 __asm("a1") = msg; register APTR a2 __asm("a2") = obj;
    __asm volatile ("jsr (%4)" : "=r" (d0), "+r" (a0), "+r" (a1) : "r" (a2), "a" (c->cl_Super->cl_Dispatcher.h_Entry) : "d1", "cc", "memory"); return d0;
}

/* what follows the struct ExtGadget. A gadget of a program may be several of intuition's; `main` is the one the program knows, and the last of them */
enum { MAIN, PROP, LESS, MORE, ROWS, CHOICE };
struct part { UBYTE kind, part; UWORD n; Gad *main; struct Image *im; };
struct gt {
    struct part p; struct vi *vi; struct TextFont *font; struct IntuiText it[2]; struct TextAttr ta[2]; char *label;    /* label: ours, without the mark for the underlined letter; NULL: no label */
    Gad *prop, *less, *more, *rows, *first; UBYTE imm, rel, vert, border, where, style;                                                   /* first: of the MX buttons */
    union {
        struct { const char *text; char *own; LONG num; const char *fmt; UWORD max; UBYTE fpen, bpen, jam2, just, clip; WORD x, w; } t;          /* text, number. x, w: what was drawn last */
        struct { WORD min, max, level; UWORD len, just; WORD x, y, w; const char *fmt; LONG (*func)(struct Gadget *, LONG); } s;                  /* slider */
        struct { UWORD top, total, visible; } c;                                                                                                /* scroller */
        struct { struct List *list; LONG top, total, sel; WORD lines, high, gap; struct Gadget *str; struct Hook *hook; UBYTE show, only, mask, hit; } l;       /* list view. show: the chosen one stays chosen. hit: the mouse has been on a line */
        struct { const char **labels; WORD active, count; } y;                                                                                  /* cycle, MX */
        struct { const UBYTE *table; UWORD n; UBYTE color, off, was, mark; WORD cols, rows, cw, ch; } p;                                          /* palette */
        struct { struct StringInfo si; struct StringExtend se; } g;
    } u;
};
#define PART(gb, g) ((struct part *)(((g)->GadgetType & GTYP_GTYPEMASK) == GTYP_CUSTOMGADGET ? INST_DATA(gb->pal, g) : (APTR)((Gad *)(g) + 1)))
#define MAINOF(gb, g) ((struct gt *)PART(gb, PART(gb, g)->main))
#define OURS(g) ((g)->GadgetType & 0x0100)          /* GTYP_GADTOOLS */

/* image.c */
enum { FRAME, RIDGE, SUNK, BUTTON, CYCLE, LEFT, RIGHT, UP, DOWN };
struct img { struct vi *vi; struct gt *gt; UBYTE type; };
struct Image *t_newimage(G, struct vi *vi, struct gt *gt, int type, int x, int y, int w, int h);
void t_bevel(G, struct RastPort *rp, const UWORD *pens, int type, BOOL sunk, int x, int y, int w, int h);
void t_box(G, struct RastPort *rp, int x, int y, int x2, int y2, int pen); void t_ghost(G, struct RastPort *rp, int pen, int x, int y, int w, int h);
int t_fit(G, struct RastPort *rp, const char *s, int len, int w, BOOL back); int t_len(const char *s);
DISPATCHER(t_img);
/* gadget.c */
struct mk { struct GB *gb; const struct NewGadget *ng; const struct TagItem *tags; struct vi *vi; struct TextFont *font; int fh, x, y, w, h, style; ULONG flags; Gad *first, *last; struct gt *m; ULONG kind; };
void t_place(ULONG where, int w, int h, int tw, int fh, int *x, int *y); BOOL t_tag(G, ULONG tag, const struct TagItem *l, LONG *v); int t_width(G, struct TextFont *f, const char *s, int n); void t_free(G, Gad *g); struct Requester *t_req(struct Window *w, struct Gadget *g); void t_redraw(G, Gad *g, struct Window *w, struct Requester *r);
Gad *t_part(struct mk *k, int part, int x, int y, int w, int h, UWORD flags, UWORD act, UWORD type); BOOL t_label(struct mk *k, Gad *g, struct gt *t, const char *s, ULONG place, int dx, int dy, int w, int h);
void t_drawall(G, struct Window *w, struct Requester *r); void t_fmt(G, char *buf, LONG size, const char *fmt, const LONG *arg);
/* the kinds. make: FALSE if it cannot be. set: attributes, also at the start (w is NULL then) */
BOOL t_palmake(struct mk *k); DISPATCHER(t_pal); void t_text(G, Gad *g, struct gt *t, struct RastPort *rp, BOOL clean); void t_level(G, Gad *g, struct gt *t, struct RastPort *rp, BOOL clean);
void t_prop(G, struct gt *t, struct Window *w, struct Requester *r); LONG t_fromprop(G, struct gt *t); void t_rows(G, struct gt *t, struct RastPort *rp, int from, int n); LONG t_count(struct gt *t);
void t_scroll(G, struct gt *t, struct Window *w, struct Requester *r, LONG top); void t_choose(G, struct gt *t, struct Window *w, struct Requester *r, LONG n); void t_mx(G, struct gt *t, struct Window *w, struct Requester *r, LONG n);
void t_SetGadgetAttrsA(register struct Gadget *g R(a0), register struct Window *w R(a1), register struct Requester *r R(a2), register const struct TagItem *l R(a3), BASE);
