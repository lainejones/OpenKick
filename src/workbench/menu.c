/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: the menus. All windows share one strip; w_menustate sets what fits the active window and the selected icons */
#include "workbench.h"
void w_reset(W);
enum { M_BACKDROP, M_EXECUTE, M_REDRAW, M_UPDATEALL, M_LASTMSG, M_ABOUT, M_QUIT, M_NEWDRAWER, M_PARENT, M_CLOSE, M_UPDATE, M_CONTENTS, M_CLEANUP, M_SNAPWIN, M_SNAPALL, M_ONLYICONS, M_ALLFILES, M_BYICON, M_BYNAME, M_BYDATE, M_BYSIZE, M_OPEN, M_COPY, M_RENAME, M_INFORMATION, M_SNAPSHOT, M_UNSNAPSHOT, M_LEAVEOUT, M_PUTAWAY, M_DELETE, M_FORMAT, M_EMPTY, M_RESETWB };
struct Item { UBYTE type, text; BYTE user; UBYTE flags; BYTE not; };      /* the key is the text after the label */
#define TI(t) { NM_TITLE, t, 0, 0, 0 }
#define IT(t, f, u) { NM_ITEM, t, u, f, 0 }
#define SB(t, f, x, u) { NM_SUB, t, u, f, x }
static const struct Item strip[] = {
    TI(71), IT(73, CHECKIT | MENUTOGGLE, M_BACKDROP), IT(75, 0, M_EXECUTE), IT(77, 0, M_REDRAW), IT(79, 0, M_UPDATEALL), IT(81, 0, M_LASTMSG), IT(83, 0, M_ABOUT), IT(85, 0, M_QUIT),
    TI(87), IT(89, 0, M_NEWDRAWER), IT(91, 0, M_PARENT), IT(93, 0, M_CLOSE), IT(95, 0, M_UPDATE), IT(97, 0, M_CONTENTS), IT(99, 0, M_CLEANUP), IT(101, 0, -1), SB(137, 0, 0, M_SNAPWIN), SB(139, 0, 0, M_SNAPALL),
    IT(103, 0, -1), SB(149, CHECKIT, ~1, M_ONLYICONS), SB(151, CHECKIT, ~2, M_ALLFILES), IT(105, 0, -1), SB(141, CHECKIT, ~1, M_BYICON), SB(143, CHECKIT, ~2, M_BYNAME), SB(145, CHECKIT, ~4, M_BYDATE), SB(147, CHECKIT, ~8, M_BYSIZE),
    TI(107), IT(109, 0, M_OPEN), IT(111, 0, M_COPY), IT(113, 0, M_RENAME), IT(115, 0, M_INFORMATION), IT(117, 0, M_SNAPSHOT), IT(119, 0, M_UNSNAPSHOT), IT(121, 0, M_LEAVEOUT), IT(123, 0, M_PUTAWAY), IT(0, 0, -1), IT(127, 0, M_DELETE), IT(129, 0, M_FORMAT), IT(131, 0, M_EMPTY),
    TI(133), IT(135, 0, M_RESETWB) };

BOOL w_menus(W) { return (wb->vi = GetVisualInfoA(wb->scr, NULL)) && w_strip(wb); }
void w_newstrip(W) { struct Dir *d; EACH(d, &wb->dirs) ClearMenuStrip(d->w); FreeMenus(wb->menu); wb->menu = NULL; w_strip(wb); if (wb->menu) EACH(d, &wb->dirs) SetMenuStrip(d->w, wb->menu); w_menustate(wb); }
/* the strip, with the programs' items at the end of Tools */
BOOL w_strip(W)
{
    struct App *a; LONG n = 0; const LONG fix = sizeof(strip) / sizeof(*strip); struct NewMenu *m;
    ObtainSemaphore(&wb->sem); EACH(a, &wb->apps) if (a->type == AMTYPE_APPMENUITEM) { a->shown = 0; if (!a->gone && n < 62) n++; }
    if ((m = AllocVec((fix + n + 1) * sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR))) {
        for (n = 0; n < fix; n++) {
            const struct Item *q = &strip[n]; const char *key = q->type == NM_TITLE || !q->text ? "" : w_text(wb, q->text + 1);
            m[n].nm_Type = q->type; m[n].nm_Label = q->text ? (STRPTR)w_text(wb, q->text) : NM_BARLABEL; m[n].nm_CommKey = *key ? (STRPTR)key : NULL; m[n].nm_Flags = q->flags; m[n].nm_MutualExclude = q->not; m[n].nm_UserData = (APTR)(LONG)q->user;
        }
        EACH(a, &wb->apps) if (a->type == AMTYPE_APPMENUITEM && !a->gone && n < fix + 62) { m[n].nm_Type = NM_ITEM; m[n].nm_Label = a->text; m[n++].nm_UserData = a; a->shown = 1; }
        m[n].nm_Type = NM_END; wb->menu = CreateMenusA(m, NULL); FreeVec(m);
    }
    ReleaseSemaphore(&wb->sem); if (!wb->menu) return FALSE;
    if (!LayoutMenusA(wb->menu, wb->vi, T(GTMN_NewLookMenus, TRUE))) { FreeMenus(wb->menu); wb->menu = NULL; return FALSE; }
    if (wb->backdrop) wb->menu->FirstItem->Flags |= CHECKED;
    return TRUE;
}

void w_menustate(W)
{
    struct Dir *d; struct Ico *i; struct Menu *m, *w; struct MenuItem *t; BOOL any = FALSE, disk = FALSE, bin = FALSE, file = FALSE, in = wb->act && wb->act->lock;
    if (!wb->menu) return;
    EACH(d, &wb->dirs) EACH(i, &d->icons) if (i->sel) { any = TRUE; if (i->type == WBDISK) disk = TRUE; else if (i->type == WBGARBAGE) bin = TRUE; else file = TRUE; }
    w = wb->menu->NextMenu; m = w->NextMenu;
    if (any) m->Flags |= MENUENABLED; else m->Flags &= ~MENUENABLED;
#define SET(t, on) if (on) (t)->Flags |= ITEMENABLED; else (t)->Flags &= ~ITEMENABLED
    for (t = w->FirstItem; t; t = t->NextItem) switch ((LONG)GTMENUITEM_USERDATA(t)) { case M_NEWDRAWER: case M_PARENT: case M_CLOSE: case M_UPDATE: SET(t, in); break; case -1: if ((LONG)GTMENUITEM_USERDATA(t->SubItem) != M_SNAPWIN) { struct MenuItem *u; LONG k = (LONG)GTMENUITEM_USERDATA(t->SubItem) == M_BYICON ? (in ? wb->act->view - V_ICON : 0) : in && wb->act->all; SET(t, in); for (u = t->SubItem; u; u = u->NextItem, k--) if (k) u->Flags &= ~CHECKED; else u->Flags |= CHECKED; } }
    if (any) for (t = m->FirstItem; t; t = t->NextItem) switch ((LONG)GTMENUITEM_USERDATA(t)) { case M_DELETE: SET(t, file); break; case M_FORMAT: SET(t, disk); break; case M_EMPTY: SET(t, bin); }
}

void w_quit(W)
{
    if (wb->out && wb->lib.lib_OpenCnt <= 1) { w_say(wb, w_text(wb, 168), 1); return; }
    if (wb->running) { w_say(wb, w_text(wb, 167), (LONG)wb->running); return; }
    if (wb->lib.lib_OpenCnt > 1) { w_say(wb, w_text(wb, 168), (LONG)wb->lib.lib_OpenCnt - 1); return; }
    if (w_ask(wb, w_wbname, w_text(wb, 154), w_text(wb, 32))) wb->quit = TRUE;
}
static void execute(W)
{
    char con[120], *b = AllocVec(256, MEMF_PUBLIC | MEMF_CLEAR); BPTR in, dir, old; if (!b) return;
    if (w_asktext(wb, w_text(wb, 166), w_text(wb, 162), w_text(wb, 165), b, 256) && b[0]) {
        dir = Lock("RAM:", ACCESS_READ); old = CurrentDir(dir);
        in = (w_print(con, 120, "CON:0/25/640/150/%s/AUTO/WAIT", w_text(wb, 164)), Open(con, MODE_OLDFILE));
        if (!in || SystemTagList(b, T(SYS_Input, in, SYS_Output, 0, SYS_Asynch, TRUE, SYS_UserShell, TRUE)) == -1) { if (in) Close(in); w_say(wb, w_text(wb, 163)); }
        CurrentDir(old); if (dir) UnLock(dir);
    }
    FreeVec(b);
}
static void parent(W, struct Dir *d)
{
    BPTR up; if (d->from) { WindowToFront(d->from->in->w); ActivateWindow(d->from->in->w); return; }
    if ((up = ParentDir(d->lock))) w_opendir(wb, NULL, up); else w_say(wb, w_text(wb, 2));
}
static void backdrop(W, BOOL on)
{
    struct Dir *d; if (!on == !wb->backdrop) return; wb->backdrop = on;
    EACH(d, &wb->dirs) if (!d->lock) { w_closedir(wb, d); break; }
    w_opendir(wb, NULL, 0);
}

void w_menu(W, struct Dir *d, UWORD code)
{
    struct MenuItem *t; struct Dir *e; struct Ico *i;
    while (code != MENUNULL && wb->menu && (t = ItemAddress(wb->menu, code))) {
        code = t->NextSelect;
        switch ((LONG)GTMENUITEM_USERDATA(t)) {
        case M_BACKDROP: backdrop(wb, (t->Flags & CHECKED) != 0); return;
        case M_EXECUTE: execute(wb); break;
        case M_REDRAW: EACH(e, &wb->dirs) { w_draw(wb, e); RefreshWindowFrame(e->w); } break;
        case M_UPDATEALL: EACH(e, &wb->dirs) w_update(wb, e); w_memory(wb); break;
        case M_LASTMSG: if (wb->lastsay[0]) w_say(wb, "%s", wb->lastsay); break;
        case M_ABOUT: w_about(wb); break;
        case M_QUIT: w_quit(wb); return;
        case M_PARENT: parent(wb, d); return;
        case M_CLOSE: if (d->lock) { w_unselect(wb, NULL); w_closedir(wb, d); } w_memory(wb); return;
        case M_UPDATE: w_update(wb, d); break;
        case M_CONTENTS: EACH(e, &wb->dirs) if (e != d) EACH(i, &e->icons) w_select(wb, e, i, FALSE); EACH(i, &d->icons) if (!i->sel) i->sel = ++wb->seq, i->drawn = 2; for (i = (struct Ico *)d->icons.mlh_TailPred; i->n.mln_Pred; i = (struct Ico *)i->n.mln_Pred) if (i->drawn == 2) w_one(wb, d, i); w_menustate(wb); break;
        case M_CLEANUP: w_cleanup(wb, d); break;
        case M_SNAPWIN: w_snapwin(wb, d, FALSE); break;
        case M_SNAPALL: w_snapwin(wb, d, TRUE); break;
        case M_SNAPSHOT: case M_UNSNAPSHOT: EACH(e, &wb->dirs) EACH(i, &e->icons) if (i->sel) w_snapshot(wb, i, (LONG)GTMENUITEM_USERDATA(t) == M_SNAPSHOT); break;
        case M_COPY: w_copy(wb); break;
        case M_LEAVEOUT: w_leave(wb); break;
        case M_PUTAWAY: w_putaway(wb); break;
        case M_NEWDRAWER: w_newdrawer(wb, d); break;
        case M_RENAME: w_rename(wb); break;
        case M_INFORMATION: w_information(wb); break;
        case M_DELETE: w_delete(wb); break;
        case M_FORMAT: w_formatdisk(wb); break;
        case M_EMPTY: w_empty(wb); break;
        case M_OPEN: w_open(wb, NULL); return;
        case M_RESETWB: w_reset(wb); return;
        case M_BYICON: case M_BYNAME: case M_BYDATE: case M_BYSIZE: w_view(wb, d, (LONG)GTMENUITEM_USERDATA(t) - M_BYICON + V_ICON); return;       /* the marks have changed */
        case M_ONLYICONS: case M_ALLFILES: w_all(wb, d, (LONG)GTMENUITEM_USERDATA(t) == M_ALLFILES); return;
        default: if ((ULONG)GTMENUITEM_USERDATA(t) > 1000 && (LONG)GTMENUITEM_USERDATA(t) != -1) { LONG n; struct Ico **l = w_selected(wb, &n); w_send(wb, GTMENUITEM_USERDATA(t), l, n, 0, 0); if (l) FreeVec(l); break; }
        }
    }
}
