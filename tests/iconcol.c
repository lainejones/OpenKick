/* SPDX-License-Identifier: MPL-2.0 */
/* iconcol DRAWER OUT - reads every icon of the drawer the way 3.1's Workbench does (-42 GetIcon) on Workbench's screen and writes the pixels to OUT;
   saves it (-48 PutIcon) to T:, reads that again and saves once more. icontest2.py compares all that with tools/iconref.py. Also: does all memory come back? */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <graphics/view.h>
#include <intuition/intuition.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
void call(APTR base, LONG lvo, ULONG *r);
static struct Library *icon; static struct Screen *scr;
struct Own { struct DiskObject d; struct FreeList f; };
static void newlist(struct List *l) { l->lh_Head = (struct Node *)&l->lh_Tail; l->lh_Tail = NULL; l->lh_TailPred = (struct Node *)&l->lh_Head; }
static LONG go(LONG lvo, APTR a0, APTR a1, APTR a2) { ULONG r[16]; memset(r, 0, sizeof(r)); r[8] = (ULONG)a0; r[9] = (ULONG)a1; r[10] = (ULONG)a2; call(icon, lvo, r); return r[0]; }
static LONG get(const char *n, struct Own *o) { memset(o, 0, sizeof(*o)); newlist(&o->f.fl_MemList); return go(-42, (APTR)n, &o->d, &o->f); }
static void drop(struct Own *o) { go(-54, &o->f, 0, 0); }

static void picture(FILE *f, struct Image *i)
{
    ULONG col[3 * 256], row, plane; int x, y, k; ULONG n = 0;
    if (!i || !i->ImageData) { fwrite(&n, 4, 1, f); return; }
    n = ((ULONG)i->Width << 16) | i->Height; fwrite(&n, 4, 1, f);
    n = ((ULONG)i->Depth << 16) | (i->NextImage || i->LeftEdge || i->TopEdge || i->PlaneOnOff || i->PlanePick != (1 << i->Depth) - 1 || !(TypeOfMem(i->ImageData) & MEMF_CHIP)); fwrite(&n, 4, 1, f);
    GetRGB32(scr->ViewPort.ColorMap, 0, 1 << i->Depth, col);
    row = ((i->Width + 15) >> 4) * 2; plane = row * i->Height;
    for (y = 0; y < i->Height; y++) for (x = 0; x < i->Width; x++) {
        int p = 0; UBYTE c[4];
        for (k = 0; k < i->Depth; k++) if (((UBYTE *)i->ImageData)[k * plane + y * row + (x >> 3)] & (0x80 >> (x & 7))) p |= 1 << k;
        c[0] = p; c[1] = col[p * 3] >> 24; c[2] = col[p * 3 + 1] >> 24; c[3] = col[p * 3 + 2] >> 24; fwrite(c, 4, 1, f);
    }
}

int main(int argc, char **argv)
{
    static struct FileInfoBlock fib __attribute__((aligned(4))); BPTR l; FILE *f; char p[200], q[200]; static struct Own o; ULONG free0 = 0; int n = 0; struct DateStamp a, b; LONG ticks = 0, r;
    icon = OpenLibrary("icon.library", 0); scr = LockPubScreen(NULL);
    if (!icon || !scr || !(l = Lock(argv[1], SHARED_LOCK)) || !(f = fopen(argv[2], "wb"))) { puts("cannot"); return 20; }
    printf("icon.library %d.%d, screen depth %ld\n", icon->lib_Version, icon->lib_Revision, GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH)); fflush(stdout);
    Examine(l, &fib);
    while (ExNext(l, &fib)) {
        int len = strlen(fib.fib_FileName);
        if (len < 6 || strcmp(fib.fib_FileName + len - 5, ".info")) continue;
        sprintf(p, "%s%s", argv[1], fib.fib_FileName); p[strlen(p) - 5] = 0;
        DateStamp(&a); r = get(p, &o); DateStamp(&b); ticks += (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick;
        if (argc > 3) { printf("%s %ld\n", p, (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick); fflush(stdout); }
        fprintf(f, "%-32.32s", fib.fib_FileName); fwrite(&r, 4, 1, f);
        if (r) {
            picture(f, o.d.do_Gadget.GadgetRender); picture(f, o.d.do_Gadget.SelectRender);
            o.d.do_CurrentX = 77; o.d.do_CurrentY = 88;                 /* what a snapshot changes */
            sprintf(q, "Test:saved/%.25s", fib.fib_FileName); q[strlen(q) - 5] = 0; r = go(-48, q, &o.d, 0); fwrite(&r, 4, 1, f);
        }
        drop(&o);
        if (r) {
            r = get(q, &o); fwrite(&r, 4, 1, f);
            if (r) { picture(f, o.d.do_Gadget.GadgetRender); picture(f, o.d.do_Gadget.SelectRender); }
            drop(&o);
        }
        if (++n == 1) free0 = AvailMem(0);
    }
    printf("%d icons, %ld ticks reading, memory lost since the first: %ld\n", n, ticks, free0 - AvailMem(0));
    fclose(f); UnLock(l); UnlockPubScreen(NULL, scr); CloseLibrary(icon);
    puts("ended");
    return 0;
}
