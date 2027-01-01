/* SPDX-License-Identifier: MPL-2.0 */
/* workbench.library: icons: reading, placing, drawing, finding */
#include "workbench.h"
#include <dos/filehandler.h>
#define EDGEX 4     /* the frame around an icon's image */
#define EDGEY 3     /* above; below one less */

#define NAMEX(i) ((((i)->w - (i)->tw) >> 1) + 1)      /* where the name starts, seen from the frame */

static struct RastPort *rp(struct Dir *d) { return d->w->RPort; }
static LONG length(const char *s) { LONG n = 0; while (s[n]) n++; return n; }

void w_measure(W, struct Ico *i)
{
    struct RastPort r; InitRastPort(&r); SetFont(&r, wb->font); i->cw = wb->lfont->tf_XSize; i->len = length(i->name); i->tw = TextLength(&r, i->name, i->len);
    i->w = i->d->do_Gadget.Width + 2 * EDGEX; i->h = i->d->do_Gadget.Height + 2 * EDGEY - 1;
}
BPTR w_home(struct Ico *i) { return i->lock ? i->lock : i->in->lock; }
struct Dir *w_root(W) { struct Dir *d; EACH(d, &wb->dirs) if (!d->lock) return d; return NULL; }
struct Ico *w_take(W, struct Dir *d, const char *name, struct DiskObject *o)
{
    struct Ico *i; LONG k; if (!o) return NULL;
    if (!(i = AllocVec(sizeof(*i), MEMF_PUBLIC | MEMF_CLEAR))) { FreeDiskObject(o); return NULL; }
    for (k = 0; k < 107 && name[k]; k++) i->name[k] = name[k];
    i->d = o; i->in = d; i->type = o->do_Type; w_measure(wb, i);
    if (o->do_CurrentX != NO_ICON_POSITION && o->do_CurrentY != NO_ICON_POSITION) i->x = o->do_CurrentX, i->y = o->do_CurrentY, i->placed = d->lock ? 1 : 2;       /* 2: if it is free (w_place) */
    AddTail((struct List *)&d->icons, (struct Node *)i); return i;
}
struct Ico *w_add(W, struct Dir *d, BPTR home, const char *name)
{
    BPTR old = CurrentDir(home); struct DiskObject *o = GetDiskObject((char *)name); BOOL bare = !o && d->all; struct Ico *i = w_take(wb, d, name, bare ? GetDiskObjectNew((char *)name) : o);
    CurrentDir(old); if (i && d->lock) { if ((i->bare = bare)) i->placed = 0; w_stat(wb, home, i); } return i;
}
void w_drop(W, struct Ico *i) { if (wb->drag) w_dragend(wb, FALSE); if (wb->grab == i) wb->grab = NULL; if (i->lock) UnLock(i->lock); if (i->win) i->win->from = NULL; if (wb->last == i) wb->last = NULL; Remove((struct Node *)i); if (i->app) i->app->ico = NULL; else FreeDiskObject(i->d); FreeVec(i); }
void w_freeicons(W, struct Dir *d) { while ((struct Node *)d->icons.mlh_Head->mln_Succ) w_drop(wb, (struct Ico *)d->icons.mlh_Head); }

/* the Workbench window: one icon for each volume that is there. Icons that stay keep their place */
struct vname { struct MinNode n; struct MsgPort *dev; char name[40]; };
/* a drive with a disk that has no volume: "DF0:NDOS", "DF0:????" (unreadable), "DF0:BUSY" */
#define there_(p) ((ULONG)(p) > 1024 && (TypeOfMem(p) || (ULONG)(p) >= 0xe00000 && (ULONG)(p) < 0x1000000))      /* DF0:'s are in the ROM */
static BOOL drive(W, struct DosList *l)
{
    struct FileSysStartupMsg *f = BADDR(((struct DeviceNode *)l)->dn_Startup); UBYTE *b; UWORD n; if (!l->dol_Task || !there_(f)) return FALSE;
    b = BADDR(f->fssm_Device); if (!there_(b)) return FALSE; for (n = 0; n < 64 && b[n + 1]; n++);      /* up to the 0: some count that, too, and one board's ROM counts wrong */
    return n > 7 && n < 64 && !Strnicmp(b + n - 6, ".device", 7);       /* no console, no network */
}
static BOOL nodos(W, struct vname *v)
{
    struct InfoData *d = AllocVec(sizeof(*d), MEMF_PUBLIC | MEMF_CLEAR); ULONG t; WORD k, n; BOOL r = FALSE; if (!d) return FALSE;
    if (DoPkt1(v->dev, ACTION_DISK_INFO, MKBADDR(d))) { t = d->id_DiskType; if (!d->id_VolumeNode && t && t != ID_NO_DISK_PRESENT) { if (t == ID_UNREADABLE_DISK) t = 0x3f3f3f3f; else for (k = 24; k >= 0; k -= 8) if ((t >> k & 0xff) < 0x20 || (t >> k & 0xff) > 0x7e) t = ID_NOT_REALLY_DOS; for (n = 0; v->name[n]; n++); v->name[n++] = ':'; for (k = 24; k >= 0; k -= 8) v->name[n++] = t >> k; v->name[n] = 0; r = TRUE; } }
    FreeVec(d); return r;
}
/* the icon of a disk that has none of its own. The Ram Disk's is a memory chip, if icon.library is ours; it knows one for this number only */
struct DiskObject *w_diskicon(W, BPTR lock)
{
    struct DiskObject *o = NULL; if (lock && ((struct FileLock *)BADDR(lock))->fl_Task == DeviceProc("RAM:")) o = GetDefDiskObject(0x52414D44);
    return o ? o : GetDefDiskObject(WBDISK);
}
void w_volumes(W, struct Dir *d)
{
    struct DosList *l; struct MinList names; struct vname *v, *nv; struct Ico *i, *nx; UBYTE *b; WORD k; char p[44]; BPTR lock, old; struct DiskObject *o;
    NEWLIST((struct List *)&names); l = LockDosList(LDF_VOLUMES | LDF_READ);
    while ((l = NextDosEntry(l, LDF_VOLUMES))) if (l->dol_Task && (v = AllocVec(sizeof(*v), MEMF_PUBLIC | MEMF_CLEAR))) { b = BADDR(l->dol_Name); for (k = 0; k < b[0] && k < 32; k++) v->name[k] = b[k + 1]; AddTail((struct List *)&names, (struct Node *)v); }
    UnLockDosList(LDF_VOLUMES | LDF_READ); l = LockDosList(LDF_DEVICES | LDF_READ);
    while ((l = NextDosEntry(l, LDF_DEVICES))) if (drive(wb, l) && (v = AllocVec(sizeof(*v), MEMF_PUBLIC | MEMF_CLEAR))) { b = BADDR(l->dol_Name); for (k = 0; k < b[0] && k < 32; k++) v->name[k] = b[k + 1]; v->dev = l->dol_Task; AddTail((struct List *)&names, (struct Node *)v); }
    UnLockDosList(LDF_DEVICES | LDF_READ);
    for (v = (struct vname *)names.mlh_Head; (nv = (struct vname *)v->n.mln_Succ); v = nv) if (v->dev && !nodos(wb, v)) { Remove((struct Node *)v); FreeVec(v); }
    for (i = (struct Ico *)d->icons.mlh_Head; (nx = (struct Ico *)i->n.mln_Succ); i = nx) { BOOL there = i->app != NULL; if (i->lock) { struct DosList *v = BADDR(((struct FileLock *)BADDR(i->lock))->fl_Volume); there = v && v->dol_Task; } EACH(v, &names) if (!Stricmp(v->name, i->name)) there = TRUE; if (!there) w_drop(wb, i); }
    while ((v = (struct vname *)RemHead((struct List *)&names))) {
        BOOL there = FALSE; EACH(i, &d->icons) if (!i->app && !i->lock && !Stricmp(v->name, i->name)) there = TRUE;
        if (!there && v->dev) w_take(wb, d, v->name, GetDefDiskObject(WBDISK));
        else if (!there) {
            w_print(p, 44, "%s:", v->name);
            if ((lock = Lock(p, ACCESS_READ))) { old = CurrentDir(lock); if (!(o = GetDiskObject("Disk"))) o = w_diskicon(wb, lock); w_take(wb, d, v->name, o); CurrentDir(old); w_backdrop(wb, lock, NULL, 0); UnLock(lock); }
        }
        FreeVec(v);
    }
}

/* the icon in the Workbench window that belongs into the drawer `home' */
static struct Ico *leftout(W, BPTR home, const char *name)
{
    struct Dir *r = w_root(wb); struct Ico *i; if (r) EACH(i, &r->icons) if (i->lock && !Stricmp(i->name, (char *)name) && SameLock(i->lock, home) == LOCK_SAME) return i; return NULL;
}
/* a line of .backdrop */
void w_leftout(W, BPTR home, const char *name) { struct Dir *r = w_root(wb); struct Ico *i; if (r && !leftout(wb, home, name) && (i = w_add(wb, r, home, name))) i->lock = DupLock(home); }
BOOL w_isout(W, BPTR home, const char *name) { return leftout(wb, home, name) != NULL; }

/* UpdateWorkbench: one icon of an open drawer has come, changed or gone. As in 3.1 a changed one is no longer selected, a drawer's open window stays with it, and closes when it is gone */
static void fresh(W, struct Dir *d, struct Ico *old, BPTR home, const char *name, BOOL there)
{
    struct Ico *n = NULL; struct Dir *win = NULL; BPTR lock = old ? old->lock : 0;
    if (there && !(n = w_add(wb, d, home, name))) return;
    if (old) { old->lock = 0; win = old->win; w_drop(wb, old); }
    if (n) n->lock = lock; else if (lock) UnLock(lock);
    if (!old && !n) return; if (n && (n->win = win)) win->from = n;
    if (old || d->view > V_ICON) w_show(wb, d); else { w_place(wb, d); w_extent(d); w_scrollbars(wb, d); w_one(wb, d, n); w_menustate(wb); } if (win && !n) w_closedir(wb, win);
}
void w_tell(W, BPTR lock, const char *name, BOOL there)
{
    struct Dir *d; struct Ico *i = leftout(wb, lock, name), *old; if (!Stricmp((char *)name, "Disk")) { BPTR up = ParentDir(lock); if (!up) return; UnLock(up); }
    if (i) { fresh(wb, i->in, i, lock, name, there); return; }
    EACH(d, &wb->dirs) if (d->lock && SameLock(d->lock, lock) == LOCK_SAME) { old = NULL; EACH(i, &d->icons) if (!Stricmp(i->name, (char *)name)) old = i; fresh(wb, d, old, lock, name, there); break; }
}
void w_show(W, struct Dir *d) { w_place(wb, d); w_extent(d); w_scrollbars(wb, d); w_draw(wb, d); w_menustate(wb); }

/* the room an icon takes, name included; x1 and y1 are the first free ones */
struct Room { LONG x0, y0, x1, y1; };
static void room(W, struct Ico *i, struct Room *r)
{
    r->x0 = i->x + (i->tw > i->w ? (i->w - i->tw) >> 1 : 0); r->x1 = r->x0 + (i->tw > i->w ? i->tw : i->w); r->y0 = i->y; r->y1 = i->y + i->h + 1 + wb->font->tf_YSize;
}
/* 0: nothing is there. Otherwise the line below all that is in the way */
static LONG below(W, struct Dir *d, struct Ico *me, struct Room *a, LONG gx, LONG gy)
{
    struct Ico *i; struct Room b; LONG y = -0x7fffffff; BOOL hit = FALSE;
    EACH(i, &d->icons) if (i != me && i->placed == 1) { room(wb, i, &b); if (a->x0 < b.x1 + gx && b.x0 < a->x1 + gx && a->y0 < b.y1 + gy && b.y0 < a->y1 + gy) { hit = TRUE; if (b.y1 + gy > y) y = b.y1 + gy; } }
    return hit ? y : -0x7fffffff;
}
#define FREE -0x7fffffff
/* icons without a place, as 3.1 does it (measured, tests/wbtest.py h): cells 66 wide, one every 78, filled from the top down, then to the right. An icon stands in the middle of its cell; a wider
   one begins at its left edge. In the Workbench window a saved place that is taken does not count */
#define CELL 66
#define STEP 78
void w_place(W, struct Dir *d)
{
    struct Ico *i; struct Rectangle r; struct Room a; LONG y, m, c, left, k; if (d->view > V_ICON) { w_list(wb, d); return; } w_inner(d, &r);
    EACH(i, &d->icons) if (i->placed != 1) {
        if (i->placed == 2) { room(wb, i, &a); if (below(wb, d, i, &a, 0, 0) == FREE) goto ok; }
        m = i->tw > i->w ? i->tw : i->w;
        for (left = 6; ; left += STEP) {
            i->x = m <= CELL ? left + CELL / 2 - (i->w >> 1) : left + ((m - i->w + 1) >> 1); c = m > CELL ? m : CELL;
            for (y = 4; ; y = k) {
                if (y > 4 && y + i->h + 2 + wb->font->tf_YSize > r.MaxY - r.MinY + 1) break;
                i->y = y; room(wb, i, &a); a.x0 = left; a.x1 = left + c; if ((k = below(wb, d, i, &a, 8, 3)) == FREE) goto ok;
                if (k <= y) k = y + 1;
            }
        }
ok:     i->placed = 1;
    }
}
/* menu Clean Up: strips 36 wide, from the left and in each from the top, make the order; then columns as wide as their widest icon */
void w_cleanup(W, struct Dir *d)
{
    struct Ico *i, *best, *col; struct Rectangle r; struct Room a; LONG mn = 0, left = 3, y, m, k, high; ULONG strip, bs; if (d->view > V_ICON) { w_show(wb, d); return; } w_inner(d, &r); high = r.MaxY - r.MinY + 1;
    EACH(i, &d->icons) { room(wb, i, &a); if (a.x0 < mn) mn = a.x0; i->placed = 3; }
#define NEXT() do { best = NULL; bs = 0; EACH(i, &d->icons) if (i->placed == 3) { room(wb, i, &a); strip = (ULONG)(a.x0 - mn + 1) / 36; if (!best || strip < bs || (strip == bs && i->y < best->y)) best = i, bs = strip; } } while (0)
    NEXT();
    while (best) {
        y = 4; m = 0;
        do {        /* placed 4: in this column. Its x is set when the column's width is known, but no longer looked at until then */
            best->y = y; best->placed = 4; if (best->w > m) m = best->w; if (best->tw > m) m = best->tw; y += best->h + 4 + wb->font->tf_YSize; NEXT();
        } while (best && y + best->h + 2 + wb->font->tf_YSize <= high);
        EACH(col, &d->icons) if (col->placed == 4) { k = ((m + 1) >> 1) - ((col->w + 1) >> 1); col->x = left + k; col->placed = 1; }
        left += m + 7;
    }
    w_show(wb, d);
}
void w_extent(struct Dir *d)
{
    struct Ico *i; BOOL first = TRUE; d->minx = d->miny = d->maxx = d->maxy = 0;
    EACH(i, &d->icons) {
        LONG w = i->tw > i->w ? i->tw : i->w, x = i->x + (i->tw > i->w ? (i->w - i->tw) >> 1 : 0), y = i->y + i->h + 10;     /* 3.1: a pixel more on both sides and below */
        if (i->list) { x = 1; w = 3 + i->w + LINE * i->cw; y = i->y + i->h - 1; }
        if (first || x - 1 < d->minx) d->minx = x - 1; if (first || i->y < d->miny) d->miny = i->y; if (first || x + w + 1 > d->maxx) d->maxx = x + w + 1; if (first || y > d->maxy) d->maxy = y; first = FALSE;
    }
}
struct Ico *w_at(W, struct Dir *d, LONG x, LONG y)
{
    struct Ico *i, *f = NULL; struct Rectangle r; w_inner(d, &r); if (x < r.MinX || x > r.MaxX || y < r.MinY || y > r.MaxY) return NULL;
    x += d->ox - r.MinX; y += d->oy - r.MinY;
    EACH(i, &d->icons) if (x >= i->x && x < i->x + i->w && y >= i->y && y < i->y + i->h) { f = i; break; }
    return f;
}

/* Draw() and RectFill() for an icon's frame, with an 8 on the stack, 4 bytes behind the return address. 3.1's Workbench happens to have one there, and NewIcons knows a frame by it
 * (and by the calls, WFLG_WBENCHWINDOW and the solid line pattern): without it "no borders" does nothing. tests/framespy.c shows it */
#define FRAMECALL(name, at) \
static void name(W, struct RastPort *r, LONG a, LONG b, LONG c, LONG d) \
{ \
    register LONG d0 __asm("d0") = a, d1 __asm("d1") = b, d2 __asm("d2") = c, d3 __asm("d3") = d; register APTR a1 __asm("a1") = r, a6 __asm("a6") = wb->gfx; \
    __asm volatile ("pea 8.w; clr.l -(sp); jsr " #at "(a6); addq.l #8,sp" : "+r"(d0), "+r"(d1), "+r"(a1) : "r"(d2), "r"(d3), "r"(a6) : "a0", "cc", "memory"); \
}
FRAMECALL(line, -246)
FRAMECALL(fill, -306)
/* draws im, the only picture of an icon that is selected. 3.1 turns every plane over: right with 4 or 8 colours, with more it gives colours nobody chose. Then only the first four pens
 * change places, as with 4 colours and with 3.2 */
void w_turned(W, struct RastPort *r, struct Image *im, LONG x, LONG y, LONG w, LONG h)
{
    LONG d = GetBitMapAttr(wb->scr->RastPort.BitMap, BMA_DEPTH), a = im ? w_reach(im, FALSE) : 0, b = im ? w_reach(im, TRUE) : 0; struct BitMap *bm = NULL; struct RastPort t; if (w <= 0 || h <= 0) return;
    if (d > 3 && a < 2000 && b < 2000 && (bm = AllocBitMap(a > w ? a : w, b > h ? b : h, d > 8 ? 8 : d, BMF_CLEAR, NULL))) {
        if (a > w || b > h) DrawImage(r, im, x, y);
        InitRastPort(&t); t.BitMap = bm; if (im) DrawImage(&t, im, 0, 0); BltBitMap(bm, 0, 0, bm, 0, 0, w, h, 0x50, 3, NULL); BltBitMapRastPort(bm, 0, 0, r, x, y, w, h, 0xc0); WaitBlit(); FreeBitMap(bm); return;
    }
    if (im) DrawImage(r, im, x, y); SetDrMd(r, COMPLEMENT); RectFill(r, x, y, x + w - 1, y + h - 1); SetDrMd(r, JAM1);
}
/* an icon's picture, as 3.1's Workbench does it: a bitmap as deep as the picture, not as the screen, and the blit from here. NewIcons, asked for no borders and pictures in fast RAM,
 * makes its mask of all the planes it gets: with DrawImage()'s empty ones above, the icon was gone. tests/p96test.py */
static void image(W, struct RastPort *r, struct Image *im, LONG x, LONG y)
{
    struct BitMap b; UBYTE *p = (UBYTE *)im->ImageData; PLANEPTR *q = b.Planes; LONG n = im->Depth;
    if (n > 8 || im->NextImage || im->PlanePick != (1L << n) - 1 || im->PlaneOnOff > im->PlanePick) { DrawImage(r, im, x, y); return; }
    InitBitMap(&b, n, im->Width, im->Height);
    for (; n > 0; n--) { *q++ = p; p += (LONG)b.BytesPerRow * b.Rows; }
    BltBitMapRastPort(&b, 0, 0, r, x + im->LeftEdge, y + im->TopEdge, im->Width, im->Height, 0xc0);
}
/* the caller has put the clip region in place */
void w_drawicon(W, struct Dir *d, struct Ico *i)
{
    struct RastPort *r = rp(d); struct Rectangle in; struct Gadget *g; struct Image *im; LONG x, y; BOOL comp;
    if (i->app) { ObtainSemaphore(&wb->sem); if (i->app->gone) { ReleaseSemaphore(&wb->sem); return; } }      /* its images are the program's */
    g = &i->d->do_Gadget; im = g->GadgetRender; comp = i->sel && !((g->Flags & GFLG_GADGHIGHBITS) == GFLG_GADGHIMAGE && g->SelectRender); i->drawn = 1;
    w_inner(d, &in); x = in.MinX + i->x - d->ox; y = in.MinY + i->y - d->oy;
    if (i->list) { if (y <= in.MaxY && y + i->h >= in.MinY) w_line(wb, d, i, x, y); goto out; }
    if (x > in.MaxX + 200 || y > in.MaxY || x + i->w < in.MinX - 200 || y + i->h + 20 < in.MinY) goto out;
    /* the frame: the line above and left takes the corners at its ends, as in 3.1 (frameiclass does it the other way round) */
    /* in the order of 3.1's calls: NewIcons knows a frame by it, and leaves it out if its user wants that (tests/framespy.c) */
    SetDrMd(r, JAM1); SetAPen(r, wb->di->dri_Pens[i->sel ? SHINEPEN : SHADOWPEN]); Move(r, x + i->w - 1, y + 1); line(wb, r, x + i->w - 1, y + 1, 0, 0); line(wb, r, x + i->w - 1, y + i->h - 1, 0, 0); line(wb, r, x, y + i->h - 1, 0, 0);
    SetAPen(r, wb->di->dri_Pens[i->sel ? SHADOWPEN : SHINEPEN]); line(wb, r, x, y, 0, 0); line(wb, r, x + i->w - 1, y, 0, 0);
    SetAPen(r, 0); fill(wb, r, x + 1, y + 1, x + i->w - 2, y + i->h - 2);
    if (i->sel && !comp) im = g->SelectRender;
    if (im && !comp) image(wb, r, im, x + EDGEX, y + EDGEY);
    if (comp) w_turned(wb, r, im, x + EDGEX, y + EDGEY, i->w - 2 * EDGEX, i->h - 2 * EDGEY);
    SetFont(r, wb->font); w_namepens(wb, r); Move(r, x + NAMEX(i), y + i->h + 1 + wb->font->tf_Baseline); Text(r, i->name, i->len);
out:if (i->app) ReleaseSemaphore(&wb->sem);
}
