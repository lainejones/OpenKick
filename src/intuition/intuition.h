/* SPDX-License-Identifier: MPL-2.0 */
/* intuition.library, shared by its parts. No global data: this goes into a ROM. Every call has the base as `ib` */
#define SysBase (*(struct ExecBase **)4)
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/classes.h>
#include <intuition/imageclass.h>
#include <intuition/icclass.h>
#include <intuition/screens.h>
#include <intuition/preferences.h>
#include <exec/semaphores.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <utility/tagitem.h>
#include <devices/timer.h>
#define R(r) __asm(#r)
/* what IPrefs says (settings.c). ctl.patience: tenths of a second that a program may take to answer a verify message */
struct wbmode { ULONG id; UWORD w, h, depth, flags; };
struct setup { struct wbmode mode; UWORD rgb[11][3], pens[2][12]; struct { UWORD patience; WORD drag; ULONG flags; UBYTE key[4]; } ctl; struct TextAttr font; struct TextFont *open; char name[32]; UBYTE haspens[2]; };
struct IntBase { struct IntuitionBase pub; struct GfxBase *gfx; struct Library *utility; struct timeval dblclick;
    const char *sysreq;     /* at $60 as in 3.1: locale.library writes the title of a requester in the user's language here (tests/deutsch.py) */
    struct MinList classes;
    struct Library *layers; struct SignalSemaphore lock; struct List pubs; struct PubScreenNode *defpub; ULONG monitor; UWORD pubmodes; struct Preferences prefs; Class *gadgets; struct inp *in; struct Library *keymap; struct MsgPort *wbport; struct ptr *ptr; UBYTE running, pad; struct setup set; struct Task *wbtask; struct TextFont *deflt; };      /* tests/ourint.h has this too */
#define GRAPHICS_BASE_NAME ib->gfx
#define UTILITY_BASE_NAME ib->utility
#define LAYERS_BASE_NAME ib->layers
#include <inline/exec.h>
#include <inline/graphics.h>
#include <inline/utility.h>
#include <inline/layers.h>
#define IB register struct IntBase *ib R(a6)
#define DISPATCHER(n) ULONG n(register Class *cl R(a0), register Object *o R(a2), register ULONG *m R(a1))      /* the base is in h_Data of the built in class */

/* a message to an object, as if it were of class c */
static inline ULONG coerce(Class *c, APTR obj, APTR msg)
{
    register ULONG d0 __asm("d0"); register Class *a0 __asm("a0") = c; register APTR a1 __asm("a1") = msg; register APTR a2 __asm("a2") = obj;
    __asm volatile ("jsr (%4)" : "=r" (d0), "+r" (a0), "+r" (a1) : "r" (a2), "a" (c->cl_Dispatcher.h_Entry) : "d1", "cc", "memory"); return d0;
}
static inline ULONG send(APTR obj, APTR msg) { return coerce(OCLASS(obj), obj, msg); }
static inline ULONG super(Class *c, APTR obj, APTR msg) { return coerce(c->cl_Super, obj, msg); }

void i_pinit(struct IntBase *ib); void i_pshow(struct IntBase *ib); void i_pmove(struct IntBase *ib); void i_repeat(struct IntBase *ib);     /* pointer.c */
ULONG i_newpointer(struct IntBase *ib, const APTR data); void i_oldpointer(struct IntBase *ib);     /* a picture from the settings; the one of struct Preferences again */
void i_settings(struct IntBase *ib); void i_oldplace(struct IntBase *ib); void i_colour(struct IntBase *ib, struct ColorMap *cm, struct ViewPort *v, WORD to, WORD n); void i_oldcolours(struct IntBase *ib, const struct Preferences *was);
void i_screens(IB);                             /* the view and the lists, at the start, before the first screen */
void i_classes(IB);                             /* makes the built in ones, at the start */
Class *i_addclass(struct IntBase *ib, const char *id, Class *above, ULONG size, APTR entry); void i_gadclasses(struct IntBase *ib, Class *root);
void i_tell(struct IntBase *ib, APTR target, struct TagItem *map, const struct opUpdate *u);
void i_texts(struct IntBase *ib, struct RastPort *rp, const struct IntuiText *t, WORD x, WORD y, LONG pen); ULONG i_GetAttr(register ULONG id R(d0), register APTR o R(a0), register ULONG *to R(a1), IB);
void i_DrawImage(register struct RastPort *rp R(a0), register struct Image *im R(a1), register WORD x R(d0), register WORD y R(d1), IB); void i_DrawBorder(register struct RastPort *rp R(a0), register struct Border *b R(a1), register WORD x R(d0), register WORD y R(d1), IB);
void i_PrintIText(register struct RastPort *rp R(a0), register struct IntuiText *t R(a1), register WORD x R(d0), register WORD y R(d1), IB); LONG i_IntuiTextLength(register struct IntuiText *t R(a0), IB);
DISPATCHER(i_image); DISPATCHER(i_frame); DISPATCHER(i_fill); DISPATCHER(i_itext); DISPATCHER(i_sys); void classic(struct IntBase *ib, struct RastPort *rp, const struct Image *im, WORD x, WORD y); DISPATCHER(i_pointer); DISPATCHER(i_ic); DISPATCHER(i_model);
void i_topaz(IB, UBYTE high);
