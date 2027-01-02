/* SPDX-License-Identifier: MPL-2.0 */
/* icon.library for OpenKick.
 *
 * Every call answers like 3.1's icon.library 40.1 (tests/iconcmp.c asks both); docs/icon.md lists where it does not.
 * Inside it is different: a file is read in one piece and not field by field, every length in it is checked, and the built-in icons
 * are drawn from a few rectangles each.
 * No global variables: this runs in the ROM.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <intuition/intuition.h>
#include <workbench/workbench.h>
#include <proto/intuition.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/wb.h>
#include "extra.h"

struct IconBase {
    struct Library lib;
    BPTR seg;
    struct ExecBase *sys;
    struct DosLibrary *dos;
    struct Library *colour;                     /* okicon.library, opened for the first icon that needs it */
    UWORD none;                                 /* there is none; 52 bytes, see entry.S */
};

#define SysBase (b->sys)
#define DOSBase (b->dos)
#define REG(r) __asm(#r)

#define SLOTS 10                                /* in every MemList of a FreeList */
#define BUFSIZE 1024

/* What 3.1 takes for a DrawerData: the documented part and room for Workbench's own notes, 0, with an empty list in it if the icon came from a file.
   Workbench gets its icons from here and writes there. */
#define DRAWERSIZE 472
#define DRAWERLIST 434

/* one of these for every call that touches a file: buffer and name, off the caller's stack */
struct Work {
    ULONG size;                                 /* of this */
    BPTR f;
    LONG pos, len;                              /* in buf */
    LONG err;
    ULONG pad;
    UBYTE buf[BUFSIZE];
    char name[4];                               /* and more */
};

static ULONG length(const char *s) { const char *p = s; while (*p) p++; return p - s; }
static char *append(char *to, const char *s) { while ((*to = *s++)) to++; return to; }
static UBYTE fold(UBYTE c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

struct Library *i_init(register struct IconBase *b REG(d0), register BPTR seg REG(a0), register struct ExecBase *sys REG(a6))
{
    b->seg = seg; b->sys = sys;
    b->lib.lib_Revision = 100;
    if (!(b->dos = (struct DosLibrary *)OpenLibrary("dos.library", 37))) {
        ULONG n = b->lib.lib_NegSize; FreeMem((UBYTE *)b - n, n + b->lib.lib_PosSize); return NULL;
    }
    return &b->lib;
}
struct Library *i_open(register struct IconBase *b REG(a6)) { b->lib.lib_OpenCnt++; b->lib.lib_Flags &= ~LIBF_DELEXP; return &b->lib; }
ULONG i_close(register struct IconBase *b REG(a6)) { b->lib.lib_OpenCnt--; return 0; }

/* ------------------------------------------------------------------ memory lists */

static void newlist(struct List *l) { l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = NULL; l->lh_TailPred = (struct Node *)&l->lh_Head; }

LONG i_AddFreeList(register struct FreeList *f REG(a0), register APTR mem REG(a1), register ULONG size REG(a2), register struct IconBase *b REG(a6))
{
    struct List *l = &f->fl_MemList; struct MemList *m; struct MemEntry *e;
    if (!l->lh_Head) { newlist(l); f->fl_NumFree = 0; }
    if (f->fl_NumFree <= 0) {
        if (!(m = AllocMem(sizeof(struct MemList) + (SLOTS - 1) * sizeof(struct MemEntry), MEMF_PUBLIC | MEMF_CLEAR))) return 0;
        m->ml_NumEntries = SLOTS; AddTail(l, &m->ml_Node); f->fl_NumFree = SLOTS;
    }
    m = (struct MemList *)l->lh_TailPred;
    e = &m->ml_ME[m->ml_NumEntries - f->fl_NumFree--];
    e->me_Addr = mem; e->me_Length = size;
    return 1;
}

APTR i_FreeAlloc(register struct FreeList *f REG(a0), register ULONG size REG(a1), register ULONG type REG(a2), register struct IconBase *b REG(a6))
{
    APTR p = AllocMem(size, type);
    if (p && !i_AddFreeList(f, p, size, b)) { FreeMem(p, size); p = NULL; }
    return p;
}

/* The list may lie in memory that is on it (every DiskObject's does): empty it first, then give the memory back. A second call finds nothing. */
void i_FreeFreeList(register struct FreeList *f REG(a0), register struct IconBase *b REG(a6))
{
    struct MemList *m, *next, *last;
    if (!f || !(m = (struct MemList *)f->fl_MemList.lh_Head)) return;
    last = (struct MemList *)f->fl_MemList.lh_TailPred;
    newlist(&f->fl_MemList); f->fl_NumFree = 0;
    if ((struct List *)last == &f->fl_MemList) return;                  /* nothing on it */
    for (;; m = next) {
        next = (struct MemList *)m->ml_Node.ln_Succ;
        if (m == last) next = NULL;
        FreeEntry(m);
        if (!next) return;
    }
}

void i_FreeDiskObject(register struct DiskObject *d REG(a0), register struct IconBase *b REG(a6))
{
    if (d) i_FreeFreeList((struct FreeList *)(d + 1), b);
}

static struct DiskObject *newobject(struct IconBase *b)
{
    ULONG size = sizeof(struct DiskObject) + sizeof(struct FreeList);
    struct DiskObject *d = AllocMem(size, MEMF_PUBLIC | MEMF_CLEAR);
    if (d && !i_AddFreeList((struct FreeList *)(d + 1), d, size, b)) { FreeMem(d, size); d = NULL; }
    return d;
}

/* ------------------------------------------------------------------ files */

/* pre + name + post */
static struct Work *work(const char *pre, const char *name, const char *post, struct IconBase *b)
{
    ULONG size = sizeof(struct Work) + length(pre) + length(name) + length(post);
    struct Work *w = AllocMem(size, MEMF_PUBLIC);
    if (!w) { SetIoErr(ERROR_NO_FREE_STORE); return NULL; }
    w->size = size; w->f = 0; w->pos = w->len = w->err = 0;
    append(append(append(w->name, pre), name), post);
    return w;
}
static void done(struct Work *w, struct IconBase *b) { LONG e = w->err; FreeMem(w, w->size); SetIoErr(e); }

static BOOL get(struct Work *w, APTR to, ULONG n, struct IconBase *b)
{
    UBYTE *t = to;
    while (n) {
        LONG k = w->len - w->pos;
        if (k <= 0) {
            w->pos = w->len = 0;
            if (n >= BUFSIZE) {                                         /* straight to where it belongs */
                k = Read(w->f, t, n);
                if (k <= 0) break;
                t += k; n -= k; continue;
            }
            w->len = Read(w->f, w->buf, BUFSIZE);
            if (w->len <= 0) { w->len = 0; break; }
            continue;
        }
        if ((ULONG)k > n) k = n;
        CopyMem(w->buf + w->pos, t, k); w->pos += k; t += k; n -= k;
    }
    return n == 0;
}

static BOOL flush(struct Work *w, struct IconBase *b)
{
    LONG n = w->pos; w->pos = 0;
    return !n || Write(w->f, w->buf, n) == n;
}
static BOOL put(struct Work *w, const void *from, ULONG n, struct IconBase *b)
{
    if (n > (ULONG)(BUFSIZE - w->pos)) {
        if (!flush(w, b)) return FALSE;
        if (n >= BUFSIZE) return Write(w->f, (APTR)from, n) == (LONG)n;
    }
    CopyMem((APTR)from, w->buf + w->pos, n); w->pos += n;
    return TRUE;
}

/* gcc turns any 32 bit product into a call that is not there */
static inline ULONG mulu(UWORD x, UWORD y) { ULONG r = x; __asm("mulu.w %1,%0" : "+d"(r) : "d"(y) : "cc"); return r; }

/* bytes of an image's data, 0 if that cannot be */
static ULONG imagesize(const struct Image *i)
{
    UWORD row = (((ULONG)(UWORD)i->Width + 15) >> 4) * 2, h = i->Height, d = i->Depth; ULONG plane = mulu(row, h);
    if (d > 255 || plane > 0xFFFFFF) return 0;
    return (mulu(plane >> 16, d) << 16) + mulu(plane, d);
}

/* memory for a part of the file. None for 0 bytes, as in 3.1: such an icon counts as damaged */
static APTR part(struct Work *w, struct FreeList *f, ULONG size, ULONG type, struct IconBase *b)
{
    APTR p = i_FreeAlloc(f, size, MEMF_PUBLIC | type, b);
    if (!p) w->err = ERROR_NO_FREE_STORE;
    return p;
}

/* the Workbench's own pictures need no chip RAM on a graphics card's screen: okicon.library does the same with the coloured ones */
static BOOL workbench(struct IconBase *b)
{
    const char *n = FindTask(NULL)->tc_Node.ln_Name, *m = "Workbench";
    while (n && *n == *m) { if (!*n) return TRUE; n++; m++; }
    return FALSE;
}
static ULONG picmem(struct IconBase *b)
{
    struct Library *IntuitionBase; struct Screen *s; ULONG m = MEMF_CHIP;
    if (workbench(b) && (IntuitionBase = OpenLibrary("intuition.library", 37))) {
        if ((s = LockPubScreen("Workbench"))) { if (!(TypeOfMem(s->RastPort.BitMap->Planes[0]) & MEMF_CHIP)) m = MEMF_ANY; UnlockPubScreen(NULL, s); }
        CloseLibrary(IntuitionBase);
    }
    return m;
}

static struct Image *getimage(struct Work *w, struct FreeList *f, struct IconBase *b)
{
    struct Image *i = part(w, f, sizeof(*i), 0, b); struct Tag *t; ULONG n;
    if (!i || !get(w, i, sizeof(*i), b)) return NULL;
    i->NextImage = NULL;
    /* the data is there whatever the address in the file says, 0 too (the TF4060's disk icon) */
    n = imagesize(i);
    if (!(t = part(w, f, n ? n + sizeof(*t) : 0, picmem(b), b))) return NULL;
    t->magic = 0; i->ImageData = (UWORD *)(t + 1);
    return get(w, i->ImageData, n, b) ? i : NULL;
}

static STRPTR getstring(struct Work *w, struct FreeList *f, struct IconBase *b)
{
    ULONG n; STRPTR s;
    if (!get(w, &n, 4, b) || !(s = part(w, f, n && n < 0xFFFFFF ? n + 1 : 0, 0, b)) || !get(w, s, n, b)) return NULL;
    s[n] = 0;                                                           /* in case the file has none */
    return s;
}

/* ------------------------------------------------------------------ more than the classic icon */

static struct Library *colour(struct IconBase *b)
{
    if (!b->colour && !b->none && !(b->colour = OpenLibrary("okicon.library", 1))) b->none = 1;
    return b->colour;
}
/* in assembler: gcc 6.5.0b makes jsr (30,a6) out of a call through a pointer to base - 30 */
static LONG okc_load(struct DiskObject *d, struct FreeList *f, struct Extra *e, struct IconBase *b)
{
    register struct DiskObject *a0 __asm("a0") = d; register struct FreeList *a1 __asm("a1") = f; register struct Extra *a2 __asm("a2") = e;
    register struct IconBase *a3 __asm("a3") = b; register struct Library *a6 __asm("a6") = b->colour; register LONG d0 __asm("d0");
    __asm volatile("jsr a6@(-30:W)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a3), "r"(a6) : "d1", "cc", "memory");
    return d0;
}
static UBYTE *okc_save(const struct DiskObject *d, struct Extra *e, ULONG *len, struct IconBase *b)
{
    register const struct DiskObject *a0 __asm("a0") = d; register struct Extra *a1 __asm("a1") = e; register ULONG *a2 __asm("a2") = len;
    register struct Library *a6 __asm("a6") = b->colour; register UBYTE *d0 __asm("d0");
    __asm volatile("jsr a6@(-36:W)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory");
    return d0;
}

static struct Extra *extra(const struct DiskObject *d)
{
    const struct Image *i = d->do_Gadget.GadgetRender; const struct Tag *t;
    if (!i || !i->ImageData || (ULONG)i->ImageData & 1) return NULL;
    t = (const struct Tag *)i->ImageData - 1;
    return t->magic == EXTRAMAGIC && t->self == i->ImageData ? t->extra : NULL;
}

static struct Extra *newextra(struct Work *w, struct FreeList *f, ULONG len, struct IconBase *b)
{
    struct Extra *e = i_FreeAlloc(f, sizeof(*e), MEMF_PUBLIC | MEMF_CLEAR, b);
    if (!e || (len && !(e->data = i_FreeAlloc(f, len, MEMF_PUBLIC, b)))) return NULL;
    e->len = len; e->name = w->name;
    return e;
}

/* behind a classic icon. Whatever goes wrong here, that one is good */
static void behind(struct Work *w, struct DiskObject *d, struct FreeList *f, BOOL show, struct IconBase *b)
{
    ULONG h[3]; struct Extra *e; struct Gadget *g = &d->do_Gadget; struct Image *i = g->GadgetRender; struct Tag *t; STRPTR *s;
    if (!i || !i->ImageData) return;
    if (get(w, h, 12, b) && h[0] == 0x464F524D && h[2] == 0x49434F4E && h[1] > 4 && h[1] < 0x100000) {          /* FORM ICON */
        if (!(e = newextra(w, f, h[1] + 8, b))) return;
        CopyMem(h, e->data, 12);
        if (!get(w, e->data + 12, h[1] - 4, b)) return;
    } else {
        if (!show || !(s = d->do_ToolTypes)) return;
        for (; *s && *(ULONG *)*s != 0x494D313D; s++) ;                 /* IM1= ; strings from load are at even addresses */
        if (!*s || !(e = newextra(w, f, 0, b))) return;
    }
    e->img[0] = i; e->img[1] = g->SelectRender; e->w = g->Width; e->h = g->Height; e->flags = g->Flags;
    t = (struct Tag *)i->ImageData - 1; t->magic = EXTRAMAGIC; t->self = i->ImageData; t->extra = e;
    if (show && colour(b)) okc_load(d, f, e, b);
    e->name = NULL;
}

/* a PNG file is an icon only with okicon.library */
static BOOL png(struct Work *w, struct DiskObject *d, struct FreeList *f, struct IconBase *b)
{
    LONG n; struct Extra *e; BOOL ok; UBYTE *p = (UBYTE *)d; UWORD i;
    if (!colour(b)) return FALSE;
    Seek(w->f, 0, OFFSET_END); n = Seek(w->f, 0, OFFSET_BEGINNING);
    w->pos = w->len = 0;
    if (n <= 0 || n > 0x100000) return FALSE;
    if (!(e = newextra(w, f, n, b))) { w->err = ERROR_NO_FREE_STORE; return FALSE; }
    for (i = 0; i < sizeof(*d); i++) p[i] = 0;
    ok = get(w, e->data, n, b) && okc_load(d, f, e, b);
    e->name = NULL;
    return ok;
}

/* the open file into d; what it takes goes on the list. show: the icon is for Workbench, in colour if there is any */
static BOOL load(struct Work *w, struct DiskObject *d, struct FreeList *f, BOOL show, struct IconBase *b)
{
    ULONG n;
    if (!get(w, d, sizeof(*d), b)) return FALSE;
    if (*(ULONG *)d == 0x89504E47) return png(w, d, f, b);
    if ( d->do_Magic != WB_DISKMAGIC || d->do_Version != WB_DISKVERSION) return FALSE;
    d->do_Gadget.NextGadget = NULL;
    if (!(d->do_Gadget.Flags & GFLG_GADGIMAGE)) { w->err = ERROR_OBJECT_WRONG_TYPE; return FALSE; }
    if (d->do_DrawerData && (!(d->do_DrawerData = part(w, f, DRAWERSIZE, MEMF_CLEAR, b)) ||
        !get(w, d->do_DrawerData, OLDDRAWERDATAFILESIZE, b))) return FALSE;
    if (d->do_DrawerData) newlist((struct List *)((UBYTE *)d->do_DrawerData + DRAWERLIST));
    if (d->do_Gadget.GadgetRender && !(d->do_Gadget.GadgetRender = getimage(w, f, b))) return FALSE;
    if (d->do_Gadget.SelectRender && !(d->do_Gadget.SelectRender = getimage(w, f, b))) return FALSE;
    if (d->do_DefaultTool && !(d->do_DefaultTool = getstring(w, f, b))) return FALSE;
    if (d->do_ToolTypes) {
        STRPTR *t;
        if (!get(w, &n, 4, b)) return FALSE;
        n = n > 0xFFFFFF ? 0 : n ? (n + 3) >> 2 : 1;                    /* entries, the last one stays NULL */
        if (!(d->do_ToolTypes = t = part(w, f, n << 2, MEMF_CLEAR, b))) return FALSE;
        while (--n) if (!(*t++ = getstring(w, f, b))) return FALSE;
    }
    if (d->do_ToolWindow && !(d->do_ToolWindow = getstring(w, f, b))) return FALSE;
    if (d->do_DrawerData && ((ULONG)d->do_Gadget.UserData & WB_DISKREVISIONMASK) == WB_DISKREVISION) {     /* 3.1 takes the icon without these last 6 bytes too */
        ULONG err = w->err;
        if (!get(w, &d->do_DrawerData->dd_Flags, DRAWERDATAFILESIZE - OLDDRAWERDATAFILESIZE, b)) { d->do_DrawerData->dd_Flags = 0; d->do_DrawerData->dd_ViewModes = 0; w->err = err; }
    }
    behind(w, d, f, show, b);
    return TRUE;
}

/* the Workbench's information window and its default icons come through the public calls */
static struct DiskObject *getobject(const char *pre, const char *name, struct IconBase *b)
{
    struct Work *w = work(pre, name, ".info", b); struct DiskObject *d = NULL;
    if (!w) return NULL;
    if (!(w->f = Open(w->name, MODE_OLDFILE))) w->err = IoErr();
    else {
        if (!(d = newobject(b))) w->err = ERROR_NO_FREE_STORE;
        else if (!load(w, d, (struct FreeList *)(d + 1), workbench(b), b)) { i_FreeDiskObject(d, b); d = NULL; }
        Close(w->f);
    }
    done(w, b);
    return d;
}

struct DiskObject *i_GetDiskObject(register const char *name REG(a0), register struct IconBase *b REG(a6))
{
    return name ? getobject("", name, b) : newobject(b);
}

/* 1.x's: the object and the list are the caller's */
LONG i_GetIcon(register const char *name REG(a0), register struct DiskObject *d REG(a1), register struct FreeList *f REG(a2), register struct IconBase *b REG(a6))
{
    struct Work *w = work("", name, ".info", b); LONG ok = 0;
    if (!w) return 0;
    if (!(w->f = Open(w->name, MODE_OLDFILE))) w->err = IoErr();
    else { ok = load(w, d, f, TRUE, b) ? 1 : 0; Close(w->f); }
    done(w, b);
    return ok;
}

static BOOL putimage(struct Work *w, const struct Image *i, struct IconBase *b)
{
    return !i || (put(w, i, sizeof(*i), b) && (!i->ImageData || put(w, i->ImageData, imagesize(i), b)));
}
static BOOL putstring(struct Work *w, const char *s, struct IconBase *b)
{
    ULONG n;
    if (!s) return TRUE;
    n = length(s) + 1;
    return put(w, &n, 4, b) && put(w, s, n, b);
}

static LONG putobject(const char *pre, const char *name, const struct DiskObject *d, struct IconBase *b)
{
    struct Work *w; LONG ok = 0; const struct DrawerData *dd; struct Extra *e; struct DiskObject classic; UBYTE *file = NULL; ULONG len; STRPTR *hidden = NULL;
    if (!d || !name) { SetIoErr(ERROR_OBJECT_WRONG_TYPE); return 0; }
    if ((e = extra(d))) {
        if (!e->img[0]) { if (!(file = okc_save(d, e, &len, b))) { SetIoErr(ERROR_NO_FREE_STORE); return 0; } }
        else if (e->img[0] != d->do_Gadget.GadgetRender) {              /* Workbench has the coloured one: the file gets what it had */
            struct Gadget *g = &classic.do_Gadget;
            CopyMem((APTR)d, &classic, sizeof(classic)); d = &classic;
            g->GadgetRender = e->img[0]; g->SelectRender = e->img[1]; g->Width = e->w; g->Height = e->h; g->Flags = e->flags;
            if ((hidden = e->hidden) && !classic.do_ToolTypes) { classic.do_ToolTypes = hidden; hidden = NULL; }
        }
    }
    if (!(w = work(pre, name, ".info", b))) goto out;
    if (!(w->f = Open(w->name, MODE_NEWFILE))) w->err = IoErr();
    else {
        dd = d->do_DrawerData;
        if (file) ok = put(w, file, len, b) && flush(w, b);
        else ok = put(w, d, sizeof(*d), b) && (!dd || put(w, dd, OLDDRAWERDATAFILESIZE, b)) &&
            putimage(w, d->do_Gadget.GadgetRender, b) && putimage(w, d->do_Gadget.SelectRender, b) && putstring(w, d->do_DefaultTool, b);
        if (!file && ok && d->do_ToolTypes) {
            STRPTR *t; ULONG n = 4;
            for (t = d->do_ToolTypes; *t; t++) n += 4;
            if ((t = hidden)) while (*t++) n += 4;
            ok = put(w, &n, 4, b);
            for (t = d->do_ToolTypes; ok && *t; t++) ok = putstring(w, *t, b);
            if ((t = hidden)) for (; ok && *t; t++) ok = putstring(w, *t, b);
        }
        if (!file) ok = ok && putstring(w, d->do_ToolWindow, b) && (!dd || put(w, &dd->dd_Flags, DRAWERDATAFILESIZE - OLDDRAWERDATAFILESIZE, b)) &&
            (!e || !e->data || put(w, e->data, e->len, b)) && flush(w, b);
        if (!ok) w->err = IoErr();
        if (!Close(w->f) && ok) { w->err = IoErr(); ok = 0; }
        if (ok) SetProtection(w->name, FIBF_EXECUTE);
        else DeleteFile(w->name);                                       /* half an icon is of no use */
        ok = ok ? 1 : 0;
    }
    done(w, b);
out: if (file) FreeMem(file, len);
    return ok;
}

/* an open drawer window shows it at once. As 3.1: after a save that worked, and after every delete (tests/iconwb.c) */
static void tell(const char *name, ULONG action, struct IconBase *b)
{
    LONG err = IoErr(); struct Library *WorkbenchBase; struct Work *w; BPTR l;
    if ((w = work("", name, "", b))) {
        *PathPart(w->name) = 0;
        if ((l = Lock(w->name, ACCESS_READ))) {
            if ((WorkbenchBase = OpenLibrary("workbench.library", 37))) { UpdateWorkbench(FilePart((STRPTR)name), l, action); CloseLibrary(WorkbenchBase); }
            UnLock(l);
        }
        FreeMem(w, w->size);
    }
    SetIoErr(err);
}
LONG i_PutDiskObject(register const char *name REG(a0), register const struct DiskObject *d REG(a1), register struct IconBase *b REG(a6))
{
    LONG ok = putobject("", name, d, b);
    if (ok) tell(name, UPDATEWB_ObjectAdded, b);
    return ok;
}
LONG i_PutIcon(register const char *name REG(a0), register const struct DiskObject *d REG(a1), register struct IconBase *b REG(a6))
{
    return putobject("", name, d, b);
}

LONG i_DeleteDiskObject(register const char *name REG(a0), register struct IconBase *b REG(a6))
{
    struct Work *w = work("", name, ".info", b); LONG ok;
    if (!w) return 0;
    if (!(ok = DeleteFile(w->name))) w->err = IoErr();
    done(w, b); tell(name, UPDATEWB_ObjectRemoved, b);
    return ok;
}

/* ------------------------------------------------------------------ default icons */

/* Our own drawings. Lines of pen, left, top, right, bottom; 9 ends a picture. Pens: 0 grey, 1 black, 2 white, 3 blue */
#define END 9
static const UBYTE p_disk[] = {                 /* 35 x 17: a 3.5 inch disk */
    1,3,0,31,16,  3,4,1,30,15,  2,4,1,30,1,  2,4,1,4,15,
    0,11,1,24,5,  1,20,2,22,4,  2,8,8,26,15,  1,10,10,24,10,  1,10,12,24,12,  1,10,14,19,14, END };
static const UBYTE p_drawer[] = {               /* 57 x 13: a drawer, shut */
    1,0,0,56,12,  2,0,0,55,11,  0,1,1,55,11,  1,4,2,52,10,  0,5,3,52,10,  2,5,10,52,10,  2,52,3,52,10,
    1,22,5,35,7,  2,22,5,34,6,  3,23,6,34,6, END };
static const UBYTE p_draweropen[] = {           /* pulled out, with paper in it */
    1,0,0,56,12,  2,0,0,55,11,  0,1,1,55,11,  1,4,1,52,5,  2,9,2,30,5,  2,33,3,47,5,  1,12,3,27,3,  1,36,4,44,4,
    2,2,6,54,11,  3,3,7,54,11,  1,54,7,54,11,  1,22,8,35,10,  2,22,8,34,9,  0,23,9,34,9, END };
static const UBYTE p_tool[] = {                 /* 54 x 22: a hammer */
    1,8,4,27,12,  0,9,5,26,11,  2,9,5,26,5,  2,9,5,9,11,  1,4,6,8,10,  0,5,7,8,9,
    1,27,6,49,10,  3,28,7,48,9,  2,28,7,48,7,  1,14,15,49,15,  1,10,17,49,17,  1,14,19,49,19, END };
static const UBYTE p_project[] = {              /* 54 x 22: a sheet of paper */
    1,11,0,42,21,  2,12,1,41,20,  0,35,0,42,3,  1,35,0,35,4,  1,35,4,42,4,  1,36,1,36,1,  1,37,2,38,2,  1,39,3,40,3,
    3,16,4,31,4,  1,16,7,37,7,  1,16,9,35,9,  1,16,11,37,11,  1,16,13,30,13,  1,16,16,37,16,  1,16,18,33,18, END };
static const UBYTE p_trash[] = {                /* 51 x 30: a bin */
    1,20,0,30,1,  0,22,1,28,1,  1,9,2,41,4,  2,10,3,40,3,  1,12,5,38,28,  0,13,6,37,27,  2,13,6,14,27,
    1,18,8,18,25,  2,19,8,19,25,  1,25,8,25,25,  2,26,8,26,25,  1,32,8,32,25,  2,33,8,33,25,  1,14,29,36,29, END };
static const UBYTE p_trashopen[] = {            /* the lid beside it */
    1,12,5,38,28,  3,13,5,37,8,  0,13,9,37,27,  2,13,9,14,27,  2,17,2,24,7,  1,19,4,22,4,  2,27,3,33,7,
    1,18,11,18,25,  2,19,11,19,25,  1,25,11,25,25,  2,26,11,26,25,  1,32,11,32,25,  2,33,11,33,25,  1,14,29,36,29,
    1,42,8,46,28,  2,43,9,44,27,  1,47,16,48,20, END };
static const UBYTE p_kick[] = {                 /* 35 x 17: a chip */
    1,6,0,28,16,  3,7,1,27,15,  2,7,1,27,1,  1,16,1,18,2,
    1,2,2,5,3,  1,2,6,5,7,  1,2,10,5,11,  1,2,14,5,15,  1,29,2,32,3,  1,29,6,32,7,  1,29,10,32,11,  1,29,14,32,15,
    2,11,5,12,12,  2,20,5,21,6,  2,18,6,19,7,  2,15,7,17,9,  2,18,9,19,10,  2,20,10,21,12, END };

static const UBYTE p_ram[] = {                  /* 35 x 17: a memory chip with its pins, RAM on it. For the Ram Disk */
     2,4,1,5,2,  1,6,1,6,2,  2,4,14,5,15,  1,6,14,6,15,  2,9,1,10,2,  1,11,1,11,2,  2,9,14,10,15,  1,11,14,11,15,  2,14,1,15,2,  1,16,1,16,2,  2,14,14,15,15,  1,16,14,16,15,  2,19,1,20,2,  1,21,1,21,2,  2,19,14,20,15,  1,21,14,21,15,  2,24,1,25,2,  1,26,1,26,2,  2,24,14,25,15,  1,26,14,26,15,  2,29,1,30,2,  1,31,1,31,2,  2,29,14,30,15,  1,31,14,31,15,
    1,1,3,33,13,  3,2,4,32,4,  0,1,7,2,9,
    2,8,5,9,11,  2,10,5,12,5,  2,10,8,12,8,  2,12,6,13,7,  2,12,9,13,11,  2,17,5,20,5,  2,16,6,17,11,  2,20,6,21,11,  2,18,8,19,8,
    2,24,5,25,11,  2,29,5,30,11,  2,26,6,28,6,  2,27,7,27,8, END };

#define RAMDISK 0x52414D44                      /* only for our Workbench; other icon libraries answer NULL */
static const struct Def { char name[9]; UBYTE w, h, flags, act, drawer; const UBYTE *pic, *sel; } defs[] = {
    { "disk", 35, 18, 4, 3, 1, p_disk, NULL },
    { "drawer", 57, 14, 6, 3, 1, p_drawer, p_draweropen },
    { "tool", 54, 23, 4, 1, 0, p_tool, NULL },
    { "project", 54, 23, 5, 1, 0, p_project, NULL },
    { "trashcan", 51, 31, 6, 3, 1, p_trash, p_trashopen },
    { "" },
    { "kick", 35, 18, 4, 3, 0, p_kick, NULL },
    { "ram", 35, 18, 4, 3, 1, p_ram, NULL },
};
static const struct Def *def(LONG type) { return type == RAMDISK ? &defs[7] : type >= WBDISK && type <= WBKICK ? &defs[type - 1] : NULL; }

static struct Image *draw(const struct Def *t, const UBYTE *p, struct FreeList *f, struct IconBase *b)
{
    struct Image *i = i_FreeAlloc(f, sizeof(*i), MEMF_PUBLIC | MEMF_CLEAR, b); UWORD row = ((t->w + 15) >> 4) * 2, plane = row * (UWORD)(t->h - 1); UBYTE *data;
    if (!i || !(data = i_FreeAlloc(f, plane * 2UL, picmem(b) | MEMF_PUBLIC | MEMF_CLEAR, b))) return NULL;
    i->Width = t->w; i->Height = t->h - 1; i->Depth = 2; i->PlanePick = 3; i->ImageData = (UWORD *)data;
    for (; *p != END; p += 5) {
        UWORD x0 = p[1] >> 3, x1 = p[3] >> 3, y, x, k; UBYTE *l = data + row * (UWORD)p[2];
        for (y = p[2]; y <= p[4]; y++, l += row) for (x = x0; x <= x1; x++) {
            UBYTE m = 0xFF;
            if (x == x0) m &= 0xFF >> (p[1] & 7);
            if (x == x1) m &= 0xFF << (7 - (p[3] & 7));
            for (k = 0; k < 2; k++) { UBYTE *q = l + x + (k ? plane : 0); if (p[0] & (1 << k)) *q |= m; else *q &= ~m; }
        }
    }
    return i;
}

static struct DiskObject *builtin(LONG type, struct IconBase *b)
{
    const struct Def *t = def(type); struct DiskObject *d = newobject(b); struct FreeList *f = (struct FreeList *)(d + 1); struct Gadget *g = &d->do_Gadget;
    if (!d) return NULL;
    if (type == RAMDISK) type = WBDISK;
    d->do_Magic = WB_DISKMAGIC; d->do_Version = WB_DISKVERSION; d->do_Type = type;
    d->do_CurrentX = d->do_CurrentY = NO_ICON_POSITION;
    g->Width = t->w; g->Height = t->h; g->Flags = t->flags; g->Activation = t->act; g->GadgetType = GTYP_BOOLGADGET;
    if (!(g->GadgetRender = draw(t, t->pic, f, b)) || (t->sel && !(g->SelectRender = draw(t, t->sel, f, b)))) goto no;
    if (type == WBDISK) d->do_DefaultTool = "SYS:System/DiskCopy";
    if (t->drawer) {
        struct DrawerData *dd = i_FreeAlloc(f, DRAWERSIZE, MEMF_PUBLIC | MEMF_CLEAR, b); struct NewWindow *n = &dd->dd_NewWindow;
        if (!dd) goto no;
        d->do_DrawerData = dd;
        n->LeftEdge = n->TopEdge = 50; n->Width = 400; n->Height = 100; n->DetailPen = n->BlockPen = 255; n->Flags = 0x240027F;
        n->MinWidth = 90; n->MinHeight = 40; n->MaxWidth = n->MaxHeight = 0xFFFF; n->Type = WBENCHSCREEN;
    }
    return d;
no: i_FreeDiskObject(d, b); return NULL;
}

struct DiskObject *i_GetDefDiskObject(register LONG type REG(d0), register struct IconBase *b REG(a6))
{
    const struct Def *t = def(type); struct DiskObject *d;
    if (!t) return NULL;
    if (t->w) {
        struct Process *me = (struct Process *)FindTask(NULL); BOOL dos = me->pr_Task.tc_Node.ln_Type == NT_PROCESS; APTR old = NULL;
        if (dos) { old = me->pr_WindowPtr; me->pr_WindowPtr = (APTR)-1; }      /* no "insert volume ENV" with a disk of 1.x */
        d = getobject("ENV:sys/def_", t->name, b); if (!d && type == RAMDISK) d = getobject("ENV:sys/def_", "disk", b); if (dos) me->pr_WindowPtr = old;
        if (d) { d->do_CurrentX = d->do_CurrentY = NO_ICON_POSITION; return d; }
        if (!(d = builtin(type, b))) { SetIoErr(ERROR_NO_FREE_STORE); return NULL; }
    } else d = NULL;
    SetIoErr(ERROR_OBJECT_NOT_FOUND);
    return d;
}

LONG i_PutDefDiskObject(register const struct DiskObject *d REG(a0), register struct IconBase *b REG(a6))
{
    const struct Def *t = d ? def(d->do_Type) : NULL;
    if (!t) return 0;
    if (!t->w) { SetIoErr(ERROR_BAD_STREAM_NAME); return 0; }
    return putobject("ENV:sys/def_", t->name, d, b) && putobject("ENVARC:sys/def_", t->name, d, b);
}

struct DiskObject *i_GetDiskObjectNew(register const char *name REG(a0), register struct IconBase *b REG(a6))
{
    struct DiskObject *d = i_GetDiskObject(name, b); struct FileInfoBlock *fib; BPTR l, up; LONG type = 0;
    if (d || !name || !(l = Lock((STRPTR)name, SHARED_LOCK))) return d;
    if ((fib = AllocMem(sizeof(*fib), MEMF_PUBLIC))) {
        if (Examine(l, fib)) {
            if (fib->fib_DirEntryType < 0) type = fib->fib_Protection & FIBF_EXECUTE ? WBPROJECT : WBTOOL;
            else if ((up = ParentDir(l))) { UnLock(up); type = WBDRAWER; }
            else type = WBDISK;                                         /* RAM: calls its root a drawer */
        }
        FreeMem(fib, sizeof(*fib));
    }
    UnLock(l);
    return i_GetDefDiskObject(type, b);
}

/* ------------------------------------------------------------------ text */

/* "NAME=value" gives the value, "NAME" its end. An empty name finds only an empty entry */
STRPTR i_FindToolType(register const STRPTR *t REG(a0), register const char *name REG(a1))
{
    const UBYTE *e, *n;
    if (!t || !name) return NULL;
    for (; *t; t++) {
        for (e = (const UBYTE *)*t, n = (const UBYTE *)name; *n && fold(*e) == fold(*n); e++, n++) ;
        if (*n) continue;
        if (!*e) return (STRPTR)e;
        if (*e == '=' && *name) return (STRPTR)e + 1;
    }
    return NULL;
}

/* is value one of the parts of "a|b|c"? */
LONG i_MatchToolValue(register const char *s REG(a0), register const char *value REG(a1))
{
    const char *v;
    if (!s || !value) return 0;
    for (;;) {
        for (v = value; *v && *v != '|' && fold(*s) == fold(*v); s++, v++) ;
        if (!*v && (!*s || (*s == '|' && *value))) return 1;
        while (*s && *s != '|') s++;
        if (!*s++) return 0;
    }
}

static const char *cut(const char *s, const char *word)                 /* behind word and one _ or space, else NULL */
{
    while (*word) if (fold(*s++) != *word++) return NULL;
    return *s == '_' || *s == ' ' ? s + 1 : NULL;
}

/* foo, Copy_of_foo, Copy_2_of_foo, ...; new has room for 31 bytes */
STRPTR i_BumpRevision(register char *new REG(a0), register const char *old REG(a1))
{
    char t[24], *p = t; const char *rest = old, *s, *o; ULONG n = 0; WORD i, k;
    if ((s = cut(old, "copy"))) {
        if ((o = cut(s, "of"))) { rest = o; n = 2; }
        else if (*s >= '0' && *s <= '9') {
            for (; *s >= '0' && *s <= '9'; s++) n = (n << 3) + n + n + (*s - '0');
            if ((*s == '_' || *s == ' ') && (o = cut(s + 1, "of"))) { rest = o; n++; } else n = 0;
        }
    }
    p = append(p, "Copy_");
    if (rest != old) {                                                  /* the number, without a division */
        static const ULONG ten[] = { 1000000000, 100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10, 1 };
        BOOL any = FALSE;
        if ((LONG)n < 0) { *p++ = '-'; n = -n; }
        for (i = 0; i < 10; i++) { char c = '0'; while (n >= ten[i]) { n -= ten[i]; c++; } if (c != '0' || any || i == 9) { *p++ = c; any = TRUE; } }
        *p++ = '_';
    }
    append(p, "of_");
    for (i = 0; t[i]; i++) ;
    if (i > 30) i = 30;
    k = 0; while (i + k < 30 && rest[k]) k++;
    if (new + i <= rest) { WORD j; for (j = 0; j < k; j++) new[i + j] = rest[j]; }      /* new may be old */
    else { WORD j; for (j = k; j-- > 0; ) new[i + j] = rest[j]; }
    new[i + k] = 0; new[30] = 0;
    while (i--) new[i] = t[i];
    return new;
}
