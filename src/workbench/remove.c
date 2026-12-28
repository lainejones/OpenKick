/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: Rename, New Drawer, Delete, Empty Trash, Format Disk, and the processes for Information */
#include "workbench.h"

/* what the entry `name' of a drawer is. Lock() goes through links, and what a link points to must not be deleted */
static LONG kind(W, BPTR home, const char *name)
{
    struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); LONG t = 0; if (!f) return 0;
    if (Examine(home, f)) while (ExNext(home, f)) if (!Stricmp(f->fib_FileName, (char *)name)) { t = f->fib_DirEntryType; break; } FreeDosObject(DOS_FIB, f); return t;
}
#define ISDIR(t) ((t) > 0 && (t) != ST_SOFTLINK && (t) != ST_LINKDIR)
struct Lev { struct Lev *up; BPTR s; struct FileInfoBlock f; };        /* one drawer deep; not on the stack */

/* a file, or a drawer with all that is in it; keep: it stays itself, whatever it is. 0, or what went wrong: nothing more is removed then */
LONG w_remove(W, BPTR home, const char *name, BOOL keep)
{
    struct Lev *v = NULL, *n; LONG err = 0; BPTR old = CurrentDir(home), s = Lock((char *)name, ACCESS_READ); BOOL dir = FALSE;
    if (s) {
        if (!(v = AllocVec(sizeof(*v), MEMF_PUBLIC | MEMF_CLEAR))) { UnLock(s); CurrentDir(old); return ERROR_NO_FREE_STORE; } v->s = s;
        if (!Examine(s, &v->f)) err = IoErr(); else dir = v->f.fib_DirEntryType > 0 && ISDIR(kind(wb, home, name));
        if (!dir) { UnLock(s); FreeVec(v); v = NULL; }
    }
    while (v && !err) {         /* the first entry each time: what ExNext does after its entry has gone is every file system's own affair */
        if (!Examine(v->s, &v->f)) { err = IoErr(); break; }
        if (ExNext(v->s, &v->f)) {
            CurrentDir(v->s);
            if (!ISDIR(v->f.fib_DirEntryType)) { if (!DeleteFile(v->f.fib_FileName)) err = IoErr(); continue; }
            if (!(n = AllocVec(sizeof(*n), MEMF_PUBLIC | MEMF_CLEAR))) err = ERROR_NO_FREE_STORE; else if (!(n->s = Lock(v->f.fib_FileName, ACCESS_READ))) { err = IoErr(); FreeVec(n); } else n->up = v, v = n;
            continue;
        }
        if (IoErr() != ERROR_NO_MORE_ENTRIES) { err = IoErr(); break; }
        n = v->up; CurrentDir(n ? n->s : home); UnLock(v->s); FreeVec(v); v = n; if (v && !DeleteFile(v->f.fib_FileName)) err = IoErr();
    }
    CurrentDir(home); while (v) { n = v->up; UnLock(v->s); FreeVec(v); v = n; }
    if (!err && !keep && !DeleteFile((char *)name)) err = IoErr(); CurrentDir(old); return err;
}

/* is `l' the drawer t, or somewhere in it? */
static BOOL within(W, BPTR l, BPTR t) { BPTR p; BOOL r = FALSE; for (l = DupLock(l); l; l = p) { if (SameLock(l, t) == LOCK_SAME) r = TRUE; p = r ? 0 : ParentDir(l); UnLock(l); } return r; }
void w_gone(W, struct Ico *i) { struct Dir *d = i->in; Remove((struct Node *)i); w_patch(wb, d, i, i->x, i->y); AddTail((struct List *)&d->icons, (struct Node *)i); w_drop(wb, i); if (d->view > V_ICON) { w_show(wb, d); return; } w_extent(d); w_scrollbars(wb, d); }
/* a drawer that is about to go: nothing of ours may hold a lock in it. self: its own window too */
static void letgo(W, struct Ico *i, BOOL self)
{
    BPTR old = CurrentDir(w_home(i)), t = Lock(i->name, ACCESS_READ); struct Dir *d; struct Ico *k; CurrentDir(old); if (!t) return;
again:EACH(d, &wb->dirs) if (d->lock && (self || SameLock(d->lock, t) != LOCK_SAME) && within(wb, d->lock, t)) { w_closedir(wb, d); goto again; }
    if ((d = w_root(wb))) EACH(k, &d->icons) if (k != i && k->lock && within(wb, k->lock, t)) { w_backdrop(wb, k->lock, k->name, 2); w_gone(wb, k); goto again; }
    UnLock(t);
}
/* the selected icons one after the other, although some may go with a window meanwhile. 0 at the start */
static struct Ico *next(W, ULONG after) { struct Dir *d; struct Ico *i, *b = NULL; EACH(d, &wb->dirs) EACH(i, &d->icons) if (i->sel > after && !i->app && (!b || i->sel < b->sel)) b = i; return b; }

static BOOL info(W, char *b, const char *name) { w_print(b, 120, "%s.info", name); return TRUE; }
/* menu Delete */
void w_delete(W)
{
    struct Ico *i; ULONG at; LONG files = 0, dirs = 0, err; char *b;
    for (at = 0; (i = next(wb, at)); at = i->sel) if (i->type == WBDRAWER) dirs++; else if (i->type != WBDISK && i->type != WBGARBAGE) files++;
    if (!files && !dirs) return;
    if (!w_ask(wb, w_wbname, w_text(wb, 153), w_text(wb, 32), files, dirs) || !(b = AllocVec(120, MEMF_PUBLIC))) return;
    w_busy(wb, TRUE); err = 0;
    for (at = 0; !err && (i = next(wb, at)); ) {
        at = i->sel; if (i->type == WBDISK || i->type == WBGARBAGE) continue; if (i->type == WBDRAWER) letgo(wb, i, TRUE);
        err = w_remove(wb, w_home(i), i->name, FALSE); if (err == ERROR_OBJECT_NOT_FOUND) err = 0;          /* an icon alone */
        if (!err) { info(wb, b, i->name); err = w_remove(wb, w_home(i), b, FALSE); }
        if (err) w_failed(wb, 22, i->name, err); else { if (i->lock) w_backdrop(wb, i->lock, i->name, 2); w_gone(wb, i); }
    }
    w_busy(wb, FALSE); FreeVec(b); if (!err) w_memory(wb); w_menustate(wb);
}
/* menu Empty Trash: no question, as in 3.1 */
void w_empty(W)
{
    struct Ico *i; ULONG at; LONG err = 0; w_busy(wb, TRUE);
    for (at = 0; !err && (i = next(wb, at)); ) { at = i->sel; if (i->type != WBGARBAGE) continue; letgo(wb, i, FALSE); if ((err = w_remove(wb, w_home(i), i->name, TRUE))) w_failed(wb, 22, i->name, err); if (i->win) w_update(wb, i->win); }
    w_busy(wb, FALSE); if (!err) w_memory(wb); w_menustate(wb);
}
/* menu Format Disk: a program does it, once for each volume */
void w_formatdisk(W) { struct Ico *i; ULONG at; for (at = 0; (i = next(wb, at)); ) { at = i->sel; if (i->type == WBDISK) w_diskprog(wb, "SYS:System/Format", i, NULL); } }

/* the icon has its new name */
static void renamed(W, struct Ico *i, const char *name)
{
    struct Dir *d = i->in, *s; struct Node *before = (struct Node *)i->n.mln_Pred; LONG k; Remove((struct Node *)i); w_patch(wb, d, i, i->x, i->y); Insert((struct List *)&d->icons, (struct Node *)i, before);
    for (k = 0; k < 107 && name[k]; k++) i->name[k] = name[k]; i->name[k] = 0; if (i->list) { w_unlist(wb, i); w_show(wb, d); } else { w_measure(wb, i); w_patch(wb, d, i, i->x, i->y); w_extent(d); w_scrollbars(wb, d); }
    if ((s = i->win)) { CopyMem(i->name, s->name, 108); w_title(wb, s, i->type == WBDISK); SetWindowTitles(s->w, s->title, (char *)-1); }
}
static LONG rename(W, struct Ico *i)       /* TRUE unless it went wrong */
{
    char *b = AllocVec(360, MEMF_PUBLIC | MEMF_CLEAR), *q = b + 110, *t; const char *s; LONG err = 0, e2; BPTR home; BOOL ok; if (!b) return FALSE;
    CopyMem(i->name, b, 108); w_print(q, 200, w_text(wb, 157), i->name); home = i->type == WBDISK ? 0 : w_home(i);
    ok = w_asktext(wb, w_text(wb, 158), q, w_text(wb, 159), b, home ? w_longest(wb, home) + 1 : 31);
    for (s = t = b; *s; s++) if (*s != '/' && *s != ':') *t++ = *s; *t = 0;       /* they cannot be in a name */
    for (e2 = 0; b[e2] && b[e2] == i->name[e2]; e2++) ;
    if (ok && b[e2] != i->name[e2]) {
        if (!home) { if (w_nodisk(i)) err = ERROR_NOT_A_DOS_DISK; else if (*b) { w_print(q, 200, "%s:", i->name); if (!Relabel(q, b)) err = IoErr(); } }
        else {
            /* the same name in other letters is there already, but it is the icon's own */
            if (Stricmp(b, i->name) && (w_there(wb, home, b, "") || w_there(wb, home, b, ".info"))) err = ERROR_OBJECT_EXISTS;
            else { err = w_move(wb, home, home, i->name, b, ""); if (!err || err == ERROR_OBJECT_NOT_FOUND) { e2 = w_move(wb, home, home, i->name, b, ".info"); if (e2 && !err) w_move(wb, home, home, b, i->name, ""); err = e2; } }
            if (!err && i->lock) { w_backdrop(wb, home, i->name, 2); w_backdrop(wb, home, b, 1); }
        }
        if (err) w_failed(wb, 21, i->name, err); else if (*b) renamed(wb, i, b);
    }
    FreeVec(b); return !err;
}
/* menu Rename: one question after the other */
void w_rename(W) { struct Ico *i; ULONG at; BOOL ok = TRUE; for (at = 0; (i = next(wb, at)); ) { at = i->sel; ok = rename(wb, i); } if (ok) w_memory(wb); }

/* menu New Drawer: it is made as Unnamed1, 2, ... and the question comes after that; Cancel leaves it there, as in 3.1 */
void w_newdrawer(W, struct Dir *d)
{
    char b[30]; LONG n, err = 0; BPTR old, l; struct DiskObject *o; struct Ico *i, *mine = NULL; if (!d->lock) return;
    for (n = 1; ; n++) { w_print(b, 30, "%s%ld", w_text(wb, 155), n); if (!w_there(wb, d->lock, b, "") && !w_there(wb, d->lock, b, ".info")) break; if (n == 9999) return; }
    old = CurrentDir(d->lock); if ((l = CreateDir(b))) UnLock(l); else err = IoErr();
    if (!err && (o = GetDefDiskObject(WBDRAWER))) { o->do_CurrentX = o->do_CurrentY = NO_ICON_POSITION; if (!PutDiskObject(b, o)) err = IoErr(); FreeDiskObject(o); }
    CurrentDir(old); if (err) { w_failed(wb, 25, b, err); return; }
    w_tell(wb, d->lock, b, TRUE); EACH(i, &d->icons) if (!Stricmp(i->name, b)) mine = i;
    if (mine) { if (!mine->list) w_snapshot(wb, mine, TRUE); if (rename(wb, mine)) w_memory(wb); }
}

/* ---- Information: a process for each icon, so the Workbench goes on; its open library keeps Quit away ---- */
struct Ask { struct Message m; BPTR lock; char name[108]; };
static void asker(void)
{
    struct Process *p = (struct Process *)SysBase->ThisTask; struct WB *wb; struct Ask *a; WaitPort(&p->pr_MsgPort); a = (struct Ask *)GetMsg(&p->pr_MsgPort); wb = (struct WB *)a->m.mn_Node.ln_Name;
    w_callinfo(a->lock, a->name, wb->scr, wb); UnLock(a->lock); FreeVec(a); Forbid(); CloseLibrary(&wb->lib);
}
void w_information(W)
{
    struct Ico *i; ULONG at; struct Ask *a; struct Process *p;
    for (at = 0; (i = next(wb, at)); ) {
        at = i->sel; if (w_nodisk(i)) { w_say(wb, w_text(wb, 7)); continue; } if (!(a = AllocVec(sizeof(*a), MEMF_PUBLIC | MEMF_CLEAR))) return;
        if (i->type == WBDISK) { char b[44]; w_print(b, 44, "%s:", i->name); a->lock = Lock(b, ACCESS_READ); CopyMem("Disk", a->name, 5); } else { a->lock = DupLock(w_home(i)); CopyMem(i->name, a->name, 108); }
        if (!a->lock) { w_failed(wb, 17, i->name, IoErr()); FreeVec(a); continue; }
        a->m.mn_Node.ln_Name = (char *)OpenLibrary(w_wblib, 0);
        if (!(p = CreateNewProc(T(NP_Entry, (ULONG)asker, NP_Name, (ULONG)"Information...", NP_StackSize, 8192, NP_WindowPtr, 0)))) { CloseLibrary(&wb->lib); UnLock(a->lock); FreeVec(a); return; }
        PutMsg(&p->pr_MsgPort, &a->m);
    }
}
