/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: reading a drawer, and showing it as a list. In a list x, y, w, h of an icon are those of its name; the icon's own place waits in sx, sy, sp */
#include "workbench.h"

static LONG length(const char *s) { LONG n = 0; while (s[n]) n++; return n; }
typedef LONG (*Cmp)(W, APTR a, APTR b, WORD how);
/* pointers in order; how goes to the comparison */
static void sort(W, APTR *p, LONG n, Cmp f, WORD how)
{
    LONG gap, k, j; APTR t; for (gap = 1; gap < n; gap = 3 * gap + 1) ;
    for (; gap; gap /= 3) for (k = gap; k < n; k++) { t = p[k]; for (j = k; j >= gap && f(wb, p[j - gap], t, how) > 0; j -= gap) p[j] = p[j - gap]; p[j] = t; }
}

/* ---- reading ---- */
struct Ent { struct Ent *next; struct Stat s; BOOL used; char name[1]; };
static LONG byname(W, APTR a, APTR b, WORD how) { return Stricmp(((struct Ent *)a)->name, ((struct Ent *)b)->name); }
static struct Ent *look(W, struct Ent **p, LONG n, const char *name)
{
    LONG lo = 0, hi = n - 1, m, c; while (lo <= hi) { m = (lo + hi) >> 1; if (!(c = Stricmp((char *)name, p[m]->name))) return p[m]; if (c < 0) hi = m - 1; else lo = m + 1; } return NULL;
}
static void known(struct Stat *s, struct FileInfoBlock *f) { s->type = f->fib_DirEntryType; s->size = f->fib_Size; s->prot = f->fib_Protection; s->date = f->fib_Date; }
/* what a line says about an icon that came alone */
void w_stat(W, BPTR home, struct Ico *i)
{
    struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); char b[120]; BPTR old, l; if (!f) return; old = CurrentDir(home);
    if (!(l = Lock(i->name, ACCESS_READ))) { w_print(b, 120, "%s.info", i->name); l = Lock(b, ACCESS_READ); i->bare = FALSE; }
    if (l) { if (Examine(l, f)) known(&i->s, f); UnLock(l); } CurrentDir(old); FreeDosObject(DOS_FIB, f);
}
/* a drawer: every NAME.info in it, but not those that were left out; with All Files the rest too, with an icon that fits. Sorted by name: the order in which they get their places */
void w_read(W, struct Dir *d)
{
    struct FileInfoBlock *f = AllocDosObject(DOS_FIB, NULL); BPTR old; struct Ent *e, *first = NULL, **p, *m; LONG n = 0, k, l; struct Ico *i, *at; if (!f) return;
    old = CurrentDir(d->lock);
    if (Examine(d->lock, f)) while (ExNext(d->lock, f)) {
        l = length(f->fib_FileName); if (!(e = AllocVec(sizeof(*e) + l, MEMF_PUBLIC))) break;
        known(&e->s, f); e->used = FALSE; CopyMem(f->fib_FileName, e->name, l + 1); e->next = first; first = e; n++;
    }
    FreeDosObject(DOS_FIB, f);
    if (n && (p = AllocVec(n * sizeof(*p), MEMF_PUBLIC))) {
        for (k = 0, e = first; e; e = e->next) p[k++] = e; sort(wb, (APTR *)p, n, byname, 0);
        for (k = 0; k < n; k++) {
            char b[108]; e = p[k]; l = length(e->name); if (e->s.type > 0 || l < 6 || l > 107 || Stricmp(e->name + l - 5, ".info")) continue;
            CopyMem(e->name, b, l - 5); b[l - 5] = 0; if (!Stricmp(b, "Disk") && (!d->from || d->from->type == WBDISK)) { e->used = TRUE; continue; }
            m = look(wb, p, n, b); if (w_isout(wb, d->lock, b)) { e->used = TRUE; if (m) m->used = TRUE; continue; }
            if ((i = w_take(wb, d, b, GetDiskObject(b)))) { e->used = TRUE; if (m) m->used = TRUE; i->s = (m ? m : e)->s; }      /* a file that only has such a name is shown as a file */
        }
        if (d->all) for (k = 0; k < n; k++) if (!(e = p[k])->used && (i = w_take(wb, d, e->name, GetDiskObjectNew(e->name)))) { i->s = e->s; i->bare = TRUE; i->placed = 0; }
        FreeVec(p);
    }
    CurrentDir(old); while ((e = first)) { first = e->next; FreeVec(e); }
    /* the two runs, each in order, become one */
    for (i = (struct Ico *)d->icons.mlh_Head; i->n.mln_Succ; ) {
        struct Ico *nx = (struct Ico *)i->n.mln_Succ;
        for (at = (struct Ico *)i->n.mln_Pred; at->n.mln_Pred && Stricmp(at->name, i->name) > 0; at = (struct Ico *)at->n.mln_Pred) ;
        if ((struct MinNode *)at != i->n.mln_Pred) { Remove((struct Node *)i); Insert((struct List *)&d->icons, (struct Node *)i, (struct Node *)at); } i = nx;
    }
}

/* ---- lists ---- */
/* date: the newest first; size: drawers first, then the smallest. The same: by name, where 3.1 leaves it to chance */
static LONG order(W, APTR a, APTR b, WORD how)
{
    struct Ico *x = a, *y = b; LONG r = 0;
    if (how == V_DATE) r = CompareDates(&x->s.date, &y->s.date); else if (how == V_SIZE) { r = (y->s.type > 0) - (x->s.type > 0); if (!r && x->s.type <= 0) r = x->s.size < y->s.size ? -1 : x->s.size > y->s.size; } return r ? r : Stricmp(x->name, y->name);
}
void w_list(W, struct Dir *d)
{
    struct Ico *i, **p; struct RastPort r; LONG n = 0, k = 0, w = 0, y = 0; InitRastPort(&r); SetFont(&r, wb->lfont); EACH(i, &d->icons) { n++; k = TextLength(&r, i->name, i->len); if (k > w) w = k; } k = 0;
    if (n && (p = AllocVec(n * sizeof(*p), MEMF_PUBLIC))) { EACH(i, &d->icons) p[k++] = i; sort(wb, (APTR *)p, n, order, d->view); NEWLIST((struct List *)&d->icons); for (k = 0; k < n; k++) AddTail((struct List *)&d->icons, (struct Node *)p[k]); FreeVec(p); }
    EACH(i, &d->icons) { if (!i->list) { i->sx = i->x; i->sy = i->y; i->sp = i->placed; i->list = TRUE; } i->x = 4; i->y = y; i->w = w; i->h = wb->lfont->tf_YSize + 1; i->placed = 1; y += i->h; }
}
/* back to what it is as an icon */
void w_unlist(W, struct Ico *i) { if (!i->list) return; i->list = FALSE; i->x = i->sx; i->y = i->sy; i->placed = i->sp; w_measure(wb, i); }

/* size, bits, date: 38 letters in columns, whatever the length of the name */
void w_line(W, struct Dir *d, struct Ico *i, LONG x, LONG y)
{
    struct RastPort *r = d->w->RPort; char b[80], q[16]; struct DateTime *t; const UWORD *pen = wb->di->dri_Pens; const char *s = "hsparwed"; LONG k, n;
    SetFont(r, wb->lfont); SetDrMd(r, JAM2); SetAPen(r, pen[i->sel ? FILLPEN : BACKGROUNDPEN]); RectFill(r, x, y, x + i->w - 1, y + i->h - 2);
    SetAPen(r, pen[i->sel ? HIGHLIGHTTEXTPEN : TEXTPEN]); SetBPen(r, pen[i->sel ? FILLPEN : BACKGROUNDPEN]); Move(r, x, y + wb->lfont->tf_Baseline); Text(r, i->name, i->len);
    SetAPen(r, pen[i->sel ? SHINEPEN : BACKGROUNDPEN]); Move(r, x, y + i->h - 1); Draw(r, x + i->w, y + i->h - 1);
    for (k = 0; k < 40; k++) b[k] = ' ';
    if (i->s.type > 0) { s = w_text(wb, 68); while (*s == ' ') s++; } else { w_print(q, 16, "%ld", i->s.size); s = q; } n = length(s); if (n > 10) n = 10; CopyMem((APTR)s, b + 10 - n, n);
    for (s = "hsparwed", k = 0; k < 8; k++) b[11 + k] = ((i->s.prot & (128 >> k)) == 0) == (k > 3) ? s[k] : '-';
    if ((t = AllocVec(sizeof(*t) + 2 * LEN_DATSTRING, MEMF_PUBLIC | MEMF_CLEAR))) { t->dat_Stamp = i->s.date; t->dat_Format = FORMAT_DOS; t->dat_StrDate = (UBYTE *)(t + 1); t->dat_StrTime = t->dat_StrDate + LEN_DATSTRING; if (DateToStr(t)) { n = length(t->dat_StrDate); if (n > 9) n = 9; CopyMem(t->dat_StrDate, b + 20, n); n = length(t->dat_StrTime); if (n > 8) n = 8; CopyMem(t->dat_StrTime, b + 30, n); } FreeVec(t); }
    w_namepens(wb, r); Move(r, x + i->w, y + wb->lfont->tf_Baseline); Text(r, b, LINE); SetBPen(r, 0);
}

/* menu View By and Show */
void w_view(W, struct Dir *d, WORD v)
{
    struct Ico *i; if (!d->lock) return; d->setview = d->view = v; if (v == V_ICON) EACH(i, &d->icons) w_unlist(wb, i);
    d->ox = d->oy = 0; w_show(wb, d);
}
void w_all(W, struct Dir *d, BOOL all) { if (!d->lock) return; d->setshow = all ? DDFLAGS_SHOWALL : DDFLAGS_SHOWICONS; d->all = all; w_update(wb, d); }
/* a drawer's window opens as its icon says; if that says nothing, as the window it comes from. Older icons have nothing about it */
void w_howto(struct Dir *d, struct DiskObject *o)
{
    struct DrawerData *dd = o && ((ULONG)o->do_Gadget.UserData & 255) ? o->do_DrawerData : NULL;
    if (dd) { d->setshow = dd->dd_Flags & DDFLAGS_SHOWMASK; d->setview = dd->dd_ViewModes; if (d->setview > V_SIZE) d->setview = d->setview == DDVM_BYTYPE ? V_NAME : 0; if (d->setshow > 2) d->setshow = 0; }
    d->view = d->setview ? d->setview : d->up && d->up->view ? d->up->view : V_ICON; d->all = d->setshow ? d->setshow == DDFLAGS_SHOWALL : d->up && d->up->all;
}
