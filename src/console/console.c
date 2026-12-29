/* SPDX-License-Identifier: MPL-2.0 */
/* console.device for OpenKick. Written from the NDK headers, the autodocs and tests against the original; docs/console.md.
 *
 * A write is done in the task of the program that sends it, holding the unit's semaphore. Keys, sizes and the like come through the handler in input.device's
 * task. That task may hold the layers (a menu, a window being dragged) while a program's write waits for them, so it must never wait for a unit: what it wants
 * done and cannot do at once is noted in u->todo, and the writer does it before it goes. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <exec/semaphores.h>
#include <exec/io.h>
#include <devices/console.h>
#include <devices/conunit.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <devices/keymap.h>
#include <graphics/gfxbase.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <utility/hooks.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/keymap.h>

#define REG(r) __asm(#r)

struct Block { struct Block *next; UWORD from, to; UBYTE data[1]; };    /* input nobody has read yet */
#define BLOCK 240
#define MAXWAIT 8192                    /* more than this is not kept: nobody reads */

struct Snip { ULONG len; UBYTE text[1]; };

struct Dev {
    struct Library lib;
    struct ExecBase *sys;
    struct GfxBase *gfx;
    struct IntuitionBase *intui;
    struct Library *keym;
    struct MinList units, hooks;
    struct SignalSemaphore lock;        /* the snip and the hooks; never held while drawing */
    struct Interrupt handler, over;
    struct Snip *snip;
};

struct Row { UWORD len, wrap; UBYTE *c; UWORD *a; };    /* the text map: characters, and how they look; wrap: goes on in the next row */
#define BLANK 0x8000                    /* a cell nothing was written to */

struct Con {
    struct ConUnit cu;                  /* cu_MP holds the reads that wait */
    struct MinNode node;                /* in Dev.units */
    struct Dev *dev;
    struct SignalSemaphore lock;
    struct RastPort rp;                 /* our own: what the program does to the window's does not matter */
    struct Block *in, *inlast; UWORD waiting;
    UBYTE todo, map, snips, nodraw;
    UBYTE cursor, shown;                /* wanted; 0 not to be seen, 1 full, 2 dotted (window not active) */
    UBYTE state, inter, np, wrapped;    /* of the text: 0 text, 1 after ESC, 2 in a sequence; wrapped: the last character filled the line, so a line feed is not to count */
    UBYTE pre[20]; UWORD par[20];
    UBYTE fg, bg, clear, style, neg, conceal, shift, depth;     /* as asked for with SGR; clear: the colour behind it all */
    UBYTE dfg, dbg, dstyle, dneg;       /* what SGR 0 goes back to */
    UWORD attr, xoff, yoff, xlen, ylen; /* the look now; offsets and lengths a program has set, 0xffff and 0 = none */
    WORD right, bottom;                 /* the last pixels inside the window's borders */
    UWORD drawn;                        /* the look the RastPort is set to */
    /* the map */
    struct Row *row; UWORD rows, top, cols; ULONG mapsize;
    /* marked text: rows of the map */
    UBYTE marking, marked; WORD ax, ay, bx, by;
    UBYTE soft, run[127];                                       /* the style the RastPort is set to */
};
#define SIZE 1
#define REFRESH 2
#define CURSOR 4
#define MOUSE 8
#define COPY 16

#define AWM (u->cu.cu_Modes[2] & 0x40)
#define ASM (u->cu.cu_Modes[2] & 0x20)
#define LNM (u->cu.cu_Modes[2] & 0x10)
#define X u->cu.cu_XCP
#define Y u->cu.cu_YCP
#define XM u->cu.cu_XMax
#define YM u->cu.cu_YMax
#define CW u->cu.cu_XRSize
#define CH u->cu.cu_YRSize
#define PX(x) ((WORD)(u->cu.cu_XROrigin + (x) * CW))
#define PY(y) ((WORD)(u->cu.cu_YROrigin + (y) * CH))
#define SysBase d->sys
#define GfxBase d->gfx
#define IntuitionBase d->intui
#define KeymapBase d->keym
#define DEV struct Dev *d = u->dev
#define UNIT(n) ((struct Con *)((char *)(n) - __builtin_offsetof(struct Con, node)))

__asm("DEVSIZE = 168\n");
_Static_assert(sizeof(struct Dev) == 168, "the size in the assembler line above");

extern const char c_name[], c_id[];
extern void c_handler(void), c_above(void);
extern void c_callhook(register struct Hook *h REG(a0), register APTR msg REG(a1), register struct Con *u REG(a2));

static void newlist(struct List *l) { l->lh_Head = (APTR)&l->lh_Tail; l->lh_Tail = 0; l->lh_TailPred = (APTR)l; }
/* 32 by 16 bits, the result must fit 16: no function from a library for it */
static inline UWORD over(ULONG a, UWORD b, UWORD *rest) { __asm("divu.w %1,%0" : "+d"(a) : "d"(b) : "cc"); if (rest) *rest = a >> 16; return a; }
static inline ULONG times(UWORD a, UWORD b) { ULONG r = a; __asm("mulu.w %1,%0" : "+d"(r) : "d"(b) : "cc"); return r; }
static void *zero(void *p, ULONG n) { UBYTE *q = p; while (n--) *q++ = 0; return p; }

/* ---- drawing */

static void look(struct Con *u, UWORD a)
{
    DEV; struct RastPort *rp = &u->rp;
    if (a == u->drawn) return;
    SetABPenDrMd(rp, a & 7, a >> 3 & 7, JAM2);
    if (a >> 8 != u->soft) { u->soft = a >> 8; SetSoftStyle(rp, u->soft, 7); }
    u->drawn = a;
}
static void letters(struct Con *u, UWORD x, UWORD y, UWORD a, const UBYTE *s, UWORD n, BOOL single)
{
    DEV; struct RastPort *rp = &u->rp; UWORD i;
    look(u, a); Move(rp, PX(x), PY(y) + rp->TxBaseline);
    if (!x && u->soft & FSF_ITALIC) {                                   /* a slanted letter's box begins left of its cell: not into the border */
        struct TextExtent te; WORD end; UWORD k = single ? 1 : n; TextExtent(rp, (STRPTR)s, k, &te); end = PX(0) + te.te_Extent.MaxX; if (end > u->right) end = u->right;
        SetAPen(rp, a >> 3 & 7); RectFill(rp, PX(0), PY(y), end, PY(y + 1) - 1); SetAPen(rp, a & 7);
        SetDrMd(rp, JAM1); Text(rp, (STRPTR)s, k); SetDrMd(rp, JAM2); s += k; n -= k;
    }
    if (single && u->soft) for (i = 0; i < n; i++) Text(rp, (STRPTR)s + i, 1);      /* the upper half one by one as in 3.1: seen where slanted letters touch */
    else if (n) Text(rp, (STRPTR)s, n);
}
/* the colour of what is cleared: while the colours are swapped it is the background's own. What scrolls in has u->clear */
static inline UBYTE behind(struct Con *u) { return u->neg ? u->bg : u->clear; }
/* a rectangle of pixels in that colour */
static void wipe(struct Con *u, WORD x0, WORD y0, WORD x1, WORD y1)
{
    DEV; if (x1 < x0 || y1 < y0) return;
    u->drawn = 0xffff; SetABPenDrMd(&u->rp, behind(u), behind(u), JAM2); RectFill(&u->rp, x0, y0, x1, y1);
}
static void invert(struct Con *u, WORD x0, WORD y0, WORD x1, WORD y1, const UWORD *pat)
{
    DEV; UBYTE m = u->rp.Mask;
    u->drawn = 0xffff; SetABPenDrMd(&u->rp, 0xff, 0, COMPLEMENT); u->rp.Mask = 0xff; u->rp.AreaPtrn = (UWORD *)pat; u->rp.AreaPtSz = pat ? 1 : 0;
    RectFill(&u->rp, x0, y0, x1, y1); u->rp.Mask = m; u->rp.AreaPtrn = 0; u->rp.AreaPtSz = 0;
}
static const UWORD dots[2] = { 0x5555, 0xaaaa };
/* off, or on as it should be. A second call takes the same picture off again, so shown says what is there and where (cu_XCCP, cu_YCCP) */
static void flip(struct Con *u) { WORD x = PX(u->cu.cu_XCCP), y = PY(u->cu.cu_YCCP); invert(u, x, y, x + CW - 1, y + CH - 1, u->shown == 2 ? dots : 0); }
static void hide(struct Con *u) { if (u->shown) { flip(u); u->shown = 0; } }
static void show(struct Con *u)
{
    DEV; UBYTE want = !u->cursor ? 0 : IntuitionBase->ActiveWindow == u->cu.cu_Window ? 1 : 2;
    if (u->shown && (want != u->shown || u->cu.cu_XCCP != X || u->cu.cu_YCCP != Y)) hide(u);
    u->cu.cu_XCCP = X; u->cu.cu_YCCP = Y;
    if (want && !u->shown) { u->shown = want; flip(u); }
}

/* ---- the text map */

#define ROW(y) (&u->row[u->top + (y)])
static void clearrow(struct Con *u, struct Row *r, UWORD from)
{
    UWORD i; for (i = from; i < r->len; i++) { r->c[i] = ' '; r->a[i] = BLANK; }
    if (r->len > from) r->len = from; r->wrap = 0;
}
static void drawrow(struct Con *u, UWORD y)
{
    struct Row *r = ROW(y); UWORD x = 0, n;
    while (x < r->len) {
        UWORD a = r->a[x]; for (n = 1; x + n < r->len && r->a[x + n] == a; n++);
        if (a == BLANK) wipe(u, PX(x), PY(y), PX(x + n) - 1, PY(y + 1) - 1);
        else letters(u, x, y, a, r->c + x, n, 0);
        x += n;
    }
    wipe(u, PX(x), PY(y), u->right, PY(y + 1) - 1);
}
/* the marked text: each row's part, and half a cell where the line's end is marked too */
static void flipmark(struct Con *u)
{
    WORD y, x0, x1, ay = u->ay, by = u->by, ax = u->ax, bx = u->bx, t;
    if (by < ay || (by == ay && bx < ax)) { t = ay; ay = by; by = t; t = ax; ax = bx; bx = t; }
    for (y = ay; y <= by; y++) {
        struct Row *r = &u->row[y]; WORD v = y - u->top; if (v < 0 || v > YM) continue;
        x0 = y == ay ? ax : 0; x1 = y == by ? bx + 1 : u->cols;
        { WORD end = x1 > r->len ? r->len : x1; if (end > x0) invert(u, PX(x0), PY(v), PX(end) - 1, PY(v + 1) - 1, 0);
          if (x1 > r->len && !r->wrap) { if (end < x0) end = x0; if (end <= XM) invert(u, PX(end), PY(v), PX(end) + CW / 2 - 1, PY(v + 1) - 1, 0); } }
    }
}
static void unmark(struct Con *u) { if (u->marked) { flipmark(u); u->marked = 0; } u->marking = 0; }
static void redraw(struct Con *u) { UWORD y; UBYTE m = u->rp.Mask; u->rp.Mask = 0xff; for (y = 0; y <= YM; y++) drawrow(u, y); wipe(u, PX(0), PY(y), u->right, u->bottom); u->rp.Mask = m; if (u->marked) flipmark(u); if (u->shown) flip(u); }
/* what a simple refresh window has lost */
static void mend(struct Con *u)
{
    DEV; struct Window *w = u->cu.cu_Window;
    if (!u->map || !(u->rp.Layer->Flags & LAYERREFRESH)) return;
    BeginRefresh(w); redraw(u); EndRefresh(w, TRUE);
}

static void freemap(struct Con *u) { DEV; if (u->row) FreeMem(u->row, u->mapsize); u->row = 0; u->map = 0; }
/* a map for this size of window with the old text in it, wrapped anew */
static BOOL newmap(struct Con *u)
{
    DEV; UWORD cols = XM + 1, page = YM + 1, rows = page + 24, i, j, used, n, out, skip; struct Row *old = u->row, *r; UBYTE *p; ULONG size, oldsize = u->mapsize; UWORD cx = 0, cy = 0;
    /* how many rows the old text makes: up to the cursor or the last text */
    used = 0; n = 0;
    if (old) {
        used = u->top + Y + 1; for (i = used; i < u->rows; i++) if (old[i].len) used = i + 1;
        for (i = 0; i < used; i++) { ULONG len = 0; UWORD first = i, k; while (i + 1 < used && old[i].wrap) i++; for (k = first; k <= i; k++) { if (k == u->top + Y) { cx = len + X; cy = n; } len += k < i ? u->cols : old[k].len; } n += len ? over(len + cols - 1, cols, 0) : 1; }
        cy += over(cx, cols, &cx); if (cy >= n) n = cy + 1;
        if (n > rows) { UWORD most = d->intui->ActiveScreen ? over(d->intui->ActiveScreen->Height, CH, 0) + 24 : rows; rows = n < most ? n : most > rows ? most : rows; }
    }
    size = times(rows, sizeof(struct Row) + cols * 3 + 1);
    if (!(r = AllocMem(size, MEMF_ANY))) return FALSE;
    p = (UBYTE *)(r + rows);
    for (i = 0; i < rows; i++) { r[i].len = r[i].wrap = 0; r[i].a = (UWORD *)p; for (j = 0; j < cols; j++) r[i].a[j] = BLANK; p += cols * 2; }
    for (i = 0; i < rows; i++) { r[i].c = p; for (j = 0; j < cols; j++) *p++ = ' '; }
    if (old) {
        skip = n > rows ? n - rows : 0; out = 0;
        for (i = 0; i < used; i++) {
            UWORD x = 0; 
            for (;; i++) {
                UWORD len = old[i].wrap && i + 1 < used ? u->cols : old[i].len;
                for (j = 0; j < len; j++) { if (x == cols) { if (out >= skip) r[out - skip].wrap = 1; out++; x = 0; } if (out >= skip) { struct Row *q = &r[out - skip]; q->c[x] = old[i].c[j]; q->a[x] = old[i].a[j]; q->len = x + 1; } x++; }
                if (!old[i].wrap || i + 1 >= used) break;
            }
            out++;
        }
        n -= skip; cy = cy > skip ? cy - skip : 0;
        u->top = n > page ? n - page : 0; if (cy < u->top) u->top = cy;
        X = cx; Y = cy - u->top;
        /* below the page there must be nothing */
        if (Y < page) for (i = u->top + page; i < rows; i++) { r[i].len = 1; clearrow(u, &r[i], 0); for (j = 0; j < cols; j++) { r[i].c[j] = ' '; r[i].a[j] = BLANK; } }
        FreeMem(old, oldsize);
    } else u->top = 0;
    u->row = r; u->rows = rows; u->cols = cols; u->mapsize = size;
    return TRUE;
}

/* ---- lines */

/* n > 0: takes n lines out at y, what is below comes up; n < 0: puts lines in */
static void shift(struct Con *u, UWORD y, WORD n)
{
    DEV; WORD lines = YM + 1 - y, k = n < 0 ? -n : n;
    if (!n) return;
    if (k > lines) k = lines;
    if (u->map) {
        struct Row *r = ROW(y), t; WORD i, j;
        for (i = 0; i < k; i++) {
            if (n > 0) { t = r[0]; for (j = 0; j < lines - 1; j++) r[j] = r[j + 1]; r[j] = t; } else { t = r[lines - 1]; for (j = lines - 1; j; j--) r[j] = r[j - 1]; r[0] = t; }
            clearrow(u, n > 0 ? &r[lines - 1] : &r[0], 0);
        }
        if (u->top + y) if (y || n < 0) r[-1].wrap = 0;
    }
    if (k == lines) wipe(u, PX(0), PY(y), u->cu.cu_XRExtant, u->cu.cu_YRExtant);
    else {
        u->drawn = 0xffff; SetABPenDrMd(&u->rp, u->clear, u->clear, JAM2);
        ScrollRaster(&u->rp, 0, (WORD)(n > 0 ? k * CH : -(k * CH)), PX(0), PY(y), u->cu.cu_XRExtant, u->cu.cu_YRExtant); mend(u);
    }
}
/* the page goes up because the cursor is at its end: the map keeps the first line */
static void feed(struct Con *u, WORD n)
{
    if (n > YM + 1) n = YM + 1;
    if (u->map) {
        WORD i, k; struct Row t;
        for (i = 0; i < n; i++) {
            if (u->top + YM + 1 < u->rows) { u->top++; continue; }
            t = u->row[0]; for (k = 0; k < u->rows - 1; k++) u->row[k] = u->row[k + 1]; t.len = u->cols; clearrow(u, &t, 0); u->row[k] = t;
        }
        u->map = 0; shift(u, 0, n); u->map = 1; mend(u);
    } else shift(u, 0, n);
}
/* the cursor to a line that may be outside the page: scrolls it in, or stops at the edge */
static void toline(struct Con *u, LONG y)
{
    if (y < 0) { if (ASM) shift(u, 0, y < -30000 ? -30000 : y); y = 0; } else if (y > YM) { if (ASM) feed(u, y - YM > 30000 ? 30000 : y - YM); y = YM; }
    Y = y;
}
static void index_(struct Con *u) { if (u->wrapped) u->wrapped = 0; else toline(u, Y + 1); }
/* to the right or left; over the edge it goes on in the next or last line */
static void across(struct Con *u, LONG n)
{
    LONG x = X + n, y = Y; UWORD cols = XM + 1;
    if (AWM) { if (x < 0) { UWORD k = over(cols - 1 - x, cols, 0); y -= k; x += times(k, cols); } else if (x >= cols) { UWORD m; y += over(x, cols, &m); x = m; } }
    else if (x < 0) x = 0; else if (x > XM) x = XM;
    X = x; toline(u, y);
}
static void put(struct Con *u, const UBYTE *s, UWORD n)
{
    letters(u, X, Y, u->attr, s, n, u->shift);
    if (u->map) { struct Row *r = ROW(Y); UWORD i, a = u->attr; UBYTE *c = r->c + X; UWORD *q = r->a + X; for (i = 0; i < n; i++) { *c++ = s[i]; *q++ = a; } if (X + n > r->len) r->len = X + n; if (X + n > XM) r->wrap = 0; }
    X += n; u->wrapped = 0;
    if (X > XM) { if (!AWM) { X = XM; return; } if (u->map) ROW(Y)->wrap = 1; X = 0; toline(u, Y + 1); u->wrapped = 1; }
}
static void tab(struct Con *u)
{
    UWORD *t = u->cu.cu_TabStops; WORD i; u->wrapped = 0;
    for (i = 0; i < MAXTABS && t[i] != 0xffff; i++) if ((WORD)t[i] > X) { if (t[i] > XM) break; X = t[i]; return; }
    if (AWM) { X = 0; toline(u, Y + 1); u->wrapped = 1; } else X = XM;
}
static void backtab(struct Con *u)
{
    UWORD *t = u->cu.cu_TabStops; WORD i, x = 0, end = X; u->wrapped = 0;
    if (!X && AWM) { toline(u, Y - 1); end = XM + 1; }
    for (i = 0; i < MAXTABS && t[i] != 0xffff && (WORD)t[i] < end; i++) x = t[i]; X = x;
}
static void settab(struct Con *u)
{
    UWORD *t = u->cu.cu_TabStops, i, v = X, o;
    for (i = 0; i < MAXTABS - 1 && t[i] < v; i++);
    if (t[i] == v) return;
    for (; i < MAXTABS - 1; i++) { o = t[i]; t[i] = v; v = o; if (o == 0xffff) { if (i + 1 < MAXTABS) t[i + 1] = v; break; } }
    t[MAXTABS - 1] = 0xffff;
}
static void cleartab(struct Con *u)
{
    UWORD *t = u->cu.cu_TabStops, i; if (!X) return; for (i = 0; i < MAXTABS && t[i] != 0xffff; i++) if (t[i] == X) { for (; t[i] != 0xffff; i++) t[i] = t[i + 1]; return; }
}
/* from the cursor to the end of its line */
static void eraseline(struct Con *u)
{
    wipe(u, PX(X), PY(Y), u->cu.cu_XRExtant, PY(Y + 1) - 1); if (u->map) clearrow(u, ROW(Y), X);
}
static void cells(struct Con *u, UWORD n, BOOL in)
{
    DEV; UWORD left = XM + 1 - X; WORD dx; if (!n) return;
    if (n >= left) { eraseline(u); return; }
    dx = times(n, CW);
    if (u->map) {
        struct Row *r = ROW(Y); UWORD i, w = XM + 1;
        if (in) for (i = w; i-- > X;) { BOOL k = i >= X + n; r->c[i] = k ? r->c[i - n] : ' '; r->a[i] = k ? r->a[i - n] : BLANK; }
        else for (i = X; i < w; i++) { BOOL k = i + n < w; r->c[i] = k ? r->c[i + n] : ' '; r->a[i] = k ? r->a[i + n] : BLANK; }
        for (i = w; i && r->a[i - 1] == BLANK; i--);
        r->len = i; r->wrap = 0;
    }
    u->drawn = 0xffff; SetABPenDrMd(&u->rp, u->clear, u->clear, JAM2);
    ScrollRaster(&u->rp, in ? -dx : dx, 0, PX(X), PY(Y), u->cu.cu_XRExtant, PY(Y + 1) - 1); mend(u);
}
static void eraserows(struct Con *u, UWORD y)
{
    UWORD i; if (y) wipe(u, PX(0), PY(y), u->cu.cu_XRExtant, u->cu.cu_YRExtant); else wipe(u, PX(0), PY(0), u->right, u->bottom);    /* the whole page: with the strips beside it */ if (u->map) for (i = y; i <= YM; i++) clearrow(u, ROW(i), 0);
}

/* ---- colours, sizes */

static void pens(struct Con *u)
{
    UBYTE f = u->conceal ? u->bg : u->fg, b = u->bg, m = u->cu.cu_Mask, i, all = u->fg | b | u->clear;
    while (all & ~m) m = m << 1 | 1;
    if (m >= (1 << u->depth) - 1) m = 0xff;
    u->cu.cu_Mask = u->rp.Mask = m; u->cu.cu_FgPen = f; u->cu.cu_BgPen = b; u->cu.cu_AlgoStyle = u->style; u->cu.cu_DrawMode = u->neg && !u->conceal ? JAM2 | INVERSVID : JAM2;
    u->attr = (u->neg ? b | f << 3 : f | b << 3) | u->style << 8; if (u->neg) { m = f; f = b; b = m; }
    for (i = 0; i < 8; i++) u->cu.cu_Minterms[i] = (f >> i & 1 ? 0xc0 : 0) | 0x0a | (b >> i & 1 ? 0x30 : 0);
}
static void plain(struct Con *u) { u->fg = u->dfg; u->bg = u->dbg; u->style = u->dstyle; u->neg = u->dneg; u->conceal = 0; }
/* where the text goes in the window as it is now */
static void measure(struct Con *u)
{
    struct Window *w = u->cu.cu_Window; WORD n; struct ConUnit *c = &u->cu;
    c->cu_XROrigin = u->xoff == 0xffff ? w->BorderLeft : u->xoff; c->cu_YROrigin = u->yoff == 0xffff ? w->BorderTop : u->yoff;
    u->right = w->Width - w->BorderRight - 1; u->bottom = w->Height - w->BorderBottom - 1;
    n = u->right + 1 - c->cu_XROrigin; n = n < 0 ? 0 : over(n, c->cu_XRSize, 0); if (u->xlen && n > u->xlen) n = u->xlen; if (n < 1) n = 1; c->cu_XMax = n - 1; c->cu_XRExtant = c->cu_XROrigin + n * c->cu_XRSize - 1;
    n = u->bottom + 1 - c->cu_YROrigin; n = n < 0 ? 0 : over(n, c->cu_YRSize, 0); if (u->ylen && n > u->ylen) n = u->ylen; if (n < 1) n = 1; c->cu_YMax = n - 1; c->cu_YRExtant = c->cu_YROrigin + n * c->cu_YRSize - 1;
}
/* strips: the window has another size, so what is left of characters beside the text goes too */
static void resize(struct Con *u, BOOL strips)
{
    BOOL on = u->shown; unmark(u); hide(u); u->wrapped = 0; measure(u);
    if (u->map && !newmap(u)) freemap(u);                       /* no memory: it goes on without */
    if (u->map) { if (!u->nodraw) redraw(u); }
    else { if (X > XM) { X = XM; Y++; } if (Y > YM) { Y = YM; X = 0; shift(u, 0, 1); }
        if (strips) { UBYTE m = u->rp.Mask; u->rp.Mask = 0xff; wipe(u, u->cu.cu_XRExtant + 1, PY(0), u->right, u->bottom); wipe(u, PX(0), u->cu.cu_YRExtant + 1, u->right, u->bottom); u->rp.Mask = m; } }
    if (on) show(u);
}
static void setfont(struct Con *u)
{
    DEV; struct TextFont *f = u->cu.cu_Window->RPort->Font; struct ConUnit *c = &u->cu;
    SetFont(&u->rp, f); u->soft = 0xff; c->cu_Font = f; c->cu_XRSize = f->tf_XSize; c->cu_YRSize = c->cu_TxHeight = f->tf_YSize; c->cu_TxWidth = f->tf_XSize; c->cu_TxBaseline = f->tf_Baseline; c->cu_TxFlags = 0; c->cu_TxSpacing = 0;
    u->drawn = 0xffff;
}
static void home(struct Con *u)                                /* form feed: everything away */
{
    UBYTE m; u->cu.cu_Mask = 1; pens(u); m = u->rp.Mask; u->rp.Mask = 0xff; eraserows(u, 0); u->rp.Mask = m; X = Y = 0; u->wrapped = 0;
    if (u->map) { UWORD i; for (i = 0; i < u->top; i++) clearrow(u, &u->row[i], 0); u->top = 0; }
}
static void reset(struct Con *u)
{
    WORD i; UWORD *t = u->cu.cu_TabStops;
    u->dfg = 1; u->dbg = u->dstyle = u->dneg = 0; plain(u); u->clear = 0; u->shift = 0; u->cursor = 1; u->cu.cu_Mask = 1;
    zero(u->cu.cu_Modes, sizeof(u->cu.cu_Modes)); u->cu.cu_Modes[2] = 0x70; zero(u->cu.cu_RawEvents, sizeof(u->cu.cu_RawEvents));
    for (i = 0; i < MAXTABS - 1; i++) t[i] = i * 8; t[i] = 0xffff;
    u->xoff = u->yoff = 0xffff; u->xlen = u->ylen = 0; setfont(u); pens(u); measure(u);
}

/* ---- what programs read */

static void queue(struct Con *u, const UBYTE *s, UWORD n)
{
    DEV; struct Block *b;
    Forbid();
    while (n) {
        b = u->inlast;
        if (!u->in || b->to == BLOCK) {
            if (u->waiting > MAXWAIT || !(b = AllocMem(sizeof(*b) + BLOCK, MEMF_ANY))) break;
            b->next = 0; b->from = b->to = 0; if (u->in) u->inlast->next = b; else u->in = b; u->inlast = b;
        }
        b->data[b->to++] = *s++; n--; u->waiting++;
    }
    Permit();
}
static void drop(struct Con *u) { DEV; struct Block *b; Forbid(); while ((b = u->in)) { u->in = b->next; FreeMem(b, sizeof(*b) + BLOCK); } u->waiting = 0; Permit(); }
/* gives waiting reads what there is */
static void serve(struct Con *u)
{
    DEV; struct IOStdReq *io; struct Block *b;
    Forbid();
    while (u->waiting && (io = (APTR)u->cu.cu_MP.mp_MsgList.lh_Head)->io_Message.mn_Node.ln_Succ) {
        ULONG n = 0; UBYTE *p = io->io_Data; Remove((APTR)io);
        while (n < io->io_Length && (b = u->in)) { p[n++] = b->data[b->from++]; u->waiting--; if (b->from == b->to) { u->in = b->next; FreeMem(b, sizeof(*b) + BLOCK); } }
        io->io_Actual = n; io->io_Error = 0; ReplyMsg((APTR)io);
    }
    Permit();
}
static UBYTE *number(UBYTE *p, ULONG n)                         
{
    UBYTE b[10]; WORD i = 0; UWORD hi, r;
    do { hi = over(n >> 16, 10, &r); n = (ULONG)hi << 16 | over((ULONG)r << 16 | (UWORD)n, 10, &r); b[i++] = '0' + r; } while (n);
    while (i) *p++ = b[--i];
    return p;
}
static void say(struct Con *u, const UWORD *v, WORD n, const char *end)
{
    UBYTE b[40], *p = b; WORD i; *p++ = 0x9b; for (i = 0; i < n; i++) { if (i) *p++ = ';'; p = number(p, v[i]); } while (*end) *p++ = *end++;
    queue(u, b, p - b);                                         /* the reads get it after the write, all in one */
}

/* ---- the text a program writes */

static UWORD par(struct Con *u, WORD i, UWORD def) { return i < u->np && u->par[i] ? u->par[i] : def; }

static void sgr(struct Con *u)
{
    WORD i; if (!u->np) { u->np = 1; u->par[0] = 0; }
    for (i = 0; i < u->np; i++) {
        UWORD v = u->par[i];
        if (u->pre[i] == '>') { u->clear = v; pens(u); return; }     /* what comes after it does not count */
        if (v >= 30 && v < 38) u->fg = v - 30;
        else if (v >= 40 && v < 48) u->bg = v - 40;
        else switch (v) {
        case 0: plain(u); break;
        case 1: u->style |= FSF_BOLD; break;
        case 2: u->fg = 2; break;
        case 3: u->style |= FSF_ITALIC; break;
        case 4: u->style |= FSF_UNDERLINED; break;
        case 7: u->neg = 1; break;
        case 8: u->conceal = 1; break;
        case 22: u->style &= ~FSF_BOLD; u->fg = u->dfg; break;
        case 23: u->style &= ~FSF_ITALIC; break;
        case 24: u->style &= ~FSF_UNDERLINED; break;
        case 27: u->neg = 0; break;
        case 28: u->conceal = 0; break;
        case 39: u->fg = u->dfg; break;
        case 49: u->bg = u->dbg; break;
        }
        pens(u);                                                /* each one: the mask keeps what was asked for in between */
    }
}
static void modes(struct Con *u, BOOL on)
{
    WORD i; for (i = 0; i < u->np; i++) {
        UWORD v = u->par[i]; UBYTE c = u->pre[i], b;
        if (c == '>') { if (v != 1) continue; v = PMB_ASM; } else if (c == '?') { if (v != 7) continue; v = PMB_AWM; } else if (c || v > M_LNM) continue;
        b = 1 << (v & 7); if (on) u->cu.cu_Modes[v >> 3] |= b; else u->cu.cu_Modes[v >> 3] &= ~b;
    }
}
static void rawevents(struct Con *u, BOOL on)
{
    DEV; WORD i; Forbid(); for (i = 0; i < u->np; i++) { UWORD v = u->par[i]; UBYTE b = 1 << (v & 7); if (v <= IECLASS_MAX) { if (on) u->cu.cu_RawEvents[v >> 3] |= b; else u->cu.cu_RawEvents[v >> 3] &= ~b; } } Permit();
}
static void sequence(struct Con *u, UBYTE c)
{
    UWORD n = par(u, 0, 1), v[4]; WORD i;
    if (u->inter) {
        if (u->inter != ' ') return;
        if (c == 'p') u->cursor = !u->np || u->par[0];
        else if (c == 'q') { v[0] = v[1] = 1; v[2] = YM + 1; v[3] = XM + 1; say(u, v, 4, " r"); }
        else if (c == 's') { u->dfg = u->fg; u->dbg = u->bg; u->dstyle = u->style; u->dneg = u->neg; }
        return;
    }
    switch (c) {
    case 'm': sgr(u); return;
    case 'h': modes(u, 1); return;
    case 'l': modes(u, 0); return;
    case '{': rawevents(u, 1); return;
    case '}': rawevents(u, 0); return;
    case 'n': if (u->np && u->par[0] == 6) { v[0] = Y + 1; v[1] = X + 1; say(u, v, 2, "R"); } return;
    case 'J': i = Y; if (u->np && u->par[0] == 2) { eraserows(u, 0); return; } eraseline(u); if (i < YM) eraserows(u, i + 1); return;
    case 'K': eraseline(u); return;
    case '@': cells(u, n, 1); return;
    case 'P': cells(u, n, 0); return;
    case 'L': shift(u, Y, -(WORD)(n & 0x7fff)); return;
    case 'M': shift(u, Y, n & 0x7fff); return;
    case 'S': shift(u, 0, n & 0x7fff); return;
    case 'T': shift(u, 0, -(WORD)(n & 0x7fff)); return;
    case 'W': if (!u->np) { settab(u); return; } for (i = 0; i < u->np; i++) { if (u->par[i] == 0) settab(u); else if (u->par[i] == 2) cleartab(u); else if (u->par[i] == 5) u->cu.cu_TabStops[1] = 0xffff; } return;
    case 'g': if (!u->np || u->par[0] == 0) cleartab(u); else if (u->par[0] == 3) u->cu.cu_TabStops[1] = 0xffff; return;
    case 't': u->ylen = u->np ? u->par[0] : 0; resize(u, 0); return;
    case 'u': u->xlen = u->np ? u->par[0] : 0; resize(u, 0); return;
    case 'x': u->xoff = u->np ? u->par[0] : 0xffff; resize(u, 0); return;
    case 'y': u->yoff = u->np ? u->par[0] : 0xffff; resize(u, 0); return;
    }
    if (c >= 'A' && c <= 'I' && c != 'E') u->wrapped = 0;
    switch (c) {
    case 'A': toline(u, (LONG)Y - n); break;
    case 'B': toline(u, (LONG)Y + n); break;
    case 'C': across(u, n); break;
    case 'D': across(u, -(LONG)n); break;
    case 'E': X = 0; if (u->wrapped) { u->wrapped = 0; n--; } toline(u, (LONG)Y + n); break;
    case 'F': X = 0; toline(u, (LONG)Y - n); break;
    case 'H': case 'f': u->wrapped = 0; i = n - 1; Y = i < 0 || i > YM ? YM : i; i = par(u, 1, 1) - 1; X = i < 0 || i > XM ? XM : i; break;
    case 'I': if (n > 2000) n = 2000; while (n--) tab(u); break;
    case 'Z': if (n > 2000) n = 2000; while (n--) backtab(u); break;
    }
}
static void control(struct Con *u, UBYTE c)
{
    DEV; switch (c) {
    case 0x07: DisplayBeep(u->cu.cu_Window->WScreen); break;
    case 0x08: u->wrapped = 0; across(u, -1); break;
    case 0x09: tab(u); break;
    case 0x0a: if (LNM) X = 0; index_(u); break;
    case 0x0b: u->wrapped = 0; toline(u, Y - 1); break;
    case 0x0c: home(u); break;
    case 0x0d: X = 0; break;
    case 0x0e: u->shift = 0x80; break;
    case 0x0f: u->shift = 0; break;
    case 0x1b: u->state = 1; break;
    case 0x84: index_(u); break;
    case 0x85: X = 0; index_(u); break;
    case 0x88: settab(u); break;
    case 0x8d: u->wrapped = 0; toline(u, Y - 1); break;
    case 0x9b: u->state = 2; u->np = 0; u->inter = 0; break;
    }
}
#define PRINTS(c) (((c) >= 0x20 && (c) < 0x80) || (c) >= 0xa0)
static void write(struct Con *u, const UBYTE *s, ULONG n)
{
    while (n) {
        UBYTE c = *s;
        if (u->state == 2) {
            if (c >= 0x30 && c < 0x40 && !u->inter) {
                WORD i;
                if (!u->np) { u->np = 1; u->par[0] = 0; u->pre[0] = 0; }
                i = u->np - 1;
                if (c <= '9') u->par[i] = u->par[i] * 10 + c - '0';
                else if (c == ';') { if (u->np < 20) { u->np++; i++; } u->par[i] = 0; u->pre[i] = 0; }
                else u->pre[i] = c;
                s++; n--; continue;
            }
            if (c >= 0x20 && c < 0x30) { u->inter = c; s++; n--; continue; }
            u->state = 0;
            if (c >= 0x40 && c < 0x80) { s++; n--; if (c != 0x7f) { sequence(u, c); } continue; }
        } else if (u->state == 1) {
            if (c >= 0x20 && c < 0x40) { s++; n--; continue; }
            u->state = 0;
            if (c >= 0x40 && c < 0x80) { s++; n--; if (c == 'c') { UBYTE f; reset(u); f = u->rp.Mask; u->rp.Mask = 0xff; wipe(u, PX(0), PY(0), u->right, u->bottom); u->rp.Mask = f; if (u->map) { freemap(u); u->map = 1; if (!newmap(u)) u->map = 0; } X = Y = 0; u->wrapped = 0; } else if (c < 0x60) control(u, c + 0x40); continue; }
        }
        if (PRINTS(c)) {
            UWORD room = XM + 1 - X, k = 0; const UBYTE *t = s;
            if (room > n) room = n;
            if (!u->shift) while (k < room && PRINTS(s[k])) k++;
            else { t = u->run; if (room > sizeof(u->run)) room = sizeof(u->run); while (k < room && PRINTS(s[k])) { u->run[k] = s[k] | 0x80; k++; } }
            put(u, t, k); s += k; n -= k;
        } else { control(u, c); s++; n--; }
    }
}

/* ---- marking and copying */

static void inside(struct Con *u, WORD *x, WORD *y)
{
    struct Window *w = u->cu.cu_Window; WORD a = w->MouseX - u->cu.cu_XROrigin, b = w->MouseY - u->cu.cu_YROrigin;
    a = a < 0 ? 0 : over(a, CW, 0); b = b < 0 ? 0 : over(b, CH, 0); *x = a > XM ? XM : a; if (b > YM) b = YM;
    { WORD last = YM; while (last > Y && !ROW(last)->len) last--; if (b > last) { b = last; *x = XM; } }        /* not below the text */
    *y = b + u->top;
}
static void follow(struct Con *u)                              /* the mouse has moved, button held */
{
    WORD x, y; struct Window *w = u->cu.cu_Window; if (!u->marking) return;
    if (u->marking == 2) { if (w->MouseX >= u->cu.cu_XROrigin && w->MouseX <= u->right && w->MouseY >= u->cu.cu_YROrigin && w->MouseY <= u->bottom) { inside(u, &u->ax, &u->ay); u->marking = 1; } return; }       /* pressed beside the text: it starts where the mouse comes in */
    inside(u, &x, &y); if (u->marked ? x == u->bx && y == u->by : x == u->ax && y == u->ay) return;
    if (u->marked) flipmark(u);
    u->bx = x; u->by = y; u->marked = 1; flipmark(u);
}
static UBYTE *grab(struct Con *u, ULONG *len)
{
    DEV; WORD ay = u->ay, by = u->by, ax = u->ax, bx = u->bx, t, y, x; struct Snip *s; UBYTE *p;
    if (by < ay || (by == ay && bx < ax)) { t = ay; ay = by; by = t; t = ax; ax = bx; bx = t; }
    if (!(s = AllocVec(sizeof(*s) + times(by - ay + 1, u->cols + 1), MEMF_ANY))) return 0;
    p = s->text;
    for (y = ay; y <= by; y++) {
        struct Row *r = &u->row[y]; WORD x1 = y == by ? bx + 1 : u->cols, end = x1 > r->len ? r->len : x1;
        for (x = y == ay ? ax : 0; x < end; x++) *p++ = r->c[x];
        if (x1 > r->len && !r->wrap) *p++ = '\n';
    }
    *p = 0; s->len = *len = p - s->text; return (UBYTE *)s;
}
static void setsnip(struct Dev *d, struct Snip *s) { struct Snip *o; ObtainSemaphore(&d->lock); o = d->snip; d->snip = s; ReleaseSemaphore(&d->lock); if (o) FreeVec(o); }
static void copy(struct Con *u)
{
    DEV; ULONG m[2]; struct Snip *s; struct Node *h, *next;
    if (!u->marked) return;
    s = (APTR)grab(u, &m[1]); hide(u); unmark(u); if (!s) return;
    setsnip(d, s); m[0] = 0; ObtainSemaphoreShared(&d->lock);
    for (h = (APTR)d->hooks.mlh_Head; (next = h->ln_Succ); h = next) c_callhook((APTR)h, m, u);
    ReleaseSemaphore(&d->lock);
}
static void paste(struct Con *u)
{
    DEV; static const UBYTE ask[] = "\x9b" "0 v"; struct Snip *s; ULONG i, j, n;
    ObtainSemaphoreShared(&d->lock);
    if (d->hooks.mlh_Head->mln_Succ) queue(u, ask, 4);
    else if ((s = d->snip)) for (i = 0, n = s->len; i < n; i = j) { static const UBYTE cr = 13; for (j = i; j < n && s->text[j] != '\n'; j++); queue(u, s->text + i, j - i); if (j < n) { queue(u, &cr, 1); j++; } }
    ReleaseSemaphore(&d->lock);
}

/* ---- the unit's lock, and what came in while somebody had it */

static void work(struct Con *u)
{
    DEV; UBYTE t;
    for (;;) {
        Forbid(); t = u->todo; u->todo = 0; Permit(); if (!t) return;
        if (t & SIZE) resize(u, 1);
        if (t & REFRESH) mend(u);
        if (t & MOUSE) { UBYTE m = u->shown; if (m) hide(u); follow(u); }
        if (t & COPY) copy(u);
        show(u);
    }
}
static void leave(struct Con *u)
{
    DEV; do { work(u); ReleaseSemaphore(&u->lock); } while (u->todo && AttemptSemaphore(&u->lock));
}
static void later(struct Con *u, UBYTE what) { DEV; u->todo |= what; if (AttemptSemaphore(&u->lock)) leave(u); }

/* ---- input */

static void rawevent(struct Con *u, struct InputEvent *e)
{
    UBYTE b[80], *p = b; WORD i; ULONG v[8];
    v[0] = e->ie_Class; v[1] = e->ie_SubClass; v[2] = e->ie_Code; v[3] = e->ie_Qualifier; v[4] = (UWORD)e->ie_X; v[5] = (UWORD)e->ie_Y; v[6] = e->ie_TimeStamp.tv_secs; v[7] = e->ie_TimeStamp.tv_micro;
    *p++ = 0x9b; for (i = 0; i < 8; i++) { if (i) *p++ = ';'; p = number(p, v[i]); } *p++ = '|'; queue(u, b, p - b);
}
static void keyevent(struct Con *u, struct InputEvent *e)
{
    DEV; UBYTE b[64]; WORD n;
    if (e->ie_Code & 0x80) return;
    if (e->ie_Qualifier & IEQUALIFIER_RCOMMAND) {
        struct InputEvent k = *e; k.ie_Qualifier &= ~(IEQUALIFIER_RCOMMAND | IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT | IEQUALIFIER_CAPSLOCK); k.ie_NextEvent = 0; k.ie_EventAddress = 0;
        if (MapRawKey(&k, b, 4, &u->cu.cu_KeyMapStruct) == 1) { if (b[0] == 'c') { if (u->snips) later(u, COPY); return; } if (b[0] == 'v') { paste(u); return; } }
    }
    n = MapRawKey(e, b, sizeof(b), &u->cu.cu_KeyMapStruct); if (n > 0) queue(u, b, n);
}
void c_input(register struct InputEvent *first REG(a0), register struct Dev *d REG(a1))
{
    struct InputEvent *e; struct MinNode *n; struct Window *act;
    Forbid();                                                   /* the list; a wait inside breaks it, but the unit in hand cannot go: c_close waits for its lock */
    for (e = first; e; e = e->ie_NextEvent) {
        UBYTE c = e->ie_Class; BOOL addressed = c == IECLASS_EVENT || c == IECLASS_CLOSEWINDOW || c == IECLASS_SIZEWINDOW || c == IECLASS_REFRESHWINDOW || c == IECLASS_ACTIVEWINDOW || c == IECLASS_INACTIVEWINDOW || c == IECLASS_CHANGEWINDOW, all = c == IECLASS_NEWPREFS || c == IECLASS_DISKREMOVED || c == IECLASS_DISKINSERTED;
        if (c == IECLASS_NULL || c > IECLASS_MAX) continue;
        for (n = d->units.mlh_Head; n->mln_Succ; n = n->mln_Succ) {
            struct Con *u = UNIT(n); act = IntuitionBase->ActiveWindow;
            if (!all && u->cu.cu_Window != (addressed && e->ie_EventAddress ? (struct Window *)e->ie_EventAddress : act)) continue;   /* the close gadget comes without a window: the active one */
            if (u->cu.cu_RawEvents[c >> 3] >> (c & 7) & 1) rawevent(u, e);
            else if (c == IECLASS_RAWKEY) keyevent(u, e);
            if (c == IECLASS_SIZEWINDOW) later(u, SIZE);
            else if (c == IECLASS_REFRESHWINDOW) { if (u->map) later(u, REFRESH); }
            else if (c == IECLASS_ACTIVEWINDOW || c == IECLASS_INACTIVEWINDOW) later(u, CURSOR);
            else if (c == IECLASS_RAWMOUSE && u->snips && u->map) {
                if (e->ie_Code == IECODE_LBUTTON) { if (AttemptSemaphore(&u->lock)) { hide(u); unmark(u); u->marking = 2; follow(u); u->todo |= CURSOR; leave(u); } }
                else if (u->marking) { later(u, MOUSE); if (e->ie_Code == (IECODE_LBUTTON | IECODE_UP_PREFIX)) u->marking = 0; }
            }
        }
    }
    for (n = d->units.mlh_Head; n->mln_Succ; n = n->mln_Succ) if (UNIT(n)->waiting) serve(UNIT(n));
    Permit();
}
/* above Intuition, which keeps the moves of the mouse and the timer events: while something is marked, look ten times a second where the mouse is */
void c_follow(register struct InputEvent *e REG(a0), register struct Dev *d REG(a1))
{
    struct MinNode *n; while (e && e->ie_Class != IECLASS_TIMER) e = e->ie_NextEvent; if (!e) return;
    Forbid(); for (n = d->units.mlh_Head; n->mln_Succ; n = n->mln_Succ) if (UNIT(n)->marking) later(UNIT(n), MOUSE); Permit();
}
LONG c_rawkeyconvert(register struct InputEvent *e REG(a0), register STRPTR buf REG(a1), register LONG len REG(d1), register struct KeyMap *map REG(a2), register struct Dev *d REG(a6))
{
    return MapRawKey(e, buf, len, map);
}

/* ---- the snip, for ConClip */

UBYTE *c_getsnip(register struct Dev *d REG(a6))
{
    struct Snip *s; UBYTE *p = 0, *q; ULONG n;
    ObtainSemaphoreShared(&d->lock);
    if ((s = d->snip) && (p = AllocVec(s->len + 1, MEMF_ANY))) for (q = p, n = 0; n <= s->len; n++) *q++ = s->text[n];
    ReleaseSemaphore(&d->lock); return p;
}
LONG c_setsnip(register const UBYTE *t REG(a0), register struct Dev *d REG(a6))
{
    struct Snip *s; ULONG n = 0, i; if (t) while (t[n]) n++;
    if (!(s = AllocVec(sizeof(*s) + n, MEMF_ANY))) return 0;
    for (i = 0; i < n; i++) s->text[i] = t[i];
    s->text[n] = 0; s->len = n; setsnip(d, s); return 1;
}
void c_addhook(register struct Hook *h REG(a0), register struct Dev *d REG(a6)) { ObtainSemaphore(&d->lock); AddTail((APTR)&d->hooks, (APTR)h); ReleaseSemaphore(&d->lock); }
void c_remhook(register struct Hook *h REG(a0), register struct Dev *d REG(a6)) { ObtainSemaphore(&d->lock); Remove((APTR)h); ReleaseSemaphore(&d->lock); }

/* ---- the device */

struct Library *c_init(register struct Dev *d REG(d0), register struct ExecBase *sys REG(a6))
{
    struct IOStdReq io; struct MsgPort p; WORD i;
    d->sys = sys; d->lib.lib_Node.ln_Type = NT_DEVICE; d->lib.lib_Node.ln_Name = (char *)c_name; d->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED; d->lib.lib_Version = 40; d->lib.lib_Revision = 100; d->lib.lib_IdString = (char *)c_id;
    d->gfx = (APTR)OpenLibrary("graphics.library", 39); d->intui = (APTR)OpenLibrary("intuition.library", 39); d->keym = OpenLibrary("keymap.library", 36);
    newlist((APTR)&d->units); newlist((APTR)&d->hooks); InitSemaphore(&d->lock); d->snip = 0;
    d->handler.is_Node.ln_Name = (char *)c_name; d->handler.is_Data = d; d->handler.is_Code = c_handler;
    zero(&p, sizeof(p)); newlist(&p.mp_MsgList); p.mp_SigTask = FindTask(0); p.mp_SigBit = SIGB_SINGLE; zero(&io, sizeof(io)); io.io_Message.mn_ReplyPort = &p; io.io_Message.mn_Length = sizeof(io);
    if (!OpenDevice("input.device", 0, (APTR)&io, 0)) { io.io_Command = IND_ADDHANDLER; io.io_Data = &d->handler; DoIO((APTR)&io); d->over = d->handler; d->over.is_Node.ln_Pri = 51; d->over.is_Code = c_above; io.io_Data = &d->over; DoIO((APTR)&io); CloseDevice((APTR)&io); }
    (void)i; return &d->lib;
}
void c_open(register struct IOStdReq *io REG(a1), register LONG unit REG(d0), register ULONG flags REG(d1), register struct Dev *d REG(a6))
{
    struct Con *u; struct Window *w = io->io_Data; BYTE err = IOERR_OPENFAIL;
    if (unit == -1) { io->io_Unit = (APTR)-1; goto ok; }
    if ((unit != 0 && unit != 1 && unit != 3) || !w) goto fail;
    if (!(u = AllocMem(sizeof(*u), MEMF_PUBLIC | MEMF_CLEAR))) goto fail;
    u->dev = d; InitSemaphore(&u->lock); u->cu.cu_Window = w; u->cu.cu_MP.mp_Node.ln_Type = NT_MSGPORT; u->cu.cu_MP.mp_Flags = PA_IGNORE; newlist(&u->cu.cu_MP.mp_MsgList);
    u->cu.cu_XMinShrink = u->cu.cu_YMinShrink = 9999; u->rp = *w->RPort; u->rp.AreaPtrn = 0; u->rp.AreaPtSz = 0; u->rp.AreaInfo = 0; u->rp.TmpRas = 0; u->rp.AlgoStyle = 0; u->rp.TxSpacing = 0;
    { ULONG n = GetBitMapAttr(w->RPort->BitMap, BMA_DEPTH); u->depth = n > 8 ? 8 : n; }
    AskKeyMapDefault(); u->cu.cu_KeyMapStruct = *AskKeyMapDefault(); u->nodraw = flags & CONFLAG_NODRAW_ON_NEWSIZE;
    reset(u);
    if (unit && u->rp.Layer->Flags & LAYERSIMPLE) { u->map = 1; if (!newmap(u)) { FreeMem(u, sizeof(*u)); goto fail; } u->snips = unit == CONU_SNIPMAP; }
    ObtainSemaphore(&u->lock); Forbid(); AddTail((APTR)&d->units, (APTR)&u->node); Permit(); show(u); leave(u);
    io->io_Unit = (APTR)u;
ok: d->lib.lib_OpenCnt++; d->lib.lib_Flags &= ~LIBF_DELEXP; io->io_Error = 0; io->io_Message.mn_Node.ln_Type = NT_REPLYMSG; return;
fail: io->io_Error = err; io->io_Device = (APTR)-1;
}
ULONG c_close(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Con *u = (APTR)io->io_Unit;
    if (u != (APTR)-1) {
        Forbid(); Remove((APTR)&u->node); Permit(); ObtainSemaphore(&u->lock);
        drop(u); freemap(u); FreeMem(u, sizeof(*u));
    }
    io->io_Unit = (APTR)-1; io->io_Device = (APTR)-1; d->lib.lib_OpenCnt--; return 0;
}
void c_beginio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Con *u = (APTR)io->io_Unit; BYTE err = 0; struct KeyMap *km = io->io_Data;
    UWORD c = io->io_Command;
    io->io_Message.mn_Node.ln_Type = NT_MESSAGE;
    if (u == (APTR)-1) {        /* opened without a window: its keymap is the default one (Ambermoon sets it so); STOP, START and FLUSH give 2 as in 3.1, which dies of the others */
        if (c == CD_ASKKEYMAP || c == CD_SETKEYMAP) c += CD_ASKDEFAULTKEYMAP - CD_ASKKEYMAP;
        else if (c < CD_ASKKEYMAP) { err = c >= CMD_STOP ? 2 : IOERR_NOCMD; c = CMD_RESET; }
    }
    switch (c) {
    case CMD_WRITE: {
        ULONG n = io->io_Length; const UBYTE *s = io->io_Data;
        if (n == (ULONG)-1) for (n = 0; s[n]; n++);
        ObtainSemaphore(&u->lock); if (n) { hide(u); unmark(u); write(u, s, n); show(u); if (u->waiting) serve(u); } leave(u);
        io->io_Actual = n; io->io_Length = 0; io->io_Data = (APTR)(s + n); break; }
    case CMD_READ:
        if (!io->io_Length) { err = IOERR_BADLENGTH; break; }
        io->io_Flags &= ~IOF_QUICK; Forbid(); AddTail(&u->cu.cu_MP.mp_MsgList, (APTR)io); serve(u); Permit(); return;
    case CMD_CLEAR: drop(u); break;
    case CMD_FLUSH: { struct Node *m; Forbid(); while ((m = RemHead(&u->cu.cu_MP.mp_MsgList))) { ((struct IOStdReq *)m)->io_Error = IOERR_ABORTED; ReplyMsg((APTR)m); } Permit(); break; }
    case CMD_RESET: case CMD_STOP: case CMD_START: break;
    case CD_ASKKEYMAP: case CD_SETKEYMAP: case CD_ASKDEFAULTKEYMAP: case CD_SETDEFAULTKEYMAP:
        if (io->io_Length < sizeof(*km)) { err = IOERR_BADLENGTH; break; }
        Forbid();
        if (c == CD_ASKKEYMAP) *km = u->cu.cu_KeyMapStruct; else if (c == CD_SETKEYMAP) u->cu.cu_KeyMapStruct = *km; else if (c == CD_ASKDEFAULTKEYMAP) *km = *AskKeyMapDefault(); else SetKeyMapDefault(km);
        Permit(); io->io_Actual = sizeof(*km); break;
    default: err = IOERR_NOCMD;
    }
    io->io_Error = err; if (!(io->io_Flags & IOF_QUICK)) ReplyMsg((APTR)io);
}
LONG c_abortio(register struct IOStdReq *io REG(a1), register struct Dev *d REG(a6))
{
    struct Con *u = (APTR)io->io_Unit; struct Node *n; LONG r = -1;
    if (u == (APTR)-1) return r;
    Forbid(); for (n = u->cu.cu_MP.mp_MsgList.lh_Head; n->ln_Succ; n = n->ln_Succ) if (n == (APTR)io) { Remove(n); io->io_Error = IOERR_ABORTED; ReplyMsg((APTR)io); r = 0; break; } Permit();
    return r;
}
