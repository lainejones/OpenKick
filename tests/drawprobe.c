/* SPDX-License-Identifier: MPL-2.0 */
/* drawprobe: what the ROM's BltMaskBitMapRastPort makes of each minterm, and which pixels lines with a pattern change in COMPLEMENT. Run it on two ROMs and compare the texts */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxmacros.h>
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
static ULONG seed = 1; static int rnd(int n) { seed = seed * 1103515245 + 12345; return (seed >> 16 & 0x7fff) % n; }
static struct RastPort own; static struct BitMap bm; static UBYTE *mem;
static struct RastPort copy; static struct BitMap cb; static UBYTE *cm;
static void look(struct RastPort *rp, int w, int h, const char *t)      /* what is there, as a checksum; the hidden parts too */
{
    int i; ULONG c = 0; ClipBlit(rp, 0, 0, &copy, 0, 0, w, h, 0xc0); WaitBlit(); for (i = 0; i < 28 * h; i += 4) c = (c << 1 | c >> 31) + *(ULONG *)(cm + i); printf("%s %08lx\n", t, (unsigned long)c);
}
int main(void)
{
    struct NewWindow nw = { 0, 20, 200, 100, 0, 1, 0, WFLG_SMART_REFRESH | WFLG_BORDERLESS | WFLG_GIMMEZEROZERO, 0, 0, 0, 0, 0, 0, 0, 0, 0, WBENCHSCREEN }, top = { 60, 40, 60, 30, 0, 1, 0, WFLG_SMART_REFRESH | WFLG_BORDERLESS, 0, 0, 0, 0, 0, 0, 0, 0, 0, WBENCHSCREEN };
    static const UWORD pats[] = { 0xffff, 0xf0f0, 0xaaaa, 0x7fff, 0xfffe, 0x00ff, 0x8000, 0x0001, 0 }; struct Window *win, *over = 0; int t, i, k, p, m, f, x, y; char s[80];
    mem = AllocMem(8000, MEMF_CHIP | MEMF_CLEAR); InitBitMap(&bm, 1, 320, 100); bm.Planes[0] = mem; InitRastPort(&own); own.BitMap = &bm; cm = AllocMem(4000, MEMF_CHIP | MEMF_CLEAR); InitBitMap(&cb, 1, 224, 80); cb.Planes[0] = cm; InitRastPort(&copy); copy.BitMap = &cb;
    for (t = 0; t < 256; t++) { struct BitMap src; UBYTE *mask = mem + 5000, *d = mem; int inter; for (inter = 0; inter < 2; inter++) {
        InitBitMap(&src, 1, 16, 1); src.Planes[0] = mem + 6000; if (inter) src.Planes[0] = 0; memset(mem, 0x55, 80); mask[0] = 0x0f; mask[1] = 0; mem[6000] = 0x33; mem[6001] = 0;
        BltMaskBitMapRastPort(&src, 0, 0, &own, 0, 0, 8, 1, t, (APTR)mask); WaitBlit(); printf("%s%02x:%02x %02x", inter ? ", source 0 " : "minterm ", t, d[0], d[1]); } printf("\n"); }
    win = OpenWindow(&nw); for (k = 0; k < 3; k++) { struct RastPort *rp = k ? win->RPort : &own; if (k == 2) over = OpenWindow(&top);
        for (m = 0; m < 8; m++) for (p = 0; p < 9; p++) for (f = 0; f < 6; f++) {
            SetDrMd(rp, JAM1); SetAPen(rp, 0); SetAfPt(rp, 0, 0); RectFill(rp, 0, 0, 199, 79); SetAPen(rp, 1); SetBPen(rp, 0); SetDrMd(rp, m); SetDrPt(rp, pats[p]); Move(rp, 20, 10);
            if (f == 1) rp->Flags &= ~FRST_DOT; if (f == 2) rp->Flags |= ONE_DOT; else rp->Flags &= ~ONE_DOT; if (f == 3) rp->linpatcnt = 7;
            if (f == 4) { static WORD q[] = { 57, 10, 57, 45, 20, 45, 20, 10 }; PolyDraw(rp, 4, q); } else if (f == 5) { seed = 7; for (i = 0; i < 12; i++) { x = rnd(180); y = rnd(70); Draw(rp, x, y); } } else { Draw(rp, 57, 23); Draw(rp, 40, 60); Draw(rp, 40, 60); Draw(rp, 100, 60); Draw(rp, 20, 10); }
            sprintf(s, "%s mode %d pattern %04x how %d flags %x count %d:", k == 2 ? "covered" : k ? "window" : "bitmap", m, pats[p], f, rp->Flags & 3, rp->linpatcnt); look(rp, 200, 80, s); }
        /* the first pixel, the corners */
        for (m = 2; m < 7; m += 4) for (p = 0; p < 9; p++) for (f = 0; f < 2; f++) { SetDrMd(rp, JAM1); SetAPen(rp, 0); RectFill(rp, 0, 0, 199, 79); SetAPen(rp, 1); SetDrMd(rp, m); SetDrPt(rp, pats[p]); Move(rp, 2, 2); if (f) rp->Flags &= ~FRST_DOT; Draw(rp, 9, 2); Draw(rp, 9, 9); Draw(rp, 9, 9); Draw(rp, 25, 9); WaitBlit(); printf("k%d mode %d minterm %02x %04x f%d:", k, m, rp->minterms[0], pats[p], f); for (x = 2; x < 26; x++) printf("%c", ReadPixel(rp, x, 2) ? '1' : '.'); printf(" "); for (y = 2; y < 10; y++) printf("%c", ReadPixel(rp, 9, y) ? '1' : '.'); printf(" "); for (x = 9; x < 26; x++) printf("%c", ReadPixel(rp, x, 9) ? '1' : '.'); printf("\n"); }
    }
    if (over) CloseWindow(over); CloseWindow(win); FreeMem(mem, 8000); FreeMem(cm, 4000); printf("\nended\n"); return 0;
}
