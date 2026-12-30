/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: windows with icons */
#include "workbench.h"
enum { HPROP, VPROP, LEFT, RIGHT, UP, DOWN };

void w_inner(struct Dir *d, struct Rectangle *r) { struct Window *w = d->w; r->MinX = w->BorderLeft; r->MinY = w->BorderTop; r->MaxX = w->Width - w->BorderRight - 1; r->MaxY = w->Height - w->BorderBottom - 1; }

/* drawing stays inside the borders */
static struct Region *clip(W, struct Dir *d)
{
    struct Region *g = NewRegion(); struct Rectangle r; w_inner(d, &r);
    if (g && r.MaxX >= r.MinX && r.MaxY >= r.MinY) OrRectRegion(g, &r);
    LockLayer(0, d->w->WLayer); InstallClipRegion(d->w->WLayer, g); return g;
}
static void unclip(W, struct Dir *d, struct Region *g) { InstallClipRegion(d->w->WLayer, NULL); UnlockLayer(d->w->WLayer); if (g) DisposeRegion(g); }

/* the first of the list lies on top */
static void icons(W, struct Dir *d) { struct Ico *i; for (i = (struct Ico *)d->icons.mlh_TailPred; i->n.mln_Pred; i = (struct Ico *)i->n.mln_Pred) w_drawicon(wb, d, i); }
void w_draw(W, struct Dir *d) { struct Region *g; struct Rectangle r; w_backset(wb, d); g = clip(wb, d); w_inner(d, &r); if (r.MaxX >= r.MinX && r.MaxY >= r.MinY) EraseRect(d->w->RPort, r.MinX, r.MinY, r.MaxX, r.MaxY); icons(wb, d); unclip(wb, d, g); }
void w_one(W, struct Dir *d, struct Ico *i) { struct Region *g = clip(wb, d); w_drawicon(wb, d, i); unclip(wb, d, g); }

/* a part of the window anew */
static void part(W, struct Dir *d, const struct Rectangle *r)
{
    struct Region *g; struct Rectangle in; struct Ico *k; LONG m, x, y; if (r->MaxX < r->MinX || r->MaxY < r->MinY || !(g = NewRegion())) return; w_inner(d, &in);
    OrRectRegion(g, r); LockLayer(0, d->w->WLayer); InstallClipRegion(d->w->WLayer, g); EraseRect(d->w->RPort, r->MinX, r->MinY, r->MaxX, r->MaxY);
    for (k = (struct Ico *)d->icons.mlh_TailPred; k->n.mln_Pred; k = (struct Ico *)k->n.mln_Pred) { m = k->tw > k->w ? (k->tw - k->w + 1) >> 1 : 0; x = in.MinX + k->x - d->ox; y = in.MinY + k->y - d->oy; if ((k->list || (x - m <= r->MaxX && x + k->w + m >= r->MinX)) && y <= r->MaxY && y + k->h + 1 + wb->font->tf_YSize >= r->MinY) w_drawicon(wb, d, k); }
    unclip(wb, d, g);
}
/* only what is under an icon that is, or was, at x, y */
void w_patch(W, struct Dir *d, struct Ico *i, LONG x, LONG y)
{
    struct Rectangle in, r; LONG m; if (d->view > V_ICON) return; m = i->tw > i->w ? (i->tw - i->w + 1) >> 1 : 0; w_inner(d, &in); x += in.MinX - d->ox; y += in.MinY - d->oy;
    if (x - m > in.MaxX || x + i->w + m < in.MinX || y > in.MaxY || y + i->h + 1 + wb->font->tf_YSize < in.MinY) return;
    r.MinX = x - m > in.MinX ? x - m : in.MinX; r.MaxX = x + i->w + m < in.MaxX ? x + i->w + m : in.MaxX; r.MinY = y > in.MinY ? y : in.MinY; m = y + i->h + wb->font->tf_YSize; r.MaxY = m < in.MaxY ? m : in.MaxY; part(wb, d, &r);
}
void w_busy(W, BOOL on) { struct Dir *d; EACH(d, &wb->dirs) SetWindowPointerA(d->w, on ? T(WA_BusyPointer, TRUE) : NULL); }

static void range(struct Dir *d, BOOL v, LONG *lo, LONG *vis, LONG *total)
{
    struct Rectangle r; LONG o, hi; w_inner(d, &r); *vis = v ? r.MaxY - r.MinY + 1 : r.MaxX - r.MinX + 1; if (*vis < 1) *vis = 1; o = v ? d->oy : d->ox;
    *lo = v ? d->miny : d->minx; hi = v ? d->maxy : d->maxx; if (o < *lo) *lo = o; if (o + *vis > hi) hi = o + *vis; *total = hi - *lo;
}
void w_scrollbars(W, struct Dir *d)
{
    LONG lo, vis, tot; range(d, FALSE, &lo, &vis, &tot); SetGadgetAttrsA(d->g[HPROP], d->w, NULL, T(PGA_Total, tot, PGA_Visible, vis, PGA_Top, d->ox - lo));
    range(d, TRUE, &lo, &vis, &tot); SetGadgetAttrsA(d->g[VPROP], d->w, NULL, T(PGA_Total, tot, PGA_Visible, vis, PGA_Top, d->oy - lo));
}
/* What stays in sight is copied; the strip that comes in is drawn, and what was behind another window before: ScrollRaster() leaves that in the DamageList. All of it anew if something was still to be drawn, or if there is a picture: that does not move with the icons */
static void scrollto(W, struct Dir *d, LONG x, LONG y)
{
    LONG dx = x - d->ox, dy = y - d->oy, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy; struct Layer *l = d->w->WLayer; struct Region *g = l->DamageList; struct RegionRectangle *q; struct Rectangle r; BOOL copy;
    if (!dx && !dy) return; w_inner(d, &r); d->ox = x; d->oy = y; LockLayer(0, l);
    copy = (!dx || !dy) && ax <= r.MaxX - r.MinX && ay <= r.MaxY - r.MinY && l->BackFill == LAYERS_BACKFILL && w_backhook(wb, d) == LAYERS_BACKFILL && !(l->Flags & LAYERREFRESH) && !g->RegionRectangle;
    if (copy) {
        SetBPen(d->w->RPort, 0); ScrollRaster(d->w->RPort, dx, dy, r.MinX, r.MinY, r.MaxX, r.MaxY); if (dx > 0) r.MinX = r.MaxX - dx + 1; else if (dx) r.MaxX = r.MinX - dx - 1; else if (dy > 0) r.MinY = r.MaxY - dy + 1; else r.MaxY = r.MinY - dy - 1; part(wb, d, &r);
        for (q = g->RegionRectangle; q; q = q->Next) { r = q->bounds; r.MinX += g->bounds.MinX; r.MaxX += g->bounds.MinX; r.MinY += g->bounds.MinY; r.MaxY += g->bounds.MinY; part(wb, d, &r); }
        ClearRegion(g); l->Flags &= ~(LAYERREFRESH | LAYERIREFRESH | LAYERIREFRESH2);
    }
    UnlockLayer(l); if (!copy) w_draw(wb, d);
}

/* scroll bars and arrows, as boopsi gadgets: their news come as IDCMP_IDCMPUPDATE. Sizes are the images' own */
static BOOL gadgets(W, struct Dir *d)
{
    static const UBYTE which[4] = { LEFTIMAGE, RIGHTIMAGE, UPIMAGE, DOWNIMAGE }; WORD k, sw = 18, sh = 10, aw, ah; struct Image *z = NULL;
    if ((z = NewObjectA(NULL, "sysiclass", T(SYSIA_DrawInfo, (ULONG)wb->di, SYSIA_Which, SIZEIMAGE, SYSIA_Size, wb->scr->Flags & SCREENHIRES ? SYSISIZE_MEDRES : SYSISIZE_LOWRES)))) { sw = z->Width; sh = z->Height; DisposeObject(z); }
    for (k = 0; k < 4; k++) if (!(d->im[k] = NewObjectA(NULL, "sysiclass", T(SYSIA_DrawInfo, (ULONG)wb->di, SYSIA_Which, which[k], SYSIA_Size, wb->scr->Flags & SCREENHIRES ? SYSISIZE_MEDRES : SYSISIZE_LOWRES)))) return FALSE;
    aw = d->im[0]->Width; ah = d->im[2]->Height;
#define COMMON(id) GA_ID, id, ICA_TARGET, ICTARGET_IDCMP, GA_RelVerify, TRUE
    d->g[HPROP] = NewObjectA(NULL, "propgclass", T(COMMON(1), GA_Left, 3, GA_RelBottom, 3 - sh, GA_RelWidth, -5 - sw - 2 * aw, GA_Height, sh - 4, GA_BottomBorder, TRUE, PGA_Freedom, FREEHORIZ, PGA_NewLook, TRUE, PGA_Borderless, TRUE, PGA_Total, 1, PGA_Visible, 1));
    d->g[VPROP] = NewObjectA(NULL, "propgclass", T(GA_Previous, (ULONG)d->g[HPROP], COMMON(2), GA_RelRight, 5 - sw, GA_Top, wb->scr->BarHeight + 2, GA_Width, sw - 8, GA_RelHeight, -wb->scr->BarHeight - 3 - sh - 2 * ah, GA_RightBorder, TRUE, PGA_Freedom, FREEVERT, PGA_NewLook, TRUE, PGA_Borderless, TRUE, PGA_Total, 1, PGA_Visible, 1));
    d->g[UP] = NewObjectA(NULL, "buttongclass", T(GA_Previous, (ULONG)d->g[VPROP], COMMON(3), GA_Immediate, TRUE, GA_RelRight, 1 - sw, GA_RelBottom, 1 - sh - 2 * ah, GA_RightBorder, TRUE, GA_Image, (ULONG)d->im[2]));
    d->g[DOWN] = NewObjectA(NULL, "buttongclass", T(GA_Previous, (ULONG)d->g[UP], COMMON(4), GA_Immediate, TRUE, GA_RelRight, 1 - sw, GA_RelBottom, 1 - sh - ah, GA_RightBorder, TRUE, GA_Image, (ULONG)d->im[3]));
    d->g[LEFT] = NewObjectA(NULL, "buttongclass", T(GA_Previous, (ULONG)d->g[DOWN], COMMON(5), GA_Immediate, TRUE, GA_RelRight, 1 - sw - 2 * aw, GA_RelBottom, 1 - sh, GA_BottomBorder, TRUE, GA_Image, (ULONG)d->im[0]));
    d->g[RIGHT] = NewObjectA(NULL, "buttongclass", T(GA_Previous, (ULONG)d->g[LEFT], COMMON(6), GA_Immediate, TRUE, GA_RelRight, 1 - sw - aw, GA_RelBottom, 1 - sh, GA_BottomBorder, TRUE, GA_Image, (ULONG)d->im[1]));
    for (k = 0; k < 6; k++) if (!d->g[k]) return FALSE; return TRUE;
}

/* 4061 and M, 25 and K: from blocks and their size */
static ULONG amount(char *unit, ULONG blocks, ULONG size)
{
    ULONG k = size >= 1024 ? (blocks < 0xffffffff / (size >> 10) ? blocks * (size >> 10) : 0xffffffff) : (blocks >> 10) * size + ((blocks & 1023) * size >> 10); char u = 'K';
    if (k >= 10240) k >>= 10, u = 'M'; *unit = u; return k;
}
void w_title(W, struct Dir *d, BOOL disk)
{
    struct InfoData *i; char f, u; ULONG full, n1, n2;
    w_print(d->title, 180, "%s", d->lock ? d->name : w_wbname);
    if (!disk || !(i = AllocVec(sizeof(*i), MEMF_PUBLIC | MEMF_CLEAR))) return;
    if (Info(d->lock, i)) {
        ULONG n = i->id_NumBlocks, b = i->id_NumBlocksUsed; while (n > 40000000) n >>= 1, b >>= 1; full = n ? b * 100 / n : 100; n1 = amount(&f, i->id_NumBlocks - i->id_NumBlocksUsed, i->id_BytesPerBlock); n2 = amount(&u, i->id_NumBlocksUsed, i->id_BytesPerBlock);
        w_print(w_print(d->title, 110, "%s", d->name), 70, w_text(wb, 156), full, n1, (LONG)f, n2, (LONG)u);
    }
    FreeVec(i);
}

/* windows whose drawer's icon has been read again find it by its name */
static void relink(W, struct Dir *d)
{
    struct Dir *s; struct Ico *i;
    EACH(s, &wb->dirs) if (s != d && s->up == d && !s->from) EACH(i, &d->icons) if (!i->win && (i->type == WBDISK || i->type == WBDRAWER || i->type == WBGARBAGE) && !Stricmp(i->name, s->name)) { s->from = i; i->win = s; i->sel = ++wb->seq; break; }
}
static void fill(W, struct Dir *d)
{
    SetWindowPointerA(d->w, T(WA_BusyPointer, TRUE)); if (d->lock) w_read(wb, d); else { w_volumes(wb, d); w_apps(wb, FALSE); } relink(wb, d);
    w_place(wb, d); w_extent(d); w_scrollbars(wb, d); w_draw(wb, d); SetWindowPointerA(d->w, NULL); w_menustate(wb);
}
void w_update(W, struct Dir *d) { if (d->lock) w_freeicons(wb, d); fill(wb, d); }

/* from: the icon that is opened; NULL: the Workbench window, or with a lock (which is kept) that drawer, whose icon is not to be seen anywhere */
struct Dir *w_opendir(W, struct Ico *from, BPTR lock)
{
    struct Dir *d, *s; struct Ico *i; LONG x = 0, y = wb->scr->BarHeight + 1, w = wb->scr->Width, h = wb->scr->Height - wb->scr->BarHeight - 1; BPTR old; struct DrawerData *dd; struct DiskObject *o = NULL; BOOL disk = FALSE, root = !from && !lock, back = root && wb->backdrop; char *p;
    if (from && from->win) { WindowToFront(from->win->w); ActivateWindow(from->win->w); return from->win; }
    if (lock) EACH(s, &wb->dirs) if (s->lock && SameLock(s->lock, lock) == LOCK_SAME) { UnLock(lock); WindowToFront(s->w); ActivateWindow(s->w); return s; }
    if (!(d = AllocVec(sizeof(*d), MEMF_PUBLIC | MEMF_CLEAR))) { if (lock) UnLock(lock); return NULL; }
    NEWLIST((struct List *)&d->icons); d->from = from;
    if (from) {
        d->up = from->in; disk = from->type == WBDISK; CopyMem(from->name, d->name, 108);
        if (disk) { char q[44]; w_print(q, 44, "%s:", from->name); d->lock = Lock(q, ACCESS_READ); } else { old = CurrentDir(w_home(from)); d->lock = Lock(from->name, ACCESS_READ); CurrentDir(old); }
        if (!d->lock) { w_say(wb, w_text(wb, 14)); d->from = NULL; FreeVec(d); return NULL; }
    } else if (lock) {
        char *q = AllocVec(512, MEMF_PUBLIC); LONG k;
        d->lock = lock;
        if (q && NameFromLock(lock, q, 512)) {
            for (k = 0; q[k]; k++) ; disk = k && q[k - 1] == ':'; if (disk) { old = CurrentDir(lock); o = GetDiskObject("Disk"); CurrentDir(old); q[k - 1] = 0; } else o = GetDiskObject(q);
            p = FilePart(q); for (k = 0; k < 107 && p[k]; k++) d->name[k] = p[k];
        }
        if (q) FreeVec(q);
        if (disk) d->up = w_root(wb);
        else if ((old = ParentDir(lock))) { EACH(s, &wb->dirs) if (s->lock && SameLock(s->lock, old) == LOCK_SAME) d->up = s; UnLock(old); }
    }
    if (d->lock) {
        x = y = 50; w = 400; h = 100;
        if ((dd = from ? from->d->do_DrawerData : o ? o->do_DrawerData : NULL)) { x = dd->dd_NewWindow.LeftEdge; y = dd->dd_NewWindow.TopEdge; w = dd->dd_NewWindow.Width; h = dd->dd_NewWindow.Height; d->ox = dd->dd_CurrentX; d->oy = dd->dd_CurrentY; }
        w_howto(d, from ? from->d : o); if (o) FreeDiskObject(o);
        if (!from) EACH(s, &wb->dirs) EACH(i, &s->icons) if (s == d->up && !i->win && !Stricmp(i->name, d->name)) { d->from = from = i; }
    }
    w_title(wb, d, disk);
    if (back) d->w = OpenWindowTagList(NULL, T(WA_Left, x, WA_Top, y, WA_Width, w, WA_Height, h, WA_CustomScreen, (ULONG)wb->scr, WA_BackFill, (ULONG)w_backhook(wb, d), WA_Flags, WFLG_BACKDROP | WFLG_BORDERLESS | WFLG_SIMPLE_REFRESH | WFLG_REPORTMOUSE | WFLG_ACTIVATE | WFLG_NEWLOOKMENUS | WFLG_WBENCHWINDOW));
    else if (gadgets(wb, d)) d->w = OpenWindowTagList(NULL, T(WA_Left, x, WA_Top, y, WA_Width, w, WA_Height, h, WA_MinWidth, 92, WA_MinHeight, 65, WA_MaxWidth, ~0, WA_MaxHeight, ~0, WA_AutoAdjust, TRUE, WA_Title, (ULONG)d->title, WA_CustomScreen, (ULONG)wb->scr, WA_BackFill, (ULONG)w_backhook(wb, d),
        WA_Flags, WFLG_SIZEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_SIZEBRIGHT | WFLG_SIZEBBOTTOM | WFLG_SIMPLE_REFRESH | WFLG_REPORTMOUSE | WFLG_ACTIVATE | WFLG_NEWLOOKMENUS | WFLG_WBENCHWINDOW, WA_Gadgets, (ULONG)d->g[HPROP]));
    if (!d->w) { d->from = NULL; w_closedir(wb, d); return NULL; }
    d->w->UserPort = wb->port; ModifyIDCMP(d->w, (root ? 0xd836e : 0xc036e) | IDCMP_IDCMPUPDATE);
    if (root) wb->proc->pr_WindowPtr = d->w; else if (from) { from->win = d; if ((!lock || !disk) && !from->sel) w_select(wb, from->in, from, TRUE); }
    wb->act = d; if (wb->menu) SetMenuStrip(d->w, wb->menu); if (root) AddHead((struct List *)&wb->dirs, (struct Node *)d); else AddTail((struct List *)&wb->dirs, (struct Node *)d);
    if (root) EACH(s, &wb->dirs) if (s != d && !s->up) { BPTR up = ParentDir(s->lock); if (up) UnLock(up); else s->up = d; }      /* the windows of volumes hang below it */
    fill(wb, d); w_memory(wb); return d;
}
void w_closedir(W, struct Dir *d)
{
    struct Message *m, *n; struct Dir *s; struct Ico *i; WORD k;
    EACH(i, &d->icons) if (i->win) i->win->from = NULL;
    if (d->n.mln_Succ) Remove((struct Node *)d);
    if (d->w) {     /* one port for all windows: take out what is still waiting for this one */
        ClearMenuStrip(d->w); Forbid(); for (m = (struct Message *)wb->port->mp_MsgList.lh_Head; (n = (struct Message *)m->mn_Node.ln_Succ); m = n) if (m->mn_Node.ln_Type != NT_REPLYMSG && ((struct IntuiMessage *)m)->IDCMPWindow == d->w && ((struct IntuiMessage *)m)->Class != IDCMP_WBENCHMESSAGE) { Remove(&m->mn_Node); ReplyMsg(m); }
        d->w->UserPort = NULL; ModifyIDCMP(d->w, 0); Permit(); if (wb->proc->pr_WindowPtr == d->w) wb->proc->pr_WindowPtr = NULL; CloseWindow(d->w);
    }
    for (k = 0; k < 6; k++) if (d->g[k]) DisposeObject(d->g[k]); for (k = 0; k < 4; k++) if (d->im[k]) DisposeObject(d->im[k]);
    if (d->from) d->from->win = NULL; EACH(s, &wb->dirs) { if (s->from && s->from->in == d) s->from = NULL; if (s->up == d) s->up = NULL; } if (wb->act == d) wb->act = NULL;
    if (d->from && d->from->sel && d->from->in->w) { d->from->sel = 0; w_one(wb, d->from->in, d->from); }       /* an open drawer's icon is a selected one */
    w_freeicons(wb, d); if (d->lock) UnLock(d->lock); FreeVec(d);
}

/* the screen's title: memory, unless there is something to say (ask.c). The windows share the text */
void w_memory(W)
{
    struct Dir *d; ULONG c = AvailMem(MEMF_CHIP);
    w_print(wb->say, 128, w_text(wb, 26), c, AvailMem(MEMF_ANY) - c); wb->mem = 1;
    EACH(d, &wb->dirs) SetWindowTitles(d->w, (char *)-1, wb->say);
}

void w_select(W, struct Dir *d, struct Ico *i, BOOL on) { if (!i->sel == !on) return; i->sel = on ? ++wb->seq : 0; w_one(wb, d, i); }
void w_unselect(W, struct Ico *but) { struct Dir *d; struct Ico *i; EACH(d, &wb->dirs) EACH(i, &d->icons) if (i != but) w_select(wb, d, i, FALSE); }

static void release(W, struct Dir *d) { if (d->w->IDCMPFlags & IDCMP_MOUSEMOVE) ModifyIDCMP(d->w, d->w->IDCMPFlags & ~IDCMP_MOUSEMOVE); }
/* is the message older than what was said last, or hardly younger? A window that is active again when a question goes away must not wipe out the answer to it */
static BOOL before(struct IntuiMessage *m, W) { LONG s = m->Seconds - wb->says; return s < 0 || (s < 2 && s * 1000 + (LONG)(m->Micros / 1000) - (LONG)(wb->saym / 1000) < 300); }
void w_message(W, struct Dir *d, struct IntuiMessage *m)
{
    struct Ico *i; LONG lo, vis, tot, v = (LONG)m->IAddress;
    switch (m->Class) {
    case IDCMP_CLOSEWINDOW: if (d->lock) { w_unselect(wb, NULL); w_closedir(wb, d); w_memory(wb); } else w_quit(wb); break;
    case IDCMP_REFRESHWINDOW: BeginRefresh(d->w); EndRefresh(d->w, TRUE); w_draw(wb, d); break;
    case IDCMP_NEWSIZE: w_scrollbars(wb, d); w_draw(wb, d); break;
    case IDCMP_DISKINSERTED: case IDCMP_DISKREMOVED: fill(wb, d); w_memory(wb); break;
    case IDCMP_ACTIVEWINDOW: wb->act = d; w_menustate(wb); if (!before(m, wb)) w_memory(wb); break;
    case IDCMP_INACTIVEWINDOW: release(wb, d); w_dragend(wb, FALSE); break;
    case IDCMP_MENUPICK: release(wb, d); w_dragend(wb, FALSE); if (m->Code != MENUNULL) w_menu(wb, d, m->Code); else if (!before(m, wb)) w_memory(wb); break;
    case IDCMP_IDCMPUPDATE:
        if (m->Code == 1 && v != -1) { range(d, FALSE, &lo, &vis, &tot); scrollto(wb, d, lo + v, d->oy); }
        else if (m->Code == 2 && v != -1) { range(d, TRUE, &lo, &vis, &tot); scrollto(wb, d, d->ox, lo + v); }
        else if (m->Code >= 3) {
            BOOL ver = m->Code < 5; LONG o = ver ? d->oy : d->ox, s = m->Code & 1 ? -8 : 8; range(d, ver, &lo, &vis, &tot);
            if (ver && d->view > V_ICON) { LONG h = wb->lfont->tf_YSize + 1; o = s > 0 ? (o / h + 1) * h : (o - 1) / h * h; } else o += s;       /* a list goes line by line */
            if (o + vis > lo + tot) o = lo + tot - vis; if (o < lo) o = lo;
            if (ver) scrollto(wb, d, d->ox, o); else scrollto(wb, d, o, d->oy); w_scrollbars(wb, d);
        }
        break;
    case IDCMP_MOUSEBUTTONS:
        if (m->Code == SELECTUP) { release(wb, d); w_dragto(wb, d->w->LeftEdge + m->MouseX, d->w->TopEdge + m->MouseY); w_dragend(wb, TRUE); break; }
        if (m->Code != SELECTDOWN) break;
        i = w_at(wb, d, m->MouseX, m->MouseY); if (!(m->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))) w_unselect(wb, i); if (!i) { wb->last = NULL; w_menustate(wb); if (!before(m, wb)) w_memory(wb); break; }
        if (wb->last == i && DoubleClick(wb->clicks, wb->clickm, m->Seconds, m->Micros)) { wb->last = NULL; w_select(wb, d, i, TRUE); w_menustate(wb); w_open(wb, i); break; }
        w_select(wb, d, i, !i->sel || !(m->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))); w_menustate(wb);
        wb->last = i; wb->clicks = m->Seconds; wb->clickm = m->Micros;
        if (i->sel) { wb->grab = i; wb->gx = d->w->LeftEdge + m->MouseX; wb->gy = d->w->TopEdge + m->MouseY; ModifyIDCMP(d->w, d->w->IDCMPFlags | IDCMP_MOUSEMOVE); }
        break;
    }
}
