/* SPDX-License-Identifier: MPL-2.0 */
/* gelmap: which words of the structures 3.1's bob and animation calls write. To find out; gelcmp compares. gelmap list | masks | anim | draw */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <graphics/gels.h>
#include <graphics/view.h>
#include <proto/exec.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct GfxBase *GfxBase;
struct Library *LayersBase; static struct VSprite head, tail, v[8]; static struct Bob b[8]; static struct GelsInfo gi; static struct RastPort rp; static struct collTable ct; static struct AnimOb ao[3]; static struct AnimComp ac[8]; static struct DBufPacket db[8];
/* everything that is looked at, by name */
static struct Thing { const char *n; UBYTE *p; UWORD size; UBYTE old[128]; } th[48]; static int nt;
static void thing(const char *n, void *p, int size) { static char names[48][8]; strcpy(names[nt], n); th[nt].n = names[nt]; th[nt].p = p; th[nt].size = size; nt++; }
static void keep(void) { int i; for (i = 0; i < nt; i++) memcpy(th[i].old, th[i].p, th[i].size); }
static void val(ULONG x) { int i; if (!x) { printf("0"); return; } for (i = 0; i < nt; i++) if (x >= (ULONG)th[i].p && x < (ULONG)th[i].p + th[i].size) { printf("&%s", th[i].n); if (x != (ULONG)th[i].p) printf("+%ld", x - (ULONG)th[i].p); return; } printf("%lx", x); }
static void diff(const char *n) { int i, j; printf("%s:\n", n); for (i = 0; i < nt; i++) { int any = 0; for (j = 0; j < th[i].size; j += 2) if (memcmp(th[i].p + j, th[i].old + j, 2)) { if (!any++) printf("  %s:", th[i].n); if (j + 3 < th[i].size && *(ULONG *)(th[i].p + j) && ({ int k; for (k = 0; k < nt && !(*(ULONG *)(th[i].p + j) >= (ULONG)th[k].p && *(ULONG *)(th[i].p + j) < (ULONG)th[k].p + th[k].size); k++) ; k < nt; })) { printf(" %d=", j); val(*(ULONG *)(th[i].p + j)); j += 2; } else printf(" %d=%x", j, *(UWORD *)(th[i].p + j)); } if (any) printf("\n"); } keep(); }
static void all(void) { char n[8]; int i; nt = 0; thing("head", &head, sizeof(head)); thing("tail", &tail, sizeof(tail)); for (i = 0; i < 8; i++) { sprintf(n, "v%d", i); thing(n, &v[i], sizeof(v[0])); sprintf(n, "b%d", i); thing(n, &b[i], sizeof(b[0])); sprintf(n, "d%d", i); thing(n, &db[i], sizeof(db[0])); sprintf(n, "c%d", i); thing(n, &ac[i], sizeof(ac[0])); } for (i = 0; i < 3; i++) { sprintf(n, "o%d", i); thing(n, &ao[i], sizeof(ao[0])); } thing("gi", &gi, sizeof(gi)); thing("ct", &ct, sizeof(ct)); thing("rp", &rp, sizeof(rp)); }
static void order(const char *n) { struct VSprite *s; int i = 0; printf("%s:", n); for (s = &head; s && i++ < 12; s = s->NextVSprite) { printf(" "); val((ULONG)s); } printf(" back:"); i = 0; for (s = &tail; s && i++ < 12; s = s->PrevVSprite) { printf(" "); val((ULONG)s); } printf("\n"); }
static void start(void) { int i; memset(&head, 0x55, sizeof(head)); memset(&tail, 0x55, sizeof(tail)); memset(v, 0, sizeof(v)); memset(b, 0, sizeof(b)); memset(&gi, 0, sizeof(gi)); memset(&ct, 0x55, sizeof(ct)); gi.collHandler = &ct; InitRastPort(&rp); rp.GelsInfo = &gi; keep(); InitGels(&head, &tail, &gi); (void)i; }
static void list(void)
{
    int i; static const WORD p[8][2] = { { 5, 5 }, { 3, 9 }, { 5, 5 }, { 5, -4 }, { -7, 100 }, { 5, 5 }, { 200, 0 }, { 3, 9 } }; start(); diff("InitGels");
    for (i = 0; i < 3; i++) { memset(&v[i], i ? 0xff : 0x55, sizeof(v[0])); v[i].Y = p[i][0]; v[i].X = p[i][1]; } keep(); AddVSprite(&v[0], &rp); diff("AddVSprite v0"); AddVSprite(&v[1], &rp); diff("AddVSprite v1"); AddVSprite(&v[2], &rp); diff("AddVSprite v2 same place as v0"); order("list"); RemVSprite(&v[0]); diff("RemVSprite v0"); order("list");
    start(); for (i = 0; i < 8; i++) { v[i].Y = p[i][0]; v[i].X = p[i][1]; AddVSprite(&v[i], &rp); } order("added"); keep(); SortGList(&rp); diff("SortGList, was in order"); for (i = 0; i < 8; i++) v[i].Y = p[7 - i][0], v[i].X = p[7 - i][1]; SortGList(&rp); order("sorted anew"); for (i = 0; i < 8; i++) v[i].Y = v[i].X = 1; SortGList(&rp); order("all the same");
    start(); for (i = 0; i < 2; i++) { memset(&v[i], i ? 0xff : 0, sizeof(v[0])); memset(&b[i], i ? 0xff : 0, sizeof(b[0])); v[i].Y = 4 - i; v[i].X = 7; b[i].BobVSprite = &v[i]; v[i].VSBob = &b[i]; b[i].Before = b[i].After = NULL; } keep(); AddBob(&b[0], &rp); diff("AddBob b0"); AddBob(&b[1], &rp); diff("AddBob b1, all ones");
    keep(); for (i = 0; i < 18; i += 5) { SetCollision(i, (APTR)(0x1000 + i), &gi); printf("SetCollision %d ", i); diff(""); }
}
static UWORD *img, *cm, *bl;
static void masks(void)
{
    int k, i; for (k = 0; k < 6; k++) { static const WORD c[6][4] = { { 1, 4, 2, 1 }, { 1, 4, 2, 0 }, { 2, 3, 3, 0 }, { 3, 2, 1, 0 }, { 2, 3, 4, 1 }, { 2, 2, 0, 0 } }; memset(&v[0], 0, sizeof(v[0])); memset(&b[0], 0, sizeof(b[0])); v[0].Width = c[k][0]; v[0].Height = c[k][1]; v[0].Depth = c[k][2]; v[0].Flags = c[k][3]; v[0].ImageData = (WORD *)img; v[0].BorderLine = (WORD *)bl; v[0].CollMask = (WORD *)cm; if (!c[k][3]) { v[0].VSBob = &b[0]; b[0].BobVSprite = &v[0]; b[0].ImageShadow = (WORD *)cm; }
        for (i = 0; i < 64; i++) img[i] = 1 << (i * 5 & 15), cm[i] = bl[i] = 0xeeee; keep(); InitMasks(&v[0]); WaitBlit(); printf("w %d h %d d %d flags %d image:", c[k][0], c[k][1], c[k][2], c[k][3]); for (i = 0; i < 20; i++) printf(" %x", img[i]); printf("\n mask:"); for (i = 0; i < 14; i++) printf(" %x", cm[i]); printf(" border:"); for (i = 0; i < 5; i++) printf(" %x", bl[i]); diff(" structures"); }
}
static WORD __saveds oroutine(struct AnimOb *o) { printf("  [object routine o%ld y %d x %d clock %ld]\n", o - ao, o->AnY, o->AnX, o->Clock); return 0; }
static WORD __saveds croutine(struct AnimComp *c) { printf("  [component routine c%ld timer %d]\n", c - ac, c->Timer); return 0; }
static void ring(int bob)
{
    int i; memset(ao, 0, sizeof(ao)); memset(ac, 0, sizeof(ac)); start(); for (i = 0; i < 6; i++) { v[i].Width = 1 + i % 2; v[i].Height = 4; v[i].Depth = 2; b[i].BobVSprite = &v[i]; v[i].VSBob = &b[i]; b[i].BobComp = &ac[i]; b[i].Flags = BOBISCOMP; ac[i].AnimBob = &b[i]; ac[i].HeadOb = &ao[0]; ac[i].TimeSet = 2 + i; ac[i].YTrans = 10 * i; ac[i].XTrans = 20 * i; ac[i].AnimCRoutine = bob ? croutine : NULL; }
    /* two components: c0 with sequence c0 c1 c2, c3 with c3 c4; c5 by itself in o1 */
    ac[0].NextSeq = &ac[1]; ac[1].NextSeq = &ac[2]; ac[2].NextSeq = &ac[0]; ac[0].PrevSeq = &ac[2]; ac[1].PrevSeq = &ac[0]; ac[2].PrevSeq = &ac[1]; ac[3].NextSeq = &ac[4]; ac[4].NextSeq = &ac[3]; ac[3].PrevSeq = &ac[4]; ac[4].PrevSeq = &ac[3]; ac[0].NextComp = &ac[3]; ac[3].PrevComp = &ac[0]; ac[5].NextSeq = ac[5].PrevSeq = &ac[5]; ac[5].HeadOb = &ao[1]; ac[1].Flags = RINGTRIGGER;
    ao[0].HeadComp = &ac[0]; ao[1].HeadComp = &ac[5]; ao[0].AnY = 100 << ANFRACSIZE; ao[0].AnX = 50 << ANFRACSIZE; ao[0].YVel = 70; ao[0].XVel = -33; ao[0].YAccel = 5; ao[0].XAccel = 1; ao[0].RingYTrans = 64; ao[0].RingXTrans = 130; ao[1].AnY = -65; ao[1].AnX = 31; ao[0].AnimORoutine = bob ? oroutine : NULL; ao[1].YVel = -1; keep();
}
static void anim(void)
{
    struct AnimOb *key = NULL; int i; LONG m, f; ring(1); AddAnimOb(&ao[0], &key, &rp); diff("AddAnimOb o0"); printf("key "); val((ULONG)key); printf("\n"); AddAnimOb(&ao[1], &key, &rp); diff("AddAnimOb o1"); printf("key "); val((ULONG)key); printf("\n"); order("list"); for (i = 0; i < 7; i++) { printf("Animate %d\n", i); Animate(&key, &rp); diff(""); } order("list");
    for (i = 0; i < 2; i++) { ring(0); m = AvailMem(MEMF_CHIP); f = AvailMem(MEMF_FAST); printf("GetGBuffers db %d: %d", i, GetGBuffers(&ao[0], &rp, i)); printf(" chip %ld fast %ld\n", m - AvailMem(MEMF_CHIP), f - AvailMem(MEMF_FAST)); diff(""); { struct DBufPacket *d = b[0].DBuffer; if (i && d) printf("packet %d %d %lx %lx\n", d->BufY, d->BufX, d->BufPath, d->BufBuffer); } FreeGBuffers(&ao[0], &rp, i); diff("FreeGBuffers"); printf(" left chip %ld fast %ld\n", m - AvailMem(MEMF_CHIP), f - AvailMem(MEMF_FAST)); }
}
static struct BitMap bm; static UBYTE *pm; static UWORD nl[8], *lc[8]; 
static void look(void) { int x, y, p; for (y = 0; y < 12; y++) { printf("   "); for (x = 0; x < 64; x++) { int c = 0; for (p = 0; p < 2; p++) if (bm.Planes[p][y * 8 + (x >> 3)] & 128 >> (x & 7)) c |= 1 << p; putchar(".123"[c]); } printf("\n"); } }
static void draw(void)
{
    static struct ViewPort vp; int i, t; for (t = 0; t < 2; t++) { InitVPort(&vp); start(); InitBitMap(&bm, 2, 64, 12); for (i = 0; i < 2; i++) bm.Planes[i] = pm + 96 * i; memset(pm, 0, 192); rp.BitMap = &bm; gi.sprRsrvd = 0; gi.nextLine = (WORD *)nl; gi.lastColor = (WORD **)lc; gi.topmost = 0; gi.leftmost = 0; gi.rightmost = 63; gi.bottommost = 11; for (i = 0; i < 48; i++) pm[i] = 0x11;
        for (i = 0; i < 3; i++) { int k; UWORD *q = img + 16 * i; for (k = 0; k < 4; k++) q[k] = 0xff00, q[4 + k] = i & 1 ? 0xf000 : 0x0ff0, q[8 + k] = 0xfff0; v[i].Width = 1; v[i].Height = 4; v[i].Depth = 2; v[i].Flags = SAVEBACK | OVERLAY; v[i].ImageData = (WORD *)q; v[i].PlanePick = 3; v[i].Y = 2 + 2 * i; v[i].X = 5 + 9 * i; b[i].ImageShadow = v[i].CollMask = (WORD *)(q + 8); b[i].SaveBuffer = (WORD *)(cm + 32 * i); b[i].BobVSprite = &v[i]; v[i].VSBob = &b[i]; if (t) { b[i].DBuffer = &db[i]; memset(&db[i], 0, sizeof(db[0])); db[i].BufBuffer = (WORD *)(bl + 32 * i); } }
        b[0].After = &b[2]; b[2].Before = &b[0]; for (i = 0; i < 3; i++) AddBob(&b[i], &rp); keep(); SortGList(&rp); diff("sorted"); look(); for (i = 0; i < 3; i++) { DrawGList(&rp, &vp); WaitBlit(); diff("DrawGList"); if (i < 2) look(); v[1].X += 3; if (i == 1) b[1].Flags |= BOBSAWAY; SortGList(&rp); diff("sorted"); } look(); RemIBob(&b[0], &rp, &vp); WaitBlit(); diff("RemIBob b0"); look(); }
}
/* one bob over 0 and over 1: what each plane becomes under 0 and 1 of the picture and the mask */
static void rule(void)
{
    static struct ViewPort vp; int f, pick, bg, on, x, p; InitVPort(&vp); for (f = 0; f < 2; f++) for (pick = 1; pick < 3; pick++) for (on = 0; on < 2; on++) { printf("overlay %d pick %d on %d:", f, pick, on); for (bg = 0; bg < 2; bg++) { start(); InitBitMap(&bm, 2, 64, 12); for (p = 0; p < 2; p++) bm.Planes[p] = pm + 96 * p; memset(pm, bg ? 255 : 0, 192); rp.BitMap = &bm; gi.rightmost = 63; gi.bottommost = 11; img[0] = 0xff00; img[1] = 0xf0f0; v[0].Width = 1; v[0].Height = 1; v[0].Depth = 1; v[0].Flags = f ? OVERLAY : 0; v[0].ImageData = (WORD *)img; b[0].ImageShadow = v[0].CollMask = (WORD *)img + 1; v[0].PlanePick = pick; v[0].PlaneOnOff = on ? 3 : 0; b[0].BobVSprite = &v[0]; v[0].VSBob = &b[0]; AddBob(&b[0], &rp); SortGList(&rp); DrawGList(&rp, &vp); WaitBlit();
        printf("  over %d:", bg); for (p = 0; p < 2; p++) { printf(" "); for (x = 0; x < 4; x++) printf("%d", pm[96 * p + x / 2] >> (7 - 4 * (x & 1)) & 1); } } printf("   (picture mask 11 10 01 00)\n"); }
}
/* wider ones: which pixels of the plane that is not in the picture change */
static void wide(void)
{
    static struct ViewPort vp; int f, x, y, k, w; InitVPort(&vp); for (w = 1; w < 4; w++) for (f = 0; f < 2; f++) for (k = 0; k < 2; k++) { start(); InitBitMap(&bm, 2, 64, 12); for (x = 0; x < 2; x++) bm.Planes[x] = pm + 96 * x; memset(pm, 0, 192); rp.BitMap = &bm; gi.rightmost = 63; gi.bottommost = 11; for (x = 0; x < 12; x++) img[x] = 0, img[20 + x] = 0x8000 >> x | 1; v[0].X = k * 5; v[0].Width = w; v[0].Height = 3; v[0].Depth = 1; v[0].Flags = f ? OVERLAY : 0; v[0].ImageData = (WORD *)img; b[0].ImageShadow = v[0].CollMask = (WORD *)img + 20; v[0].PlanePick = 1; v[0].PlaneOnOff = 2; b[0].BobVSprite = &v[0]; v[0].VSBob = &b[0]; AddBob(&b[0], &rp); SortGList(&rp); DrawGList(&rp, &vp); WaitBlit(); printf("width %d overlay %d x %d\n", w, f, 5 * k); for (y = 0; y < 4; y++) { printf("  "); for (x = 0; x < 64; x++) putchar(".1"[pm[96 + y * 8 + x / 8] >> (7 - (x & 7)) & 1]); printf("\n"); } }
}
static int seen; static LONG __saveds hit(struct VSprite *a, struct VSprite *b_) { seen++; return 0; }
/* a full one and one with a single pixel: for which distances 3.1 sees them touch */
static void collide(void)
{
    int w, u, dx, col, i, which; for (which = 0; which < 2; which++) for (w = 1; w < 3; w++) for (u = 1; u < 4; u++) { printf("full %s %d wide, other %d wide:", which ? "lower" : "upper", which ? u : w, which ? w : u); for (col = 0; col < 16 * (which ? w : u); col += 5) { int lo = 999, hi = -999, n = 0; for (dx = -60; dx <= 60; dx++) { start(); for (i = 0; i < 16; i++) SetCollision(i, (APTR)hit, &gi); ct.collPtrs[0] = NULL; for (i = 0; i < 8; i++) img[i] = which ? 0 : -1, img[20 + i] = which ? -1 : 0; img[(which ? 0 : 20) + col / 16] = 0x8000 >> (col & 15); for (i = 0; i < 2; i++) { v[i].Y = 5 + i; v[i].X = 100 + i * dx; v[i].Width = i ? u : w; v[i].Height = 2 - i; v[i].HitMask = v[i].MeMask = 2; v[i].CollMask = v[i].BorderLine = (WORD *)img + 20 * i; AddVSprite(&v[i], &rp); }
        if (!which) img[0] = img[1] = img[2] = img[3] = -1; else { img[w] = img[0]; img[w + (col >> 4)] = 0x8000 >> (col & 15); if (col >> 4 || w > 1) img[w + !(col >> 4)] = 0; } seen = 0; DoCollision(&rp); if (seen) { n++; if (dx < lo) lo = dx; if (dx > hi) hi = dx; } } printf(" %d: %d..%d(%d)", col, lo, hi, n); } printf("\n"); }
}
/* where 3.1 marks a bob of 16x3 as gone: plain picture 320x64, layers at 40,10-139,39, scrolled, and other limits in GelsInfo */
static BOOL gone(struct ViewPort *vp, struct RastPort *r, int x, int y) { BOOL g; memset(&v[0], 0, sizeof(v[0])); memset(&b[0], 0, sizeof(b[0])); InitGels(&head, &tail, &gi); v[0].Width = 1; v[0].Height = 3; v[0].Depth = 1; v[0].ImageData = (WORD *)img; v[0].CollMask = b[0].ImageShadow = (WORD *)img + 20; v[0].PlanePick = 1; v[0].Flags = OVERLAY; v[0].X = x; v[0].Y = y; b[0].BobVSprite = &v[0]; v[0].VSBob = &b[0]; AddBob(&b[0], r); SortGList(r); DrawGList(r, vp); g = v[0].Flags & GELGONE ? TRUE : FALSE; return g; }
static void limits(void)
{
    static struct ViewPort vp; static struct BitMap big; struct RastPort plain; struct Layer_Info *li = NewLayerInfo(); int k, i; InitVPort(&vp); start(); memset(img, 0, 100);
    for (k = 0; k < 6; k++) { struct Layer *l = NULL; struct RastPort *r; int lo[2], hi[2]; InitBitMap(&big, 1, 320, 64); big.Planes[0] = AllocMem(40 * 200, MEMF_CHIP | MEMF_CLEAR); big.Planes[0] += 40 * 60; InitRastPort(&plain); plain.BitMap = &big; r = &plain; if (k >= 2) { l = CreateUpfrontLayer(li, &big, 40, 10, 139, 39, LAYERSIMPLE, NULL); r = l->rp; } if (k == 4) { l->Scroll_X = 30; l->Scroll_Y = 7; }
        gi.leftmost = gi.topmost = 0; gi.rightmost = 319; gi.bottommost = 63; if (k & 1) gi.leftmost = 20, gi.rightmost = 70, gi.topmost = 5, gi.bottommost = 22; if (k == 5) l->Scroll_X = 30, l->Scroll_Y = 7; r->GelsInfo = &gi;
        for (i = 0; i < 2; i++) { int q, first = 9999, last = -9999; for (q = -40; q < (i ? 90 : 360); q++) if (!gone(&vp, r, i ? 12 : q, i ? q : 12)) { if (q < first) first = q; if (q > last) last = q; } lo[i] = first; hi[i] = last; }
        WaitBlit(); printf("%s limits %d-%d %d-%d scroll %d: drawn x %d..%d y %d..%d\n", k >= 2 ? "layer" : "plain", gi.leftmost, gi.rightmost, gi.topmost, gi.bottommost, l ? l->Scroll_X : 0, lo[0], hi[0], lo[1], hi[1]); if (l) DeleteLayer(0, l); FreeMem(big.Planes[0] - 40 * 60, 8000); }
    DisposeLayerInfo(li);
}
int main(int c, char **a)
{
    setvbuf(stdout, NULL, _IONBF, 0); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39); img = AllocMem(4000, MEMF_CHIP | MEMF_CLEAR); pm = AllocMem(400, MEMF_CHIP | MEMF_CLEAR); cm = img + 200; bl = img + 400; all();
    if (c > 1) { if (*a[1] == 'l') list(); else if (*a[1] == 'm') masks(); else if (*a[1] == 'a') anim(); else if (*a[1] == 'r') rule(); else if (*a[1] == 'w') wide(); else if (*a[1] == 'e') limits(); else if (*a[1] == 'c') collide(); else draw(); } FreeMem(img, 4000); FreeMem(pm, 400); printf("ended\n"); return 0;
}
