/* SPDX-License-Identifier: MPL-2.0 */
/* what the blitter calls (blit.c) and the drawing calls (draw.c) have in common */
#define hw ((volatile struct Custom *)0xdff000)
#define WAIT { (void)hw->dmaconr; if (hw->dmaconr & 0x4000) WaitBlit(); }      /* read twice: the first look can come too early */
typedef struct Rectangle Rect;
struct Job {
    UBYTE *d, *s;                               /* the first row; s 0: b instead */
    LONG dmod, smod;                            /* from row to row */
    UWORD dx, sx; ULONG w, h;                   /* pixels */
    UWORD a, b; UBYTE term, down, tied;         /* tied: the direction (down: from the end) must be as given */
    UBYTE ready;                                /* put 0 here when something else than d, s, a, b, term has changed. The rest belongs to run(): what is the same for all planes */
    UBYTE k, back, b1; UWORD con0, n, size; LONG dp, sp; ULONG rows;
};
#define ROW(y, b) ((LONG)(WORD)(y) * (WORD)(b))
void run(register struct GfxBase *GfxBase R(a6), register struct Job *j R(a0));

/* the parts of a rectangle of a RastPort, one after the other: where they are, and what to add to get to the bitmap's coordinates. begin() locks the layer. all: in the RastPort's coordinates */
struct Walk { struct Layer *l; struct ClipRect *c; Rect all; WORD ox, oy; UBYTE super, once; };
struct Part { Rect r; struct BitMap *bm; LONG x, y; WORD end; };         /* end: the last column that the piece has */
BOOL cut(register Rect *t R(a0), register const Rect *a R(a1), register const Rect *b R(d0));
void begin(register struct Walk *w R(a0), register struct RastPort *rp R(a1));
void end(register struct Walk *w R(a0));
BOOL part(register struct Walk *w R(a0), register struct RastPort *rp R(a1), register struct Part *p R(d0));
BOOL solid(register struct GfxBase *GfxBase R(a6), register const struct Part *p R(a0), register UBYTE todo R(d0), register const UBYTE *t R(a1));
#define planes(b) ((b)->Depth > 8 ? 8 : (b)->Depth)
void t_plane(const UBYTE *s, LONG smod, LONG sx, UBYTE *d, LONG dmod, LONG dx, LONG w, LONG h, UBYTE how);        /* text.c: pixels of one plane, by the processor; how 3 copies */
/* From x, y in max steps along the longer way (draw.c). blitfast.S knows where everything is */
struct Line { WORD x, y; UWORD max, min, first; BYTE sx, sy; UBYTE steep, dots, cnt; UWORD pat; };     /* first: this step is the first one to draw. cnt: the bit of pat for step 0 */
void steps(register const struct Line *l R(a0), register const struct Part *p R(a1), register LONG from R(d0), register LONG to R(d1), register LONG todo R(d2), register const UBYTE *terms R(a2), register struct GfxBase *GfxBase R(a6));
void dots(register const struct Part *p R(a0), register const UBYTE *t R(a1), register LONG x R(d0), register LONG X R(d1), register LONG y R(d2), register LONG Y R(d3), register LONG todo R(d4));
BOOL side(register const struct Part *p R(a0), register const UBYTE *t R(a1), register LONG x R(d0), register LONG y R(d1), register LONG X R(d2), register LONG Y R(d3), register LONG line R(d4), register struct GfxBase *GfxBase R(a6));
