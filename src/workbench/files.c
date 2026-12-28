/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: files: copying and moving what an icon stands for, places and windows in icon files, .backdrop */
#include "workbench.h"

/* ---- icon files. Only the numbers that change are written, in place: the rest of the file, whatever a later icon format has put there, stays as it is. 3.1 writes the whole file anew ---- */
#define MAGIC 0xe310
struct Head { UWORD magic, version; UBYTE gad[44]; UBYTE type, pad; ULONG tool, types; LONG x, y; ULONG drawer; };   /* 70 bytes, as in the file */
#define ATX 58
#define ATSTACK 74
#define ATWIN 78
#define ATORIGIN 126
static BPTR openicon(W, BPTR dir, const char *name, struct Head *h)
{
    char *b = AllocVec(120, MEMF_PUBLIC); BPTR f = 0, old; if (!b) return 0;
    w_print(b, 120, "%s.info", name); old = CurrentDir(dir); f = Open(b, MODE_OLDFILE); CurrentDir(old); FreeVec(b);
    if (f && (Read(f, h, 70) != 70 || h->magic != MAGIC)) { Close(f); f = 0; } return f;
}
static BOOL put(W, BPTR f, LONG at, APTR what, LONG n) { return Seek(f, at, OFFSET_BEGINNING) != -1 && Write(f, what, n) == n; }
/* FALSE: there is no such file, or it cannot be written */
static BOOL setplace(W, BPTR dir, const char *name, LONG x, LONG y)
{
    struct Head h; LONG v[2]; BOOL ok = TRUE; BPTR f = openicon(wb, dir, name, &h); if (!f) return FALSE;
    v[0] = x; v[1] = y; if (h.x != x || h.y != y) ok = put(wb, f, ATX, v, 8); return Close(f) && ok;
}

/* the stack alone. FALSE: not possible, the file has to be written anew */
BOOL w_setstack(W, BPTR dir, const char *name, ULONG stack) { struct Head h; BOOL ok; BPTR f = openicon(wb, dir, name, &h); if (!f) return FALSE; ok = put(wb, f, ATSTACK, &stack, 4); return Close(f) && ok; }

static BPTR lockof(W, struct Ico *i)       /* a volume's or drawer's own */
{
    char b[44]; BPTR old, l; if (i->type == WBDISK) { w_print(b, 44, "%s:", i->name); return Lock(b, ACCESS_READ); }
    old = CurrentDir(w_home(i)); l = Lock(i->name, ACCESS_READ); CurrentDir(old); return l;
}
static void whole(W, BPTR dir, const char *name, struct DiskObject *o) { BPTR old = CurrentDir(dir); if (!PutDiskObject((char *)name, o)) w_failed(wb, 24, name, IoErr()); CurrentDir(old); }

/* menu Snapshot and UnSnapshot. Without a file (a volume shows the default icon then) one is made */
void w_snapshot(W, struct Ico *i, BOOL place)
{
    BPTR dir; const char *nm = i->name; if (i->app) return;
    if (i->type == WBDISK) { if (w_nodisk(i)) return; dir = lockof(wb, i); nm = "Disk"; } else dir = w_home(i); if (!dir) return;
    i->d->do_CurrentX = !place ? NO_ICON_POSITION : i->list ? i->sx : i->x; i->d->do_CurrentY = !place ? NO_ICON_POSITION : i->list ? i->sy : i->y; if (place && i->list && !i->sp) i->d->do_CurrentX = i->d->do_CurrentY = NO_ICON_POSITION; i->bare = FALSE;
    if (!setplace(wb, dir, nm, i->d->do_CurrentX, i->d->do_CurrentY)) whole(wb, dir, nm, i->d);
    if (i->type == WBDISK) UnLock(dir);
}
/* where an icon file has the way its drawer is shown (4 bytes Show, 2 bytes View By), behind all else of the old format: 0 if it has none. A later format goes on behind that */
static LONG tail(W, BPTR f)
{
    struct { UWORD a, b; UBYTE gad[44]; ULONG type, tool, types, x, y, drawer, window, stack; } *h; UWORD im[10]; LONG at = 134, n, k, w; if (!(h = AllocVec(80, MEMF_PUBLIC))) return 0;
    if (Seek(f, 0, OFFSET_BEGINNING) == -1 || Read(f, h, 78) != 78 || !h->gad[43] || !h->drawer) at = 0;
#define LONGAT(v) (Seek(f, at, OFFSET_BEGINNING) != -1 && Read(f, &(v), 4) == 4 && (v) >= 0 && (v) < 100000)
    for (k = 18; at && k <= 22; k += 4) if (h->gad[k] | h->gad[k + 1] | h->gad[k + 2] | h->gad[k + 3]) {
        if (Seek(f, at, OFFSET_BEGINNING) == -1 || Read(f, im, 20) != 20) at = 0; else { w = ((im[2] + 15) >> 4) * 2; at += 20 + (im[5] | im[6] ? w * im[3] * im[4] : 0); }
    }
    if (at && h->tool) { if (LONGAT(n)) at += 4 + n; else at = 0; }
    if (at && h->types) { if (LONGAT(k)) { at += 4; for (k = k / 4 - 1; at && k > 0; k--) if (LONGAT(n)) at += 4 + n; else at = 0; } else at = 0; }
    if (at && h->window) { if (LONGAT(n)) at += 4 + n; else at = 0; }
    if (at && (Seek(f, 0, OFFSET_END) == -1 || Seek(f, 0, OFFSET_BEGINNING) < at + 6)) at = 0; FreeVec(h); return at;
}
/* ENVARC:sys/wbconfig.prefs, IFF PREF with one chunk WBCF of ten words: 4 to 7 the Workbench window's box, bit 0 of 8 the backdrop. Without the file there is a backdrop */
struct Conf { ULONG form, size, pref, prhd, n; UWORD head[3]; ULONG wbcf, m; UWORD w[10]; };
static const char confname[] = "ENVARC:sys/wbconfig.prefs";
void w_config(W, struct Window *w)
{
    struct Process *me = (struct Process *)FindTask(NULL); APTR old = me->pr_WindowPtr; struct Conf c; BPTR f; me->pr_WindowPtr = (APTR)-1;    /* a disk of 1.x has no ENVARC: */
    if (w) {
        BYTE *b = (BYTE *)&c; WORD i; for (i = 0; i < sizeof(c); i++) b[i] = 0;
        c.form = 0x464f524d; c.size = sizeof(c) - 8; c.pref = 0x50524546; c.prhd = 0x50524844; c.n = 6; c.wbcf = 0x57424346; c.m = 20; c.w[4] = w->LeftEdge; c.w[5] = w->TopEdge; c.w[6] = w->Width; c.w[7] = w->Height; c.w[8] = wb->backdrop != 0;
        if ((f = Open(confname, MODE_NEWFILE))) { if (Write(f, &c, sizeof(c)) != sizeof(c)) f = Close(f) & 0; else Close(f); } if (!f) w_failed(wb, 24, confname, IoErr());
    } else {
        wb->backdrop = TRUE;
        if ((f = Open(confname, MODE_OLDFILE))) { if (Read(f, &c, sizeof(c)) == sizeof(c) && c.form == 0x464f524d && c.wbcf == 0x57424346) wb->backdrop = c.w[8] & 1; Close(f); }
    }
    me->pr_WindowPtr = old;
}
/* menu Snapshot, Window and All: the window's place goes into its drawer's icon, that of the Workbench into the settings */
void w_snapwin(W, struct Dir *d, BOOL all)
{
    struct Ico *i; struct Head h; struct DrawerData *dd; struct Window *w = d->w; BPTR dir, up = 0, f; const char *nm = d->name; WORD v[4]; LONG o[2]; BOOL ok = FALSE;
    if (all) EACH(i, &d->icons) w_snapshot(wb, i, TRUE);
    if (!d->lock) { w_config(wb, w); return; } if (d->from) w_snapshot(wb, d->from, TRUE);
    if (!(dir = up = ParentDir(d->lock))) dir = d->lock, nm = "Disk";
    v[0] = w->LeftEdge; v[1] = w->TopEdge; v[2] = w->Width; v[3] = w->Height; o[0] = d->ox; o[1] = d->oy;
    if ((f = openicon(wb, dir, nm, &h))) { LONG at = tail(wb, f), show = d->setshow; UWORD view = d->setview; ok = h.drawer && put(wb, f, ATWIN, v, 8) && put(wb, f, ATORIGIN, o, 8); if (at) ok = ok && put(wb, f, at, &show, 4) && put(wb, f, at + 4, &view, 2); else if (show | view) ok = FALSE; Close(f); }
    if (d->from && (dd = d->from->d->do_DrawerData)) {
        dd->dd_NewWindow.LeftEdge = v[0]; dd->dd_NewWindow.TopEdge = v[1]; dd->dd_NewWindow.Width = v[2]; dd->dd_NewWindow.Height = v[3]; dd->dd_CurrentX = o[0]; dd->dd_CurrentY = o[1]; dd->dd_Flags = d->setshow; dd->dd_ViewModes = d->setview; if (d->setshow | d->setview) d->from->d->do_Gadget.UserData = (APTR)(((ULONG)d->from->d->do_Gadget.UserData & ~255) | WB_DISKREVISION);
        if (!ok) whole(wb, dir, nm, d->from->d);
    }
    if (up) UnLock(up);
}

/* ---- copying ---- */
struct Copy { UBYTE *buf; LONG size; BOOL all, part; const char *what; };
struct Lev { struct Lev *up; BPTR s, d; struct FileInfoBlock f; };     /* one drawer deep; not on the stack */
#define CANCEL -1

/* is `name' there already? 0: no, or it may be written over. 1: it may, and it is a drawer */
static LONG exists(W, struct Copy *c, BPTR dir, const char *name, BOOL *isdir)
{
    struct FileInfoBlock *f; char *b; BPTR old = CurrentDir(dir), l = Lock((char *)name, ACCESS_READ); LONG r; CurrentDir(old); *isdir = FALSE; if (!l) return 0;
    if ((f = AllocDosObject(DOS_FIB, NULL))) { if (Examine(l, f)) *isdir = f->fib_DirEntryType > 0; FreeDosObject(DOS_FIB, f); } UnLock(l);
    if (c->all) return 0; if (!(b = AllocVec(100, MEMF_PUBLIC))) return CANCEL; b[0] = 0; Fault(ERROR_OBJECT_EXISTS, NULL, b, 100); r = w_ask(wb, w_wbname, w_text(wb, 177), w_text(wb, 35), c->what, b, ""); FreeVec(b); if (r == 2) c->all = TRUE; return r ? 0 : CANCEL;
}
static void attributes(W, BPTR dir, const char *name, struct FileInfoBlock *f)
{
    BPTR old = CurrentDir(dir); if (f->fib_Comment[0]) SetComment((char *)name, f->fib_Comment); if (f->fib_Protection) SetProtection((char *)name, f->fib_Protection); SetFileDate((char *)name, &f->fib_Date); CurrentDir(old);
}
/* from: the drawer it is in. f: what Examine said, NULL for no attributes */
static LONG onefile(W, struct Copy *c, BPTR from, const char *name, BPTR to, const char *as, struct FileInfoBlock *f, BOOL ask)
{
    BPTR in, out, old; LONG n = 0, err = 0; BOOL dir = FALSE;
    if (ask && (err = exists(wb, c, to, as, &dir))) return err; if (dir) return ERROR_OBJECT_WRONG_TYPE;
    old = CurrentDir(from); in = Open((char *)name, MODE_OLDFILE); if (!in) err = IoErr(); CurrentDir(old); if (!in) return err;
    old = CurrentDir(to); out = Open((char *)as, MODE_NEWFILE); if (!out) err = IoErr();
    if (out) {
        while (!err && (n = Read(in, c->buf, c->size)) > 0) if (Write(out, c->buf, n) != n) err = IoErr() ? IoErr() : ERROR_DISK_FULL;
        if (!err && n < 0) err = IoErr(); if (!Close(out) && !err) err = IoErr(); if (err) DeleteFile((char *)as);
    }
    CurrentDir(old); Close(in); if (!err && f) attributes(wb, to, as, f); return err;
}
static LONG makedir(W, struct Copy *c, BPTR to, const char *as, BPTR *made)
{
    BOOL dir; LONG err = exists(wb, c, to, as, &dir); BPTR old, l; if (err) return err;
    old = CurrentDir(to); if (!dir && (l = CreateDir((char *)as))) UnLock(l); else if (!dir) err = IoErr();
    if (!err && !(*made = Lock((char *)as, ACCESS_READ))) err = IoErr(); CurrentDir(old); return err;
}
/* all that is in the drawer s goes into d; both locks are used up */
static LONG tree(W, struct Copy *c, BPTR s, BPTR d)
{
    struct Lev *v = NULL, *n; LONG err = 0;
    for (;;) {
        if (s) {
            if (!(n = AllocVec(sizeof(*n), MEMF_PUBLIC | MEMF_CLEAR))) { UnLock(s); UnLock(d); err = ERROR_NO_FREE_STORE; }
            else { n->up = v; n->s = s; n->d = d; v = n; if (!Examine(s, &v->f)) err = IoErr(); }
            s = d = 0;
        }
        if (!v) return err;
        if (!err && ExNext(v->s, &v->f)) {
            if (v->f.fib_DirEntryType > 0) { BPTR old = CurrentDir(v->s); if (!(s = Lock(v->f.fib_FileName, ACCESS_READ))) err = IoErr(); CurrentDir(old); if (s && (err = makedir(wb, c, v->d, v->f.fib_FileName, &d))) { UnLock(s); s = 0; } }
            else err = onefile(wb, c, v->s, v->f.fib_FileName, v->d, v->f.fib_FileName, &v->f, TRUE);
            continue;
        }
        if (!err && IoErr() != ERROR_NO_MORE_ENTRIES) err = IoErr();
        n = v->up; UnLock(v->s); UnLock(v->d); FreeVec(v); v = n; if (v && !err) attributes(wb, v->d, v->f.fib_FileName, &v->f);     /* a drawer's date, when all is in it */
    }
}
/* an icon's file or drawer, and its .info, into the drawer `to' under the name `as' */
static LONG copyicon(W, struct Copy *c, struct Ico *i, BPTR to, const char *as, struct Put *p)
{
    struct FileInfoBlock *f; BPTR s, d = 0, old, home = i->type == WBDISK ? 0 : w_home(i); LONG err = 0; char *a, *b; struct DiskObject *o; BOOL was = FALSE;
    LONG x = p ? p->x : NO_ICON_POSITION, y = p ? p->y : NO_ICON_POSITION;
    c->what = i->name; c->part = FALSE; if (!(f = AllocDosObject(DOS_FIB, NULL))) return ERROR_NO_FREE_STORE; if (!(a = AllocVec(240, MEMF_PUBLIC))) { FreeDosObject(DOS_FIB, f); return ERROR_NO_FREE_STORE; } b = a + 120;
    if ((s = lockof(wb, i))) {
        was = TRUE; if (!Examine(s, f)) err = IoErr();
        else if (f->fib_DirEntryType > 0) { BOOL mine = !w_there(wb, to, as, ""); if (!(err = makedir(wb, c, to, as, &d))) { err = tree(wb, c, s, d); s = 0; if (err) c->part = mine; if (!err && home) attributes(wb, to, as, f); } }
        else err = onefile(wb, c, home, i->name, to, as, f, TRUE);
        if (s) UnLock(s);
    } else if (IoErr() != ERROR_OBJECT_NOT_FOUND || !home) err = IoErr();        /* an icon without a file is copied as such */
    if (!err && home) { w_print(a, 120, "%s.info", i->name); w_print(b, 120, "%s.info", as); if (!(err = onefile(wb, c, home, a, to, b, NULL, !was))) setplace(wb, to, as, x, y); }
    else if (!err && (o = GetDefDiskObject(WBDRAWER))) { o->do_CurrentX = x; o->do_CurrentY = y; old = CurrentDir(to); if (!PutDiskObject((char *)as, o)) err = IoErr(); CurrentDir(old); FreeDiskObject(o); }
    FreeVec(a); FreeDosObject(DOS_FIB, f); return err;
}
static BOOL begin(W, struct Copy *c) { c->all = FALSE; for (c->size = 65536; c->size >= 512; c->size >>= 1) if ((c->buf = AllocVec(c->size, MEMF_PUBLIC))) return TRUE; w_say(wb, w_text(wb, 9)); return FALSE; }
/* what: the number of its text (moving, removing, ...), 0 for copying */
void w_failed(W, LONG what, const char *name, LONG err)
{
    char *b = AllocVec(100, MEMF_PUBLIC); if (!b || err == CANCEL) { if (b) FreeVec(b); return; }
    b[0] = 0; Fault(err, NULL, b, 100); if (!what) { w_busy(wb, FALSE); w_ask(wb, w_wbname, w_text(wb, 177), w_text(wb, 29), name, b, ""); FreeVec(b); return; }
    { char *q = AllocVec(160, MEMF_PUBLIC); if (q) { w_print(q, 160, w_text(wb, what), name); w_say(wb, w_text(wb, 15), q, err, b); FreeVec(q); } } FreeVec(b);
}

/* what has been copied of a drawer that was not there before may go again, if the user says so */
static void halfway(W, struct Copy *c, BPTR to, const char *as, const char *name, LONG err)
{
    char *b; if (!c->part || err == CANCEL || !(b = AllocVec(100, MEMF_PUBLIC))) { w_failed(wb, 0, name, err); return; }
    b[0] = 0; Fault(err, NULL, b, 100); w_busy(wb, FALSE); if (w_ask(wb, w_wbname, w_text(wb, 177), w_text(wb, 34), name, b, w_text(wb, 178))) { w_busy(wb, TRUE); if ((err = w_remove(wb, to, as, FALSE))) w_failed(wb, 22, as, err); w_busy(wb, FALSE); }
    FreeVec(b);
}

/* file names of the old file systems end after 30 letters; an icon's needs five of them */
LONG w_longest(W, BPTR dir)
{
    struct InfoData *i = AllocVec(sizeof(*i), MEMF_PUBLIC | MEMF_CLEAR); LONG n = 100; if (!i) return 25;
    if (Info(dir, i) && (i->id_DiskType & 0xffffff00) == ID_DOS_DISK && (i->id_DiskType & 255) < 6) n = 25; FreeVec(i); return n;
}
/* menu Copy: Copy_of_NAME, Copy_2_of_NAME, ... beside the original; volumes with DiskCopy */
void w_copy(W)
{
    struct Copy c; LONG n, k, j, err, max; struct Ico **l = w_selected(wb, &n), *i; char *b; BPTR home, old, t; if (!l) return;
    if ((b = AllocVec(140, MEMF_PUBLIC))) {
        if (begin(wb, &c)) {
            w_busy(wb, TRUE);
            for (k = 0; k < n; k++) {
                i = l[k]; if (i->app) continue; if (i->type == WBDISK) { w_diskcopy(wb, i, NULL); continue; }
                home = DupLock(w_home(i)); max = w_longest(wb, home);
                for (j = 1; ; j++) {
                    if (j == 1) w_print(b, 108, "Copy_of_%s", i->name); else w_print(b, 108, "Copy_%ld_of_%s", j, i->name); b[max] = 0;
                    old = CurrentDir(home); t = Lock(b, ACCESS_READ); CurrentDir(old); if (!t) break; UnLock(t); if (j == 999) break;
                }
                c.all = FALSE; if ((err = copyicon(wb, &c, i, home, b, NULL))) halfway(wb, &c, home, b, i->name, err); else { w_memory(wb); w_tell(wb, home, b, TRUE); }
                UnLock(home);
            }
            w_busy(wb, FALSE); FreeVec(c.buf);
        }
        FreeVec(b);
    }
    FreeVec(l);
}

/* ---- moving: the file systems' own packet, as Rename() wants the way there as text ---- */
static void bstr(UBYTE *b, const char *name, const char *tail) { LONG n = 0, k = 0; while (name[n] && n < 120) b[n + 1] = name[n], n++; while (tail[k]) b[++n] = tail[k++]; b[0] = n; }
LONG w_move(W, BPTR from, BPTR to, const char *name, const char *as, const char *tail)
{
    UBYTE *b = AllocVec(264, MEMF_PUBLIC); LONG err = 0; if (!b) return ERROR_NO_FREE_STORE; bstr(b, name, tail); bstr(b + 132, as, tail);
    if (!DoPkt4(((struct FileLock *)BADDR(from))->fl_Task, ACTION_RENAME_OBJECT, from, MKBADDR(b), to, MKBADDR(b + 132))) err = IoErr(); FreeVec(b); return err;
}
BOOL w_there(W, BPTR dir, const char *name, const char *tail)
{
    char *b = AllocVec(130, MEMF_PUBLIC); BPTR old, l; if (!b) return FALSE; w_print(b, 130, "%s%s", name, tail); old = CurrentDir(dir); l = Lock(b, ACCESS_READ); CurrentDir(old); FreeVec(b); if (l) UnLock(l); return l != 0;
}
/* an icon dropped on or into the drawer `to': moved on the same volume, otherwise copied. p: its place there. Gives the new icon, if a window shows it; i may be gone afterwards */
struct Ico *w_into(W, struct Ico *i, BPTR to, struct Put *p)
{
    struct Copy c; struct Dir *d, *win; struct Ico *n = NULL; LONG err, same; BPTR home; char name[108]; if (i->app) return NULL;
    CopyMem(i->name, name, 108); home = i->type == WBDISK ? 0 : w_home(i); same = home ? SameLock(home, to) : LOCK_DIFFERENT; if (same == LOCK_SAME) return NULL;
    if (!home) {        /* a volume into itself would never end */
        BPTR v = lockof(wb, i); same = v ? SameLock(v, to) : LOCK_DIFFERENT; if (v) UnLock(v); if (same != LOCK_DIFFERENT) { w_say(wb, w_text(wb, 5), name); return NULL; }
    }
    if (same == LOCK_DIFFERENT) {
        if (!begin(wb, &c)) return NULL; w_busy(wb, TRUE); err = copyicon(wb, &c, i, to, name, p); w_busy(wb, FALSE); FreeVec(c.buf);
        if (err) { halfway(wb, &c, to, name, name, err); return NULL; } w_memory(wb); w_tell(wb, to, name, TRUE); return NULL;
    }
    if (w_there(wb, to, name, "") || w_there(wb, to, name, ".info")) err = ERROR_OBJECT_EXISTS;
    else { err = w_move(wb, home, to, name, name, ""); if (!err || err == ERROR_OBJECT_NOT_FOUND) { LONG e2 = w_move(wb, home, to, name, name, ".info"); if (e2 && !err) w_move(wb, to, home, name, name, ""); err = e2; } }
    if (err) { w_failed(wb, 21, name, err); return NULL; }
    setplace(wb, to, name, p ? p->x : NO_ICON_POSITION, p ? p->y : NO_ICON_POSITION); if (i->lock) w_backdrop(wb, home, name, 2);
    /* the old icon goes; a window of the drawer stays open */
    if ((win = i->win)) { win->from = NULL; win->up = NULL; i->win = NULL; } w_gone(wb, i);
    w_memory(wb); w_tell(wb, to, name, TRUE);
    EACH(d, &wb->dirs) if (d->lock && SameLock(d->lock, to) == LOCK_SAME) { if (win) win->up = d; EACH(n, &d->icons) if (!Stricmp(n->name, name)) { if ((n->win = win)) win->from = n; return n; } }
    return NULL;
}

/* ---- .backdrop, in a volume's root: a line :drawer/name for each icon that was left out ---- */
/* what 0: home is a volume; its lines become icons. 1: a line more. 2: without that line; the last one takes the file with it */
LONG w_backdrop(W, BPTR home, const char *name, WORD what)
{
    char *b = NULL, *path, *q, *e, *t; LONG n = 0, k; BPTR f, old = 0, vol = 0, l; if (!(path = AllocVec(640, MEMF_PUBLIC | MEMF_CLEAR))) return FALSE;
    if (what) {
        if (!NameFromLock(home, path, 500)) goto out; for (q = path; *q && *q != ':'; q++) ; if (!*q) goto out;
        k = q[1]; q[1] = 0; vol = Lock(path, ACCESS_READ); q[1] = k; if (!vol) goto out;
        for (t = path; (*t = *q); t++, q++) ; if (t[-1] != ':') *t++ = '/'; for (k = 0; (t[k] = name[k]); k++) ;
    }
    old = CurrentDir(what ? vol : home);
    if ((f = Open(".backdrop", MODE_OLDFILE))) {
        Seek(f, 0, OFFSET_END); n = Seek(f, 0, OFFSET_BEGINNING); if (n < 0) n = 0;
        if ((b = AllocVec(n + 2, MEMF_PUBLIC))) { if ((n = Read(f, b, n)) < 0) n = 0; if (n && b[n - 1] != '\n') b[n++] = '\n'; b[n] = 0; } Close(f); if (!b) goto back;
    }
    if (!what) {
        for (q = b; q && *q; q = e + 1) {
            for (e = q; *e != '\n'; e++) ; *e = 0; if (*q != ':') continue; t = FilePart(q); if (!*t) continue;
            for (k = 0; k < 500 && q + k < t; k++) path[k] = q[k]; if (k > 1) k--; path[k] = 0; if ((l = Lock(path, ACCESS_READ))) { w_leftout(wb, l, t); UnLock(l); }
        }
        goto back;
    }
    for (k = 0, t = q = b; q && *q; ) { for (e = q; *e != '\n'; e++) ; *e = 0; if (Stricmp(q, path)) { while ((*t++ = *q++)) ; t[-1] = '\n'; } else if (what == 1) { *e = '\n'; goto back; } q = e + 1; }
    n = t - b;
    if (what == 2 && !n) DeleteFile(".backdrop");
    else if ((f = Open(".backdrop", what == 1 ? MODE_READWRITE : MODE_NEWFILE))) {
        if (what == 1) { for (k = 0; path[k]; k++) ; path[k++] = '\n'; Seek(f, 0, OFFSET_END); if (b && n) { Seek(f, 0, OFFSET_BEGINNING); Write(f, b, n); } Write(f, path, k); } else Write(f, b, n);
        Close(f);
    } else w_failed(wb, 24, ".backdrop", IoErr());
back:CurrentDir(old); if (b) FreeVec(b);
out:if (vol) UnLock(vol); FreeVec(path); return TRUE;
}
