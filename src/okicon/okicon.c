/* SPDX-License-Identifier: MPL-2.0 */
/* okicon.library: turns the colour pictures of an icon into images for the Workbench screen, and writes PNG icons back. Called by icon.library only. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <exec/semaphores.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <workbench/workbench.h>
#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include "decode.h"
#include "../icon/extra.h"

#define CACHE 1024                              /* colours whose pen is known */
struct State {
    struct ExecBase *sys; struct DosLibrary *dos; struct GfxBase *gfx; struct IntuitionBase *intui;
    struct SignalSemaphore lock;
    struct ColorMap *cm; ULONG seed;            /* the screen the pens are for */
    ULONG mem;                                  /* for the planes of the pictures */
    UWORD depth, known, mine, colours, full;
    ULONG key[CACHE]; UBYTE pen[CACHE], seen[32], have[1024];     /* have: r g b pen */
    UWORD direct[4096];                         /* for pictures without a palette: pen + 1 for 4 bits of each part, 0 unknown */
    ULONG back;                                 /* pen 0's colour */
    UWORD many[2], far;                 /* pens for true colour and for pictures with a palette; how far off a colour may be when they are used up */
};
struct Base { struct Library lib; BPTR seg; struct ExecBase *sys; struct DosLibrary *dos; struct State *st; };  /* entry.S */
#define SysBase (*(struct ExecBase **)4)
#define DOSBase (s->dos)
#define GfxBase (s->gfx)
#define IntuitionBase (s->intui)
#define REG(r) __asm(#r)

struct Library *o_init(register struct Base *b REG(d0), register BPTR seg REG(a0))
{
    struct State *s = AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR);
    b->seg = seg; b->lib.lib_Revision = 0;
    if (s) {
        b->st = s; InitSemaphore(&s->lock); ((struct Library *)b)->lib_Revision = 1;
        if ((s->dos = (APTR)OpenLibrary("dos.library", 37)) && (s->gfx = (APTR)OpenLibrary("graphics.library", 39)) &&
            (s->intui = (APTR)OpenLibrary("intuition.library", 39))) return &b->lib;
        if (s->gfx) CloseLibrary((struct Library *)s->gfx);
        if (s->dos) CloseLibrary((struct Library *)s->dos);
        FreeMem(s, sizeof(*s));
    }
    { ULONG n = b->lib.lib_NegSize; FreeMem((UBYTE *)b - n, n + b->lib.lib_PosSize); }
    return NULL;
}
struct Library *o_open(register struct Base *b REG(a6)) { b->lib.lib_OpenCnt++; return &b->lib; }
ULONG o_close(register struct Base *b REG(a6)) { b->lib.lib_OpenCnt--; return 0; }
ULONG o_expunge(register struct Base *b REG(a6)) { return 0; }         /* icon.library never closes it */

/* ------------------------------------------------------------------ memory */

struct Block { struct Block *next; ULONG size; };
void *d_alloc(void *ctx, ULONG size)
{
    struct Block **c = ctx, *n;
    if (size > 0x100000) return NULL;
    size += sizeof(*n);
    if (!(n = AllocMem(size, MEMF_PUBLIC))) return NULL;
    n->next = *c; n->size = size; *c = n;
    return n + 1;
}
static void freeall(struct Block *c) { while (c) { struct Block *n = c->next; FreeMem(c, c->size); c = n; } }

/* on the icon's list, by icon.library's FreeAlloc */
static APTR keep(struct FreeList *f, ULONG size, ULONG type, struct Library *icon)
{
    register struct FreeList *a0 __asm("a0") = f; register ULONG a1 __asm("a1") = size; register ULONG a2 __asm("a2") = type; register struct Library *a6 __asm("a6") = icon; register APTR d0 __asm("d0");
    __asm volatile("jsr a6@(-114:W)" : "=r"(d0), "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6) : "d1", "cc", "memory");
    return d0;
}

/* ------------------------------------------------------------------ pens */

static UBYTE match(struct State *s, UBYTE r, UBYTE g, UBYTE b, BOOL exact);
/* 16 or 32 colours: one set for all icons, or the first ones would take everything. The most needed first */
static const UBYTE spread[] = {
    0,0,0, 255,255,255, 59,103,162, 210,40,40, 245,210,70, 60,160,60, 123,123,123, 212,212,212, 150,95,50, 150,190,230, 40,50,100, 235,180,140,
    80,80,80, 240,130,30, 110,60,30, 20,90,40, 130,20,30, 150,220,120, 90,150,210, 150,90,170, 20,130,140, 250,240,180, 190,150,100, 60,60,150 };

/* a new screen's colour map may lie where the last one's was: then the pens are not ours any more, and have other colours */
static BOOL same(struct State *s)
{
    const UBYTE *c = s->have; ULONG l[3]; UWORD i;
    for (i = s->mine; i; i--, c += 4) { GetRGB32(s->cm, c[3], 1, l); if (l[0] >> 24 != c[0] || l[1] >> 24 != c[1] || l[2] >> 24 != c[2]) return FALSE; }
    return TRUE;
}
static BOOL screen(struct State *s, struct Screen *scr)
{
    struct ColorMap *cm = scr->ViewPort.ColorMap; ULONG d = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH), rgb[3]; UWORD i;
    BOOL deep = d > 8;
    if (d > 8) d = 8;
    if (s->cm != cm || s->depth != d || !same(s)) {
        s->cm = cm; s->depth = d; s->known = s->mine = s->full = 0; s->colours = 1 << d;
        /* on 256 colours other programs want some too; on a 15 to 32 bit screen hardly anybody does */
        s->many[0] = deep ? 176 : (s->colours >> 3) * (UWORD)3; s->many[1] = deep ? 216 : (s->colours >> 3) * (UWORD)5; s->far = deep ? 40 : 60;
        for (i = 0; i < 4096; i++) s->direct[i] = 0;
        for (i = 0; i < CACHE; i++) s->key[i] = 0;
        for (i = 0; i < 32; i++) s->seen[i] = 0;
        /* the last four are the inverse of the first four and have colours from Prefs: not for icons */
        if (d > 5) for (i = s->colours - 4; i < s->colours; i++) { GetRGB32(cm, i, 1, rgb); ObtainPen(cm, i, rgb[0], rgb[1], rgb[2], PENF_NO_SETCOLOR); }
        if (d < 4) for (i = 0; i < s->colours; i++) { GetRGB32(cm, i, 1, rgb); match(s, rgb[0] >> 24, rgb[1] >> 24, rgb[2] >> 24, TRUE); }
        if (d == 4 || d == 5) for (i = 0; i < sizeof(spread) && s->mine < (1 << d); i += 3) match(s, spread[i], spread[i + 1], spread[i + 2], TRUE);
    }
    GetRGB32(cm, 0, 1, rgb);
    s->back = rgb[0] >> 24 << 16 | rgb[1] >> 24 << 8 | rgb[2] >> 24;
    return TRUE;
}

/* the best of the pens taken so far; *off = how far it is: the parts' differences, green twice */
static UWORD nearest(const struct State *s, UWORD r, UWORD g, UWORD b, UWORD *off)
{
    const UBYTE *c = s->have; UWORD best = 0xFFFF, at = 0, n = s->mine, i; WORD x, d;
    for (i = 0; i < n; i++, c += 4) {
        x = c[1] - g; if (x < 0) x = -x; d = x + x; if ((UWORD)d >= best) continue;
        x = c[0] - r; if (x < 0) x = -x; d += x; if ((UWORD)d >= best) continue;
        x = c[2] - b; if (x < 0) x = -x; d += x;
        if ((UWORD)d < best) { best = d; at = c[3]; if (!d) break; }
    }
    *off = best;
    return at;
}

/* The system is asked (slow: it looks at every pen) only when none of ours is near enough. Pictures with a palette may be exact and use 5 of 8 pens, the
   others 3 of 8 (more on a deep screen); a colour far from all of them still gets one. They stay taken until the screen closes: nobody says when an icon goes away */
static UBYTE match(struct State *s, UBYTE r, UBYTE g, UBYTE b, BOOL exact)
{
    ULONG l[3], tags[3]; UWORD off, p = nearest(s, r, g, b, &off); LONG q; UWORD many = s->many[exact ? 1 : 0], near; BOOL room = s->colours <= 32 || s->mine < many;
    if (s->colours <= 32) exact = FALSE;                                /* the first icon would take them all */
    /* less exact as they run out: one picture with 200 colours would leave none for the next icon */
    near = !room ? s->far : s->colours <= 32 ? 40 : !exact ? 24 : s->mine < many >> 2 ? 6 : s->mine < many >> 1 ? 16 : s->mine < many - (many >> 2) ? 26 : 34;
    if (s->full >= 32 || off <= near) return p;
    l[0] = r; l[1] = g; l[2] = b;
    for (q = 0; q < 3; q++) { l[q] |= l[q] << 8; l[q] |= l[q] << 16; }
    tags[0] = OBP_Precision; tags[1] = s->far == 40 ? PRECISION_EXACT : !room ? PRECISION_ICON : exact ? PRECISION_EXACT : s->colours <= 32 ? PRECISION_ICON : PRECISION_IMAGE; tags[2] = TAG_DONE;
    if ((q = ObtainBestPenA(s->cm, l[0], l[1], l[2], (struct TagItem *)tags)) < 0) return p;
    if (s->seen[q >> 3 & 31] & 1 << (q & 7)) {                          /* one we had. After many of those nothing new is to be had */
        ReleasePen(s->cm, q);
        s->full++;
    } else {
        UBYTE *c = s->have + s->mine++ * 4;
        s->full = 0;
        s->seen[q >> 3 & 31] |= 1 << (q & 7);
        GetRGB32(s->cm, q, 1, l); c[0] = l[0] >> 24; c[1] = l[1] >> 24; c[2] = l[2] >> 24; c[3] = q;
    }
    return nearest(s, r, g, b, &off);
}

static UBYTE pen(struct State *s, ULONG rgb)
{
    ULONG key = rgb | 0x80000000; UWORD h = (rgb ^ rgb >> 7 ^ rgb >> 13) & (CACHE - 1); UBYTE p;
    for (; s->key[h]; h = (h + 1) & (CACHE - 1)) if (s->key[h] == key) return s->pen[h];
    p = match(s, rgb >> 16, rgb >> 8, rgb, TRUE);
    if (++s->known > CACHE * 3 / 4) { for (h = 0; h < CACHE; h++) s->key[h] = 0; s->known = 1; h = (rgb ^ rgb >> 7 ^ rgb >> 13) & (CACHE - 1); }
    s->key[h] = key; s->pen[h] = p;
    return p;
}

/* ------------------------------------------------------------------ pictures */

static const UBYTE bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };

/* A R G B over the background; dark: the selected state of an icon that has none */
static ULONG over(const UBYTE *c, ULONG back, BOOL dark)
{
    ULONG v = 0; UWORD a = c[0], i;
    for (i = 0; i < 3; i++) {
        UWORD x = c[1 + i], y = back >> 16 & 255; back <<= 8;
        if (dark) x = (UWORD)(x * (UWORD)180) >> 8;
        if (a != 255) x = (UWORD)((UWORD)(x * a) + (UWORD)(y * (UWORD)(255 - a)) + 127) / (UWORD)255;
        v = v << 8 | x;
    }
    return v;
}

/* the Workbench's own icons on a graphics card's screen need no chip RAM: the card's software reads the planes itself, and faster. Not for other programs, they may keep an icon
 * when the screen goes back to the chipset; the Workbench reads its icons again then */
static ULONG memory(struct Screen *scr)
{
    ULONG *n = (ULONG *)SysBase->ThisTask->tc_Node.ln_Name;
    return n && !((ULONG)n & 1) && n[0] == 0x576F726B && n[1] == 0x62656E63 && !(TypeOfMem(scr->RastPort.BitMap->Planes[0]) & MEMF_CHIP) ? MEMF_PUBLIC | MEMF_CLEAR : MEMF_PUBLIC | MEMF_CLEAR | MEMF_CHIP;
}
static struct Image *image(struct State *s, const struct Pic *p, BOOL dark, struct FreeList *f, struct Extra *e, struct Library *icon)
{
    struct Image *i = keep(f, sizeof(*i), MEMF_PUBLIC | MEMF_CLEAR, icon); struct Tag *t; UWORD row = ((p->w + 15) >> 4) * 2, x, y, k, d = s->depth; ULONG plane = (ULONG)row * p->h; UBYTE *out; const UBYTE *in = p->pix; UBYTE map[256], done[32];
    if (!i || !(t = keep(f, plane * d + sizeof(*t), s->mem, icon))) return NULL;
    out = (UBYTE *)(t + 1);
    t->magic = EXTRAMAGIC; t->self = (UWORD *)out; t->extra = e;
    i->Width = p->w; i->Height = p->h; i->Depth = d; i->PlanePick = (1 << d) - 1; i->ImageData = (UWORD *)out;
    for (k = 0; k < 32; k++) done[k] = 0;
    for (y = 0; y < p->h; y++, out += row) {
        UBYTE *o = out;
        for (x = 0; x < p->w; x += 8, o++) {
            ULONG v[2], q; UBYTE *b = (UBYTE *)v, *to = o;
            v[0] = v[1] = 0;
            for (k = 0; k < 8 && x + k < p->w; k++) {
                if (p->pal && d > 3) {
                    UWORD c = *in++;
                    if (!(done[c >> 3] & 1 << (c & 7))) {
                        const UBYTE *a = p->pal + c * 4;
                        done[c >> 3] |= 1 << (c & 7); map[c] = a[0] ? pen(s, over(a, s->back, dark)) : 0;
                    }
                    b[k] = map[c];
                } else {
                    const UBYTE *a = in; if (p->pal) { a = p->pal + *in * 4; in++; } else in += 4;
                    if (a[0] < 8) b[k] = 0;
                    else {                                              /* 16 steps for each part, dithered */
                        UBYTE c[4]; UWORD add = bayer[(y & 3) << 2 | ((x + k) & 3)], n, at;
                        if (a[0] != 255 || dark) { *(ULONG *)c = over(a, s->back, dark); a = c; }
#define STEP(v) ((UWORD)((v) - ((v) >> 4) + add) >> 4)
                        if (d > 3) at = STEP(a[1]) << 8 | STEP(a[2]) << 4 | STEP(a[3]);
                        else for (at = 0, n = 1; n < 4; n++) { WORD v = a[n] + add * 8 - 60; at = at << 4 | (v < 0 ? 0 : v > 255 ? 15 : v >> 4); }     /* few pens: coarser */
                        if (!(n = s->direct[at])) n = s->direct[at] = match(s, (at >> 8) * 17, (at >> 4 & 15) * 17, (at & 15) * 17, FALSE) + 1;
                        b[k] = n - 1;
                    }
                }
            }
            /* 8 pens to 8 planes: the bits of an 8 x 8 square turned over */
            q = (v[0] ^ v[0] >> 7) & 0x00AA00AA; v[0] ^= q ^ q << 7;
            q = (v[1] ^ v[1] >> 7) & 0x00AA00AA; v[1] ^= q ^ q << 7;
            q = (v[0] ^ v[0] >> 14) & 0x0000CCCC; v[0] ^= q ^ q << 14;
            q = (v[1] ^ v[1] >> 14) & 0x0000CCCC; v[1] ^= q ^ q << 14;
            q = (v[0] & 0xF0F0F0F0) | (v[1] >> 4 & 0x0F0F0F0F);
            v[1] = (v[0] << 4 & 0xF0F0F0F0) | (v[1] & 0x0F0F0F0F); v[0] = q;
            for (k = 0; k < d; k++, to += plane) *to = b[7 - k];
        }
    }
    return i;
}

/* ------------------------------------------------------------------ PNG icons: what a classic icon has in its fields is in the chunk icOn */

#define A_X 0x80001001
#define A_Y 0x80001002
#define A_DX 0x80001003
#define A_DY 0x80001004
#define A_DW 0x80001005
#define A_DH 0x80001006
#define A_DFLAGS 0x80001007
#define A_TOOLWINDOW 0x80001008
#define A_STACK 0x80001009
#define A_TOOL 0x8000100A
#define A_TYPE 0x8000100B
#define A_VIEW 0x8000100C
#define A_CX 0x8000100D
#define A_CY 0x8000100E
#define A_KIND 0x8000100F
#define TEXTS(a) ((a) == A_TOOLWINDOW || (a) == A_TOOL || (a) == A_TYPE)
static void put32(UBYTE *p, ULONG v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static ULONG length(const char *s) { const char *p = s; while (*p) p++; return p - s; }

/* the first chunk of that name in the first picture, NULL if none */
static UBYTE *chunk(UBYTE *x, ULONG len, ULONG name)
{
    ULONG o = 8, n;
    for (; o + 12 <= len; o += n + 12) { n = GET32(x + o); if (n > len - o - 12) break; if (GET32(x + o + 4) == name) return x + o; if (GET32(x + o + 4) == 0x49454E44) break; }
    return NULL;
}

/* the next attribute; NULL at the end */
static UBYTE *attribute(UBYTE *p, UBYTE *end, ULONG *a, ULONG *v)
{
    if (end - p < 5 || !(*a = GET32(p))) return NULL;
    p += 4;
    if (TEXTS(*a)) { *v = (ULONG)p; while (p < end && *p) p++; return p < end ? p + 1 : NULL; }
    if (end - p < 4) return NULL;
    *v = GET32(p);
    return p + 4;
}

static STRPTR string(const char *t, struct FreeList *f, struct Library *icon)
{
    STRPTR n = keep(f, length(t) + 1, MEMF_PUBLIC, icon), q = n;
    if (n) while ((*q++ = *t++)) ;
    return n;
}

/* a NewIcon's pictures out of the tool types: those lines, the warning NewIcons writes in front of them, and an empty line before that */
static BOOL picture(const char *t)
{
    const char *w = "*** DON'T EDIT";
    if (t[0] == 'I' && t[1] == 'M' && (t[2] == '1' || t[2] == '2') && t[3] == '=') return TRUE;
    while (*w && *t == *w) t++, w++;
    return !*w;
}
static void hide(struct DiskObject *d, struct FreeList *f, struct Extra *e, struct Library *icon)
{
    STRPTR *t = d->do_ToolTypes, *a, *h; ULONG n = 2, i;
    while (t[n - 2]) n++;
    if (!(a = keep(f, n * 8, MEMF_PUBLIC | MEMF_CLEAR, icon))) return;
    h = a + n; d->do_ToolTypes = a; e->hidden = h;
    for (i = 0; t[i]; i++) if (picture(t[i]) || (t[i + 1] && (t[i][0] == 0 || (t[i][0] == ' ' && !t[i][1])) && t[i + 1][0] == '*' && picture(t[i + 1]))) *h++ = t[i]; else *a++ = t[i];
    if (a == d->do_ToolTypes) d->do_ToolTypes = NULL;
}

/* what an icon without a type is for */
static UBYTE kind(struct State *s, const char *name)
{
    char *n; ULONG l = length(name); struct FileInfoBlock *fib; BPTR k; UBYTE t = WBTOOL; const char *m = "disk", *q;
    if (l < 5) return t;
    l -= 5;                                                             /* .info */
    if (l >= 4) { for (q = name + l - 4; *m && (*q | 32) == *m; q++, m++) ; if (!*m && (l == 4 || name[l - 5] == ':')) return WBDISK; }
    if (!(n = AllocMem(l + 1, MEMF_PUBLIC))) return t;
    CopyMem((APTR)name, n, l); n[l] = 0;
    if ((fib = AllocMem(sizeof(*fib), MEMF_PUBLIC))) {
        if ((k = Lock(n, SHARED_LOCK))) {
            if (Examine(k, fib)) t = fib->fib_DirEntryType > 0 ? WBDRAWER : fib->fib_Protection & FIBF_EXECUTE ? WBPROJECT : WBTOOL;
            UnLock(k);
        }
        FreeMem(fib, sizeof(*fib));
    }
    FreeMem(n, l + 1);
    return t;
}

static BOOL fields(struct State *s, struct DiskObject *d, struct FreeList *f, struct Extra *e, struct Library *icon)
{
    UBYTE *c = chunk(e->data, e->len, 0x69634F6E), *p, *end = NULL; ULONG a, v, n = 1, type = 0; struct Gadget *g = &d->do_Gadget; struct DrawerData *w = NULL; struct NewWindow *z; STRPTR *t = NULL;
    d->do_Magic = WB_DISKMAGIC; d->do_Version = WB_DISKVERSION; d->do_CurrentX = d->do_CurrentY = NO_ICON_POSITION; d->do_StackSize = 4096;
    if (c) {
        end = c + 8 + GET32(c);
        for (p = c + 8; (p = attribute(p, end, &a, &v)); ) { if (a == A_TYPE) n++; else if (a == A_KIND) type = v; }
    }
    if (type < WBDISK || type > WBAPPICON) type = kind(s, e->name);
    d->do_Type = type;
    if (type == WBDISK || type == WBDRAWER || type == WBGARBAGE) {      /* as icon.library makes them */
        if (!(w = keep(f, 472, MEMF_PUBLIC | MEMF_CLEAR, icon))) return FALSE;
        { struct List *l = (struct List *)((UBYTE *)w + 434); l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_TailPred = (struct Node *)&l->lh_Head; }
        z = &w->dd_NewWindow; z->LeftEdge = z->TopEdge = 50; z->Width = 400; z->Height = 100; z->DetailPen = z->BlockPen = 255; z->Flags = 0x240027F;
        z->MinWidth = 90; z->MinHeight = 40; z->MaxWidth = z->MaxHeight = 0xFFFF; z->Type = WBENCHSCREEN;
        d->do_DrawerData = w;
    }
    if (n > 1 && !(d->do_ToolTypes = t = keep(f, n * 4, MEMF_PUBLIC | MEMF_CLEAR, icon))) return FALSE;
    if (c) for (p = c + 8; (p = attribute(p, end, &a, &v)); ) switch (a) {
        case A_X: d->do_CurrentX = v; break;
        case A_Y: d->do_CurrentY = v; break;
        case A_STACK: d->do_StackSize = v; break;
        case A_TOOL: if (*(char *)v && !(d->do_DefaultTool = string((char *)v, f, icon))) return FALSE; break;
        case A_TOOLWINDOW: if (*(char *)v && !(d->do_ToolWindow = string((char *)v, f, icon))) return FALSE; break;
        case A_TYPE: if (!(*t++ = string((char *)v, f, icon))) return FALSE; break;
        default: if (w) switch (a) {
            case A_DX: w->dd_NewWindow.LeftEdge = v; break;
            case A_DY: w->dd_NewWindow.TopEdge = v; break;
            case A_DW: w->dd_NewWindow.Width = v; break;
            case A_DH: w->dd_NewWindow.Height = v; break;
            case A_DFLAGS: w->dd_Flags = v; break;
            case A_VIEW: w->dd_ViewModes = v; break;
            case A_CX: w->dd_CurrentX = v; break;
            case A_CY: w->dd_CurrentY = v; break;
        }
    }
    g->Activation = w ? 3 : 1; g->GadgetType = GTYP_BOOLGADGET; g->Flags = GFLG_GADGIMAGE; g->UserData = (APTR)WB_DISKREVISION;
    return TRUE;
}

static UBYTE *number(UBYTE *p, ULONG a, ULONG v) { put32(p, a); put32(p + 4, v); return p + 8; }
static UBYTE *text(UBYTE *p, ULONG a, const char *t) { put32(p, a); p += 4; while ((*p++ = *t++)) ; return p; }

/* the file with a new icOn: the pictures and everything not known here stay as they were */
UBYTE *o_Save(register const struct DiskObject *d REG(a0), register struct Extra *e REG(a1), register ULONG *len REG(a2), register struct Base *b REG(a6))
{
    UBYTE *x = e->data, *old = chunk(x, e->len, 0x69634F6E), *end = chunk(x, e->len, 0x49454E44), *out, *p, *q, *c; ULONG n = 12 + 15 * 8, a, v, cut; STRPTR *t; const struct DrawerData *w = d->do_DrawerData;
    if (!end) return NULL;
    if (d->do_DefaultTool) n += 5 + length(d->do_DefaultTool);
    if (d->do_ToolWindow) n += 5 + length(d->do_ToolWindow);
    if ((t = d->do_ToolTypes)) for (; *t; t++) n += 5 + length(*t);
    if (old) n += GET32(old);
    n += e->len;
    if (!(out = AllocMem(n, MEMF_PUBLIC | MEMF_CLEAR))) return NULL;
    p = out;
#define COPY(from, to) { ULONG k = (to) - (from); CopyMem(from, p, k); p += k; }
    if (old) { cut = 12 + GET32(old); COPY(x, old) COPY(old + cut, end) } else COPY(x, end)
    c = p; put32(p + 4, 0x69634F6E); p += 8;
    p = number(p, A_KIND, d->do_Type);
    if ((ULONG)d->do_CurrentX != NO_ICON_POSITION) p = number(p, A_X, d->do_CurrentX);
    if ((ULONG)d->do_CurrentY != NO_ICON_POSITION) p = number(p, A_Y, d->do_CurrentY);
    if (w) {
        p = number(p, A_DX, w->dd_NewWindow.LeftEdge); p = number(p, A_DY, w->dd_NewWindow.TopEdge); p = number(p, A_DW, w->dd_NewWindow.Width); p = number(p, A_DH, w->dd_NewWindow.Height);
        p = number(p, A_DFLAGS, w->dd_Flags); p = number(p, A_VIEW, w->dd_ViewModes); p = number(p, A_CX, w->dd_CurrentX); p = number(p, A_CY, w->dd_CurrentY);
    }
    p = number(p, A_STACK, d->do_StackSize);
    if (d->do_DefaultTool) p = text(p, A_TOOL, d->do_DefaultTool);
    if (d->do_ToolWindow) p = text(p, A_TOOLWINDOW, d->do_ToolWindow);
    if ((t = d->do_ToolTypes)) for (; *t; t++) p = text(p, A_TYPE, *t);
    if (old) for (q = old + 8; (q = attribute(q, old + 8 + GET32(old), &a, &v)); ) if (a < A_X || a > A_KIND) p = number(p, a, v);
    put32(c, p - c - 8); put32(p, d_crc(c + 4, p - c - 4)); p += 4;
    COPY(end, x + e->len)
    /* icon.library frees length bytes: exactly those of the file */
    *len = p - out;
    if (*len != n) { UBYTE *y = AllocMem(*len, MEMF_PUBLIC); if (y) CopyMem(out, y, *len); FreeMem(out, n); out = y; }
    return out;
}

/* ------------------------------------------------------------------ */

LONG o_Load(register struct DiskObject *d REG(a0), register struct FreeList *f REG(a1), register struct Extra *e REG(a2), register struct Library *icon REG(a3), register struct Base *b REG(a6))
{
    struct State *s = b->st; struct Block *mem = NULL; struct Pic pic[2]; struct Screen *scr; struct Image *i0, *i1; LONG n, ok = 0;
    if (!(scr = LockPubScreen("Workbench"))) return 0;
    ObtainSemaphore(&s->lock);
    screen(s, scr); s->mem = memory(scr);
    /* on 8 colours or less the classic picture is the better one, unless it only stands there for the other: many NewIcons have a dot */
    if ((e->img[0] && s->depth < 4 && (ULONG)e->w * e->h > 400) || !(n = d_decode(&mem, e->data, e->len, e->img[0] ? (char **)d->do_ToolTypes : NULL, pic))) goto out;
    if (e->img[0] && s->depth < 4 && (ULONG)pic[0].w * pic[0].h < 2 * (ULONG)e->w * e->h) goto out;
    if (!e->img[0] && !fields(s, d, f, e, icon)) goto out;
    if (!(i0 = image(s, &pic[0], FALSE, f, e, icon)) || !(i1 = image(s, &pic[n > 1], n < 2, f, e, icon))) goto out;
    if (e->img[0] && !e->data) hide(d, f, e, icon);
    d->do_Gadget.GadgetRender = i0; d->do_Gadget.SelectRender = i1;
    d->do_Gadget.Width = pic[0].w; d->do_Gadget.Height = pic[0].h + 1;
    d->do_Gadget.Flags = (d->do_Gadget.Flags & ~GFLG_GADGHIGHBITS) | GFLG_GADGIMAGE | GFLG_GADGHIMAGE;
    ok = 1;
out:
    ReleaseSemaphore(&s->lock);
    freeall(mem);
    UnlockPubScreen(NULL, scr);
    return ok;
}
