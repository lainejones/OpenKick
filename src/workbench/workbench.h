/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library, shared by its parts. No global data: this goes into a ROM. `wb' is the base; only the process "Workbench" touches windows and icons */
#define SysBase (*(struct ExecBase **)4)
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <dos/exall.h>
#include <dos/datetime.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/classes.h>
#include <intuition/icclass.h>
#include <intuition/imageclass.h>
#include <intuition/gadgetclass.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/regions.h>
#include <libraries/gadtools.h>
#include <utility/tagitem.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#define R(r) __asm(#r)

struct Kept; struct Drag;
struct WB { struct Library lib; UWORD pad; struct Library *dos, *icon, *util, *lay, *ib; struct GfxBase *gfx; struct Library *gt; struct Process *proc; struct MsgPort *port; BPTR path; struct Screen *scr; struct DrawInfo *di; struct MinList dirs; struct TextFont *font, *lfont, *newfont[2]; UBYTE nfront, nback, nmode, front, behind, mode, pens;
    ULONG clicks, clickm, says, saym; struct Ico *last; BOOL quit, backdrop; UBYTE sep, nosep; UWORD running, mem /* the title has the memory in it, not a message */; ULONG seq; struct Menu *menu; APTR vi; struct Dir *act; struct Kept *kept; struct MinList apps; struct SignalSemaphore sem; struct MsgPort *replies; BOOL changed; UWORD out; struct Drag *drag; struct Ico *grab; WORD gx, gy; char say[128], lastsay[128]; struct Library *loc; struct Catalog *cat; const char **text;
    struct Back *fill[4] /* 2, 3: struct FontMsg */; struct SignalSemaphore fillsem; struct Hook back[2]; UBYTE refill; const char **texts; };     /* back.c, text.c */
/* a drawer that was open when the screen went */
struct Kept { struct Kept *next; BPTR lock; WORD x, y, w, h; UBYTE view, all, setview, setshow; };
/* what a line of a list says */
struct Stat { LONG type, size, prot; struct DateStamp date; };
enum { V_ICON = 1, V_NAME, V_DATE, V_SIZE };       /* as in an icon's drawer data: 0 is not decided there */
#define LINE 38     /* letters behind the name */
#define WBSIZE 640  /* entry.S makes that much */
typedef char wbsize_[sizeof(struct WB) <= WBSIZE ? 1 : -1];
#define DOS_BASE_NAME wb->dos
#define ICON_BASE_NAME wb->icon
#define UTILITY_BASE_NAME wb->util
#define LAYERS_BASE_NAME wb->lay
#define INTUITION_BASE_NAME wb->ib
#define GRAPHICS_BASE_NAME wb->gfx
#define GADTOOLS_BASE_NAME wb->gt
#include <inline/exec.h>
#include <inline/dos.h>
#include <inline/icon.h>
#include <inline/utility.h>
#include <inline/layers.h>
#include <inline/intuition.h>
#include <inline/graphics.h>
#include <inline/gadtools.h>
#define BASE register struct WB *wb R(a6)
#define W struct WB *wb
#define T(...) ((struct TagItem *)(ULONG[]){ __VA_ARGS__, TAG_DONE })
#define NEWLIST(l) do { struct List *l_ = (l); l_->lh_Head = (struct Node *)&l_->lh_Tail; l_->lh_Tail = NULL; l_->lh_TailPred = (struct Node *)&l_->lh_Head; } while (0)
#define EACH(n, l) for (n = (APTR)((struct MinList *)(l))->mlh_Head; ((struct MinNode *)n)->mln_Succ; n = (APTR)((struct MinNode *)n)->mln_Succ)

/* an icon: x, y, w, h is its frame, seen from the drawer's origin; the name is centred below. sel: 0 or a number that says in which order they were selected. lock: only for an icon that was left out, whose window is the Workbench's: the drawer it belongs to */
struct Ico { struct MinNode n; struct DiskObject *d; struct App *app; struct Dir *in, *win; BPTR lock; LONG x, y; WORD w, h, tw; ULONG sel; UBYTE type, len, placed, drawn, list, sp, bare, cw; struct Stat s; LONG sx, sy; char name[108]; };       /* bare: a file without an icon of its own (All Files). list, sx, sy, sp: list.c */
/* a window with icons. lock: the drawer, 0 for the Workbench window */
struct Dir { struct MinNode n; struct Window *w; BPTR lock; struct Ico *from; struct MinList icons; LONG ox, oy, minx, miny, maxx, maxy; struct Gadget *g[6]; struct Image *im[6]; char title[180], name[108]; struct Dir *up; UBYTE view, all, setview, setshow; };       /* view, all: how it is shown; set...: what the user or the drawer's icon said, 0 for nothing */
/* a program that was started: the message comes back when it ends */
struct App { struct MinNode n; UWORD type; UBYTE gone, shown; ULONG id, user; struct MsgPort *port; BPTR lock; struct DiskObject *d; struct Window *w; struct Ico *ico; char text[1]; };     /* app.c */
#define UPDATE 100   /* App.type for UpdateWorkbench */
struct AppMsg { struct AppMessage m; struct WBArg a[1]; };
struct Run { struct WBStartup m; BPTR dir, in, out; struct WBArg a[1]; };

char *w_nodisk(struct Ico *i);
extern const char w_names[], w_wbname[], w_wblib[];
/* text.c: w_text gives a text by its number in sys/workbench.catalog; w_format knows %s, %ld, %lD (8,135,272), %lc */
const char *w_text(W, LONG n); void w_language(W), w_newlanguage(W), w_nolanguage(W); void w_format(W, char **p, const char *fmt, const LONG *arg);
char *w_prints(W, char *to, LONG size, const char *fmt, ...);
char *w_number(W, char *to, ULONG n);
/* icons.c */
void w_volumes(W, struct Dir *d), w_read(W, struct Dir *d), w_freeicons(W, struct Dir *d), w_measure(W, struct Ico *i), w_drawicon(W, struct Dir *d, struct Ico *i), w_turned(W, struct RastPort *r, struct Image *im, LONG x, LONG y, LONG w, LONG h), w_place(W, struct Dir *d), w_extent(struct Dir *d), w_drop(W, struct Ico *i), w_tell(W, BPTR lock, const char *name, BOOL there), w_cleanup(W, struct Dir *d), w_show(W, struct Dir *d), w_leftout(W, BPTR lock, const char *name);
struct Ico *w_add(W, struct Dir *d, BPTR home, const char *name); BPTR w_home(struct Ico *i); struct Dir *w_root(W);
struct Ico *w_at(W, struct Dir *d, LONG x, LONG y);
struct Ico *w_take(W, struct Dir *d, const char *name, struct DiskObject *o); BOOL w_isout(W, BPTR home, const char *name);
/* list.c */
void w_stat(W, BPTR home, struct Ico *i), w_list(W, struct Dir *d), w_unlist(W, struct Ico *i), w_line(W, struct Dir *d, struct Ico *i, LONG x, LONG y), w_view(W, struct Dir *d, WORD v), w_all(W, struct Dir *d, BOOL all), w_howto(struct Dir *d, struct DiskObject *o);
LONG w_reach(struct Image *i, BOOL v);
/* window.c */
struct Dir *w_opendir(W, struct Ico *from, BPTR lock); struct DiskObject *w_diskicon(W, BPTR lock); void w_update(W, struct Dir *d), w_select(W, struct Dir *d, struct Ico *i, BOOL on), w_unselect(W, struct Ico *but), w_poll(W); void w_closedir(W, struct Dir *d), w_draw(W, struct Dir *d), w_one(W, struct Dir *d, struct Ico *i), w_scrollbars(W, struct Dir *d), w_memory(W), w_message(W, struct Dir *d, struct IntuiMessage *m), w_inner(struct Dir *d, struct Rectangle *r), w_patch(W, struct Dir *d, struct Ico *i, LONG x, LONG y), w_busy(W, BOOL on), w_title(W, struct Dir *d, BOOL disk);
/* menu.c */
BOOL w_menus(W), w_strip(W); void w_newstrip(W), w_menustate(W), w_menu(W, struct Dir *d, UWORD code), w_quit(W);
/* launch.c */
void w_open(W, struct Ico *hit), w_ended(W, struct Run *r), w_startup(W), w_args(W, struct WBArg *a, struct Ico **l, LONG n), w_freeargs(W, struct WBArg *a, LONG n), w_diskcopy(W, struct Ico *from, struct Ico *to), w_diskprog(W, const char *prog, struct Ico *from, struct Ico *to); struct Ico **w_selected(W, LONG *n);
/* app.c */
void w_apps(W, BOOL draw), w_send(W, struct App *a, struct Ico **l, LONG n, LONG x, LONG y), w_replies(W);
/* back.c */
void w_fonts(W), w_namepens(W, struct RastPort *r), w_backs(W), w_refill(W), w_wake(W), w_backset(W, struct Dir *d); struct Hook *w_backhook(W, struct Dir *d);
/* drag.c */
void w_dragto(W, LONG x, LONG y), w_dragshow(W, BOOL on), w_dragend(W, BOOL drop), w_leave(W), w_putaway(W);
/* files.c */
struct Put { BOOL at; LONG x, y; };
struct Ico *w_into(W, struct Ico *i, BPTR to, struct Put *p); void w_copy(W), w_snapshot(W, struct Ico *i, BOOL place), w_snapwin(W, struct Dir *d, BOOL all); LONG w_backdrop(W, BPTR home, const char *name, WORD what);
void w_config(W, struct Window *w);          /* the settings: NULL reads them, else they are written */
void w_failed(W, LONG what, const char *name, LONG err); LONG w_longest(W, BPTR dir), w_move(W, BPTR from, BPTR to, const char *name, const char *as, const char *tail); BOOL w_there(W, BPTR dir, const char *name, const char *tail), w_setstack(W, BPTR dir, const char *name, ULONG stack);
/* remove.c */
LONG w_remove(W, BPTR home, const char *name, BOOL keep); void w_gone(W, struct Ico *i), w_delete(W), w_empty(W), w_formatdisk(W), w_rename(W), w_newdrawer(W, struct Dir *d), w_information(W);
/* info.c */
ULONG w_callinfo(BPTR lock, const char *name, struct Screen *s, W);       /* entry.S: WBInfo through the library's table, as somebody may have patched it */
void w_UpdateWorkbench(register const char *name R(a0), register BPTR lock R(a1), register LONG action R(d0), BASE);
/* ask.c */
void w_say(W, const char *fmt, ...); LONG w_ask(W, const char *title, const char *text, const char *gads, ...); BOOL w_asktext(W, const char *title, const char *text, const char *label, char *buf, LONG size); void w_about(W);
#define w_print(...) w_prints(wb, __VA_ARGS__)

