/* SPDX-License-Identifier: MPL-2.0 */
/* imgdepth: what DrawImage() asks graphics.library for: the bitmap it makes of an image, for every kind of PlanePick and PlaneOnOff, target depths 1 to 8, and the pixels that come out. Run on both ROMs: tests/one. NewIcons and others patch these calls and count on 3.1's depths */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <stdio.h>
#include <string.h>
#define N 4
static char log[2000], *at; static APTR old[N]; static struct Task *me; static UWORD *data;
static int plane(APTR p) { return !p ? 0 : p == (APTR)-1 ? 'F' : '1' + (int)((UBYTE *)p - (UBYTE *)data) / 8; }
void bef(ULONG w, ULONG *r)
{
    struct BitMap *b; int i, n; if (FindTask(NULL) != me || at - log > 1800) return;
    if (w == 2) { struct RastPort *rp = (struct RastPort *)r[9]; at += sprintf(at, " RectFill %d,%d-%d,%d pen %d mask %x", (WORD)r[0], (WORD)r[1], (WORD)r[2], (WORD)r[3], rp->FgPen, rp->Mask); return; }
    b = (struct BitMap *)r[8]; at += sprintf(at, " %s %d,%d %d,%d %dx%d %lx", w == 0 ? "BltBitMap" : w == 1 ? "RastPort" : "Mask", (WORD)r[0], (WORD)r[1], (WORD)r[2], (WORD)r[3], (WORD)r[4], (WORD)r[5], r[6] & 255); if (w == 0) at += sprintf(at, " to"); else at += sprintf(at, " mask %x", ((struct RastPort *)r[9])->Mask);
    at += sprintf(at, " [%d rows %d fl %x dep %d:", b->BytesPerRow, b->Rows, b->Flags, b->Depth); for (i = 0; i < b->Depth && i < 8; i++) { n = plane(b->Planes[i]); *at++ = ' '; *at++ = n ? n : '0'; } *at++ = ']'; *at = 0;
}
#define S(n) "_t" #n ": movem.l d0-d7/a0-a6,-(sp)\n move.l sp,-(sp)\n pea " #n ".w\n jsr _bef\n addq.l #8,sp\n movem.l (sp)+,d0-d7/a0-a6\n move.l _old+4*" #n ",-(sp)\n rts\n"
__asm(".text\n" S(0) S(1) S(2) S(3));
extern void t0(), t1(), t2(), t3();
int main(void)
{
    static const WORD fn[N] = { 30, 606, 306, 636 }; static void (*const f[N])() = { t0, t1, t2, t3 }; struct Image im; struct RastPort rp; struct BitMap *bm; int i, d, pass, p, on, x, y; static const UBYTE dep[] = { 1, 2, 3, 4, 8 };
    me = FindTask(NULL); data = AllocMem(64, MEMF_CHIP); for (i = 0; i < 32; i++) data[i] = 0x1357 * (i + 3) ^ (i << 9);
    for (d = 0; d < 5; d++) {
        bm = AllocBitMap(32, 8, dep[d], BMF_CLEAR, NULL); InitRastPort(&rp); rp.BitMap = bm; printf("target %d deep\n", dep[d]);
        for (pass = 0; pass < 4; pass++) for (i = 0; i < 28; i++) {
            static const UBYTE pick[28] = { 1, 2, 3, 3, 3, 3, 4, 5, 6, 7, 7, 8, 15, 15, 0, 0, 0, 128, 255, 129, 3, 3, 1, 1, 2, 9, 12, 48 }, onoff[28] = { 0, 0, 0, 4, 8, 255, 0, 2, 1, 0, 8, 7, 0, 16, 0, 5, 255, 1, 0, 0, 1, 128, 2, 254, 1, 6, 3, 15 };
            p = pick[i]; on = onoff[i]; memset(&im, 0, sizeof im); im.LeftEdge = 2; im.TopEdge = 1; im.Width = 19; im.Height = 2; im.Depth = pass == 0 ? 2 : pass == 1 ? 4 : pass == 2 ? 8 : 1; im.ImageData = data; im.PlanePick = p; im.PlaneOnOff = on;
            SetRast(&rp, pass & 1 ? 5 : 0); at = log; log[0] = 0;
            Forbid(); for (x = 0; x < N; x++) old[x] = SetFunction((struct Library *)GfxBase, -fn[x], (APTR)f[x]); CacheClearU(); Permit();
            DrawImage(&rp, &im, 3, 1); WaitBlit();
            Forbid(); for (x = 0; x < N; x++) SetFunction((struct Library *)GfxBase, -fn[x], old[x]); CacheClearU(); Permit();
            { ULONG s = 0; for (y = 0; y < 8; y++) for (x = 0; x < 32; x++) s = s * 7 + ReadPixel(&rp, x, y); printf(" depth %d pick %02x on %02x:%s = %lx\n", im.Depth, p, on, log, s); }
        }
        WaitBlit(); FreeBitMap(bm);
    }
    FreeMem(data, 64); return 0;
}
