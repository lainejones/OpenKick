/* SPDX-License-Identifier: MPL-2.0 */
/* 3.1's graphics.library and a copy of it with our calls */
#include "../src/graphics/calls.h"
#define X(n, o) extern void g_##n(void);
CALLS
#undef X
static const struct { const char *name; WORD off; void (*f)(void); } calls[] = {
#define X(n, o) { #n, o, g_##n },
    CALLS { 0 } };
#undef X
struct GfxBase *rom, *ours; void romown(void), romdisown(void);
__asm(".text\n .even\n_romown: move.l a6,-(sp)\n move.l _rom,a6\n jsr a6@(-0x1c8)\n move.l (sp)+,a6\n rts\n_romdisown: move.l a6,-(sp)\n move.l _rom,a6\n jsr a6@(-0x1ce)\n move.l (sp)+,a6\n rts");
/* TRUE before copy(): what a program may leave in the upper halves of 16 bit arguments is garbage */
static BOOL dirty;
static void *garbage(const char *name, void *f)
{
    static const struct { const char *n; WORD regs; } w[] = { { "BltBitMap", 6 }, { "BltTemplate", 6 }, { "ClipBlit", 6 }, { "BltBitMapRastPort", 6 }, { "BltMaskBitMapRastPort", 6 }, { "ScrollRaster", 6 }, { "ScrollRasterBF", 6 }, { "BltPattern", 4 }, { "RectFill", 4 }, { "EraseRect", 4 }, { "DrawEllipse", 4 }, { "AreaEllipse", 4 }, { "Draw", 2 }, { "AreaMove", 2 }, { "AreaDraw", 2 }, { "Flood", 2 }, { "PolyDraw", 1 }, { "Text", 1 }, { "TextLength", 1 }, { "TextExtent", 1 }, { "TextFit", 4 }, { "ReadPixel", 2 }, { "WritePixel", 2 }, { "ReadPixelLine8", 3 }, { "WritePixelLine8", 3 }, { "ReadPixelArray8", 4 }, { "WritePixelArray8", 4 } }; int i, r; UWORD *m, *p;
    for (i = 0; i < 27; i++) if (!strcmp(w[i].n, name)) { if (!(m = p = AllocMem(80, MEMF_PUBLIC))) return f; *p++ = 0x48e7; *p++ = 0x3c00; for (r = 0; r < w[i].regs; r++) { *p++ = 0x4840 + r; *p++ = 0x303c + (r << 9); *p++ = 0x5a31 * (r + 1); *p++ = 0x4840 + r; } *p++ = 0x4eb9; *(APTR *)p = f; p += 2; *p++ = 0x4cdf; *p++ = 0x003c; *p++ = 0x4e75; return m; }
    return f;
}
static struct GfxBase *copy(void)
{
    UBYTE *m = AllocMem(rom->LibNode.lib_NegSize + rom->LibNode.lib_PosSize, MEMF_PUBLIC); struct GfxBase *b = (struct GfxBase *)(m + rom->LibNode.lib_NegSize); int i;
    CopyMem((UBYTE *)rom - rom->LibNode.lib_NegSize, m, rom->LibNode.lib_NegSize + rom->LibNode.lib_PosSize);
    for (i = 0; calls[i].name; i++) if (!TOGETHER(calls[i].off)) *(APTR *)((UBYTE *)b - calls[i].off + 2) = dirty ? garbage(calls[i].name, calls[i].f) : (void *)calls[i].f;
    *(UWORD *)((UBYTE *)b - 0x1c8) = *(UWORD *)((UBYTE *)b - 0x1ce) = 0x4ef9; *(APTR *)((UBYTE *)b - 0x1c8 + 2) = romown; *(APTR *)((UBYTE *)b - 0x1ce + 2) = romdisown;
    /* nodes of ours are laid out differently: a table of our own */
    { static LONG table[8]; b->hash_table = table; }
    CacheClearU(); return b;
}
/* our frame interrupt for the copy, whose waiting tasks the ROM does not know */
void g_frame(struct GfxBase *g); void ourframe(void); static struct Interrupt frameint;
__asm(".text\n .even\n_ourframe: movem.l d2-d7/a2-a6,-(sp)\n move.l a1,-(sp)\n jsr _g_frame\n addq.l #4,sp\n movem.l (sp)+,d2-d7/a2-a6\n moveq #0,d0\n rts");
static void frames(BOOL on)
{
    if (on) { Disable(); ours->TOF_WaitQ.lh_Head = (struct Node *)&ours->TOF_WaitQ.lh_Tail; ours->TOF_WaitQ.lh_Tail = NULL; ours->TOF_WaitQ.lh_TailPred = (struct Node *)&ours->TOF_WaitQ.lh_Head; ours->DBList = NULL; Enable(); frameint.is_Node.ln_Type = NT_INTERRUPT; frameint.is_Node.ln_Name = "our frames"; frameint.is_Data = ours; frameint.is_Code = (void (*)())ourframe; AddIntServer(5, &frameint); } else RemIntServer(5, &frameint);
}
