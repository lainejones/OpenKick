/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: what other programs put on the Workbench: icons, menu items, windows that take icons; and their word that a file has changed.
 *
 * The calls only note things in wb->apps, under wb->sem, and wake the Workbench; it does the rest in w_apps(). So nobody has to wait for a Workbench that is waiting itself, for a
 * disk or an answer. A program's DiskObject and port are its own again when the Remove call returns: they are used only under wb->sem while `gone' is not set */
#include "workbench.h"

void w_wake(W) { struct MsgPort *p; Forbid(); wb->changed = TRUE; if ((p = wb->port)) Signal(p->mp_SigTask, 1UL << p->mp_SigBit); Permit(); }
static struct App *make(W, UWORD type, ULONG id, ULONG user, const char *text, struct MsgPort *port)
{
    struct App *a; LONG n = 0; if (!wb->port) return NULL;
    while (text && text[n]) n++; if (!(a = AllocVec(sizeof(*a) + n, MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    a->type = type; a->id = id; a->user = user; a->port = port; if (n) CopyMem((APTR)text, a->text, n); return a;
}
static struct App *enter(W, struct App *a) { ObtainSemaphore(&wb->sem); AddTail((struct List *)&wb->apps, (struct Node *)a); ReleaseSemaphore(&wb->sem); w_wake(wb); return a; }
static LONG removeapp(W, struct App *a, UWORD type)
{
    struct App *b; BOOL found = FALSE; if (!a) return FALSE;
    ObtainSemaphore(&wb->sem); EACH(b, &wb->apps) if (b == a && b->type == type && !b->gone) { b->gone = 1; b->d = NULL; b->port = NULL; b->w = NULL; found = TRUE; break; }
    if (found && !wb->port) { Remove((struct Node *)a); FreeVec(a); }
    ReleaseSemaphore(&wb->sem); if (found) w_wake(wb); return found;
}

struct App *w_AddAppIconA(register ULONG id R(d0), register ULONG user R(d1), register const char *text R(a0), register struct MsgPort *port R(a1), register BPTR lock R(a2), register struct DiskObject *d R(a3), register struct TagItem *tags R(a4), BASE)
{
    struct App *a; if (!text || !port || !d || !(a = make(wb, AMTYPE_APPICON, id, user, text, port))) return NULL;
    a->lock = lock; a->d = d; return enter(wb, a);
}
struct App *w_AddAppMenuItemA(register ULONG id R(d0), register ULONG user R(d1), register const char *text R(a0), register struct MsgPort *port R(a1), register struct TagItem *tags R(a2), BASE)
{
    struct App *a; return text && port && (a = make(wb, AMTYPE_APPMENUITEM, id, user, text, port)) ? enter(wb, a) : NULL;
}
struct App *w_AddAppWindowA(register ULONG id R(d0), register ULONG user R(d1), register struct Window *w R(a0), register struct MsgPort *port R(a1), register struct TagItem *tags R(a2), BASE)
{
    struct App *a; if (!w || !port || !(a = make(wb, AMTYPE_APPWINDOW, id, user, NULL, port))) return NULL; a->w = w; return enter(wb, a);
}
LONG w_RemoveAppIcon(register struct App *a R(a0), BASE) { return removeapp(wb, a, AMTYPE_APPICON); }
LONG w_RemoveAppMenuItem(register struct App *a R(a0), BASE) { return removeapp(wb, a, AMTYPE_APPMENUITEM); }
LONG w_RemoveAppWindow(register struct App *a R(a0), BASE) { return removeapp(wb, a, AMTYPE_APPWINDOW); }

/* a drawer's icon `name' is new or has changed (1), or is gone (0) */
void w_UpdateWorkbench(register const char *name R(a0), register BPTR lock R(a1), register LONG action R(d0), BASE)
{
    struct App *a; if (!name || !lock || !(a = make(wb, UPDATE, action, 0, name, NULL))) return;
    if ((a->lock = DupLock(lock))) enter(wb, a); else FreeVec(a);
}

/* the messages: args come from w_args() and are freed when the message is back */
void w_send(W, struct App *a, struct Ico **l, LONG n, LONG x, LONG y)
{
    struct AppMsg *m = AllocVec(sizeof(*m) + n * sizeof(struct WBArg), MEMF_PUBLIC | MEMF_CLEAR); if (!m) return;
    m->m.am_Message.mn_ReplyPort = wb->replies; m->m.am_Type = a->type; m->m.am_Version = AM_VERSION; w_args(wb, m->a, l, n); m->m.am_NumArgs = n; if (n) m->m.am_ArgList = m->a; m->m.am_MouseX = x; m->m.am_MouseY = y;
    if (a->type != AMTYPE_APPICON) CurrentTime(&m->m.am_Seconds, &m->m.am_Micros);
    ObtainSemaphore(&wb->sem); if (!a->gone) { m->m.am_ID = a->id; m->m.am_UserData = a->user; wb->out++; PutMsg(a->port, &m->m.am_Message); m = NULL; } ReleaseSemaphore(&wb->sem);
    if (m) { w_freeargs(wb, m->a, n); FreeVec(m); }
}
void w_replies(W) { struct AppMsg *m; while ((m = (struct AppMsg *)GetMsg(wb->replies))) { wb->out--; w_freeargs(wb, m->a, m->m.am_NumArgs); FreeVec(m); } }

/* the Workbench catches up. draw: also on the screen; without it the caller draws the Workbench window afterwards */
void w_apps(W, BOOL draw)
{
    struct App *a, *nx; struct Dir *root = NULL, *d; BOOL menu = FALSE, icons = FALSE, all = FALSE; struct Ico *i; LONG k; if (!wb->scr) return;
    wb->changed = FALSE; EACH(d, &wb->dirs) if (!d->lock) root = d;
    ObtainSemaphore(&wb->sem);
    for (a = (struct App *)wb->apps.mlh_Head; (nx = (struct App *)a->n.mln_Succ); a = nx) {
        if (a->type == UPDATE) continue;
        if (a->type == AMTYPE_APPMENUITEM && (a->shown != 0) == (a->gone != 0)) menu = TRUE;
        if (a->type == AMTYPE_APPICON && root) {
            if (a->gone && a->ico) { w_drop(wb, a->ico); all = icons = TRUE; }
            if (!a->gone && !a->ico && (i = AllocVec(sizeof(*i), MEMF_PUBLIC | MEMF_CLEAR))) {
                for (k = 0; k < 107 && a->text[k]; k++) i->name[k] = a->text[k];
                i->d = a->d; i->app = a; i->in = root; i->type = WBAPPICON; w_measure(wb, i); a->ico = i;
                if (a->d->do_CurrentX != NO_ICON_POSITION && a->d->do_CurrentY != NO_ICON_POSITION) i->x = a->d->do_CurrentX, i->y = a->d->do_CurrentY, i->placed = 1;
                AddTail((struct List *)&root->icons, (struct Node *)i); icons = TRUE;
            }
        }
    }
    ReleaseSemaphore(&wb->sem);
    if (draw) w_refill(wb);
    if (menu) {     /* a new strip; the old one shows the items' texts, so they go after it */
        EACH(d, &wb->dirs) ClearMenuStrip(d->w); FreeMenus(wb->menu); wb->menu = NULL; w_strip(wb); if (wb->menu) EACH(d, &wb->dirs) SetMenuStrip(d->w, wb->menu); w_menustate(wb);
    }
    ObtainSemaphore(&wb->sem);
    for (a = (struct App *)wb->apps.mlh_Head; (nx = (struct App *)a->n.mln_Succ); a = nx) if (a->gone && !a->ico && !a->shown) { Remove((struct Node *)a); FreeVec(a); }
    ReleaseSemaphore(&wb->sem);
    if (icons && draw) { w_place(wb, root); w_extent(root); w_scrollbars(wb, root); if (all) w_draw(wb, root); else EACH(i, &root->icons) if (i->app && !i->drawn) w_one(wb, root, i); w_menustate(wb); }
    for (;;) {
        ObtainSemaphore(&wb->sem); EACH(a, &wb->apps) if (a->type == UPDATE) { Remove((struct Node *)a); break; } ReleaseSemaphore(&wb->sem);
        if (!a->n.mln_Succ && (struct MinNode *)a == (struct MinNode *)&wb->apps.mlh_Tail) break;
        w_tell(wb, a->lock, a->text, a->id != 0);
        UnLock(a->lock); FreeVec(a);
    }
}
