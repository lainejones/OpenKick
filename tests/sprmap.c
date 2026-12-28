/* SPDX-License-Identifier: MPL-2.0 */
/* sprites and the GfxNew family: everything they change, for comparing 3.1 (sprmap) and ours (sprcmp). sprmap simple|ext|data|nodes FROM TO */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/view.h>
#include <graphics/sprite.h>
#include <graphics/videocontrol.h>
#include <graphics/gfxnodes.h>
#include <proto/exec.h>
#include <proto/graphics.h>
struct GfxBase *GfxBase;
#ifdef OURS
LONG g_program(struct MonitorSpec *);
#include "gfxcopy.h"
#endif
static ULONG seed; static UWORD rnd(UWORD n) { seed = seed * 1103515245UL + 12345; return (UWORD)(seed >> 16) % n; }
static LONG chip; static struct View view; static struct ViewPort vp; static struct RasInfo ri; static struct BitMap *bm; static UWORD *data[8]; static struct ExtSprite *ex[8];
static const char *who(ULONG p) { static char b[4][30]; static int n; int i; char *s = b[n = n + 1 & 3]; if (!p) p = (ULONG)GfxBase->copinit->sprstop; for (i = 0; i < 8; i++) { if (data[i] && p >= (ULONG)data[i] && p < (ULONG)data[i] + 400) { sprintf(s, "D%d+%ld", i, p - (ULONG)data[i]); return s; } if (ex[i] && ex[i]->es_SimpleSprite.posctldata && p >= (ULONG)ex[i]->es_SimpleSprite.posctldata && p < (ULONG)ex[i]->es_SimpleSprite.posctldata + (ex[i]->es_SimpleSprite.height + 2) * 4 * ex[i]->es_wordwidth) { sprintf(s, "E%d+%ld", i, p - (ULONG)ex[i]->es_SimpleSprite.posctldata); return s; } } if (p >= (ULONG)GfxBase->copinit && p < (ULONG)GfxBase->copinit + 220) { sprintf(s, "c+%ld", p - (ULONG)GfxBase->copinit); return s; } sprintf(s, "%lx", p); return s; }
static void state(void)
{
    int i; UWORD *s = GfxBase->copinit->sprstrtup; printf("  taken %02x width %d fmode %x soft %x ext %x", GfxBase->SpriteReserved, GfxBase->SpriteWidth, GfxBase->SpriteFMode, (UBYTE)GfxBase->SoftSprites, GfxBase->ExtSprites); for (i = 0; i < 8; i++) printf(" %s", who((ULONG)s[4 * i + 1] << 16 | s[4 * i + 3]));
    { struct CopList *l = vp.DspIns; if (l && l->Count > 2 && l->CopIns[l->Count - 2].DESTADDR == 0x1fc) printf(" list 1fc=%04x", (UWORD)l->CopIns[l->Count - 2].DESTDATA); }
    printf(" fm0 %04x,%04x", GfxBase->copinit->fm0[0], GfxBase->copinit->fm0[1]); if (view.LOFCprList) for (i = 0, s = view.LOFCprList->start; i < view.LOFCprList->MaxCount && s[2 * i] != 0xffff; i++) if (s[2 * i] == 0x1fc || s[2 * i] == 0x106 && !i) printf(" L%03x=%04x", s[2 * i], s[2 * i + 1]); printf("\n");
}
static void spr(const struct SimpleSprite *s, int n) { int i; printf("  sprite %d,%d h %d num %d data %s:", s->x, s->y, s->height, (WORD)s->num, who((ULONG)s->posctldata)); for (i = 0; i < n; i++) printf(" %04x", s->posctldata[i]); printf("\n"); }
static BOOL make(ULONG mode, int dx, int dy, int vx, int vy)
{
    int res = mode & HIRES ? (mode & SUPERHIRES) == SUPERHIRES ? 4 : 2 : 1; if (vp.DspIns) { LoadView(NULL); FreeVPortCopLists(&vp); FreeCprList(view.LOFCprList); if (view.SHFCprList) FreeCprList(view.SHFCprList); FreeColorMap(vp.ColorMap); }
    InitView(&view); InitVPort(&vp); view.DxOffset = vx; view.DyOffset = vy; view.Modes = mode & LACE; ri.BitMap = bm; vp.RasInfo = &ri; vp.DWidth = 320 * res; vp.DHeight = mode & LACE ? 200 : 100; vp.DxOffset = dx; vp.DyOffset = dy; vp.Modes = mode; view.ViewPort = &vp; vp.ColorMap = GetColorMap(32); if (MakeVPort(&view, &vp) || MrgCop(&view)) return FALSE; LoadView(&view); return TRUE;
}
static ULONG mode(void) { static const ULONG m[] = { 0, HIRES, HIRES | SUPERHIRES, LACE, HIRES | LACE, HIRES | SUPERHIRES | LACE, DOUBLESCAN }; return m[rnd(7)]; }
static void simple(ULONG s)
{
    struct SimpleSprite sp[8]; int i, k; seed = s; printf("## simple %ld\n", s); memset(sp, 0, sizeof(sp)); { ULONG m = mode(); int dx = rnd(3) ? 0 : (int)rnd(60) - 30, dy = rnd(3) ? 0 : (int)rnd(60) - 20, vx = rnd(3) ? 129 : 100 + rnd(50), vy = rnd(3) ? 44 : 30 + rnd(30); printf(" mode %lx at %d,%d view %d,%d\n", m, dx, dy, vx, vy); if (!make(m, dx, dy, vx, vy)) { printf("cannot\n"); return; } }
    for (i = 0; i < 8; i++) { sp[i].height = 1 + rnd(20); sp[i].posctldata = data[i]; for (k = 0; k < 44; k++) data[i][k] = k < 2 ? (k && !rnd(3) ? 0x80 : 0) : i * 256 + k; }
    for (i = 0; i < 14; i++) { int n = rnd(8), x, y, r; switch (rnd(6)) {
        case 0: k = (int)rnd(9) - 1; if (rnd(2)) k = -1; r = GetSprite(&sp[n], k); printf(" get %d pick %d: %d\n", n, k, r); break;
        case 1: k = (int)rnd(10) - 1; printf(" free %d\n", k); if (rnd(2)) k = sp[n].num & 7; FreeSprite(k); break;
        case 2: k = rnd(8); r = rnd(4); printf(" change %d to %d %s\n", n, k, r ? "viewport" : "view"); ChangeSprite(r ? &vp : NULL, &sp[n], data[k]); break;
        default: x = rnd(3) ? rnd(330) : (int)rnd(1400) - 100; y = rnd(3) ? rnd(100) : (int)rnd(500) - 60; r = rnd(4); printf(" move %d to %d,%d %s\n", n, x, y, r ? "viewport" : "view"); MoveSprite(r ? &vp : NULL, &sp[n], x, y); }
        spr(&sp[n], 4); state(); }
    FreeSprite(-1); for (i = 0; i < 8; i++) FreeSprite(i); state();
}
static const WORD widths[] = { 16, 16, 32, 64, 8, 48, 80 };
static struct ExtSprite *data1(int i, BOOL say)
{
    static struct BitMap b; static UWORD bits[8 * 60 * 5]; struct TagItem t[7]; int n = 0, k, w = widths[rnd(say ? 6 : 4)], bw = 16 * (1 + rnd(5)), h = 1 + rnd(30), d = 2 + rnd(3), att = 0, xr = 0, yr = 0, oh = 0; for (k = 0; k < 8 * 60 * 5; k++) bits[k] = rnd(65535); InitBitMap(&b, d, bw, h); for (k = 0; k < d; k++) b.Planes[k] = (PLANEPTR)(bits + k * 300); (void)i;
    if (rnd(4) || !say) t[n].ti_Tag = SPRITEA_Width, t[n++].ti_Data = w; if (!rnd(3)) t[n].ti_Tag = SPRITEA_XReplication, t[n++].ti_Data = xr = (int)rnd(5) - 2; if (!rnd(3)) t[n].ti_Tag = SPRITEA_YReplication, t[n++].ti_Data = yr = (int)rnd(5) - 2; if (!rnd(3) || yr < 0) { oh = 1 + rnd(yr < 0 ? h >> -yr ? h >> -yr : 1 : h << yr); t[n].ti_Tag = SPRITEA_OutputHeight; t[n++].ti_Data = oh; } if (d == 4 && !rnd(3)) t[n].ti_Tag = SPRITEA_Attached, t[n++].ti_Data = att = 1; t[n].ti_Tag = TAG_DONE;
    { struct ExtSprite *e = AllocSpriteDataA(&b, t); if (say) { printf(" bitmap %dx%dx%d width %d rep %d,%d height %d attached %d: %s\n", bw, h, d, n && t[0].ti_Tag == SPRITEA_Width ? w : 0, xr, yr, oh, att, e ? "" : "none"); if (e) { int m = (e->es_SimpleSprite.height + 2) * 2 * e->es_wordwidth; printf("  h %d width %d flags %x aligned %ld", e->es_SimpleSprite.height, e->es_wordwidth, e->es_flags, (ULONG)e->es_SimpleSprite.posctldata & 7); if (m > 0 && m < 2000) for (k = 0; k < m; k++) printf("%s%04x", k % 32 ? " " : "\n  ", e->es_SimpleSprite.posctldata[k]); printf("\n"); } } if (e) e->es_SimpleSprite.x = e->es_SimpleSprite.y = 0, e->es_SimpleSprite.num = 0; return e; }
}
static void spdata(ULONG s) { struct ExtSprite *e; seed = s; printf("## data %ld\n", s); if ((e = data1(0, TRUE))) FreeSpriteData(e); FreeSpriteData(NULL); }
static void ext(ULONG s)
{
    int i, k, r, x, y; BOOL got[8] = { 0 }; seed = s; printf("## ext %ld\n", s); if (!make(mode(), rnd(3) ? 0 : rnd(40), rnd(3) ? 0 : rnd(40), 129, 44)) { printf("cannot\n"); return; } printf(" mode %x at %d,%d\n", vp.Modes, vp.DxOffset, vp.DyOffset); for (i = 0; i < 8; i++) FreeSprite(i); for (i = 0; i < 6; i++) ex[i] = data1(i, FALSE); state();
    for (i = 0; i < 14; i++) { int n = rnd(6), m = rnd(6); struct TagItem t[5]; int c = 0; if (!ex[n] || !ex[m]) continue; switch (rnd(8)) {
        case 6: { static struct SimpleSprite p; r = GetSprite(&p, -1); printf(" simple: %d\n", r); break; }
        case 7: k = rnd(8); if (rnd(2)) break; for (c = 0; c < 6 && !(got[c] && ex[c] && ex[c]->es_SimpleSprite.num == k); c++) ; if (c == 6) printf(" free %d\n", k), FreeSprite(k); break;
        case 0: case 1: if (got[n]) break; if (rnd(2)) t[c].ti_Tag = GSTAG_SPRITE_NUM, t[c++].ti_Data = k = rnd(8); else k = -1; if (!rnd(4)) t[c].ti_Tag = GSTAG_SOFTSPRITE, t[c++].ti_Data = TRUE; if (!rnd(9)) t[c].ti_Tag = GSTAG_SCANDOUBLED, t[c++].ti_Data = TRUE; t[c].ti_Tag = TAG_DONE; r = GetExtSpriteA(ex[n], t); printf(" get %d (width %d) pick %d tags", n, ex[n]->es_wordwidth, k); { int q; for (q = 0; q < c; q++) printf(" %s", t[q].ti_Tag == GSTAG_SPRITE_NUM ? "num" : t[q].ti_Tag == GSTAG_SOFTSPRITE ? "soft" : "doubled"); } printf(": %d, doubled ones %02x\n", r, GfxBase->ScanDoubledSprites); got[n] = r >= 0; break;
        case 2: if (!got[n]) break; printf(" free %d\n", ex[n]->es_SimpleSprite.num); FreeSprite(ex[n]->es_SimpleSprite.num); got[n] = FALSE; break;
        case 3: if (!got[n] || got[m] || n == m) break; t[0].ti_Tag = TAG_DONE; r = ChangeExtSpriteA(&vp, ex[n], ex[m], t); printf(" change %d (%d) to %d (%d): %d\n", n, ex[n]->es_wordwidth, m, ex[m]->es_wordwidth, r != 0); if (r) got[m] = TRUE, got[n] = FALSE; spr(&ex[m]->es_SimpleSprite, 8); break;
        default: if (!got[n]) break; x = rnd(640) - 20; y = rnd(200) - 20; printf(" move %d (%d) to %d,%d\n", n, ex[n]->es_wordwidth, x, y); if (ex[n]->es_wordwidth == GfxBase->SpriteWidth) GfxBase->SprMoveDisable &= ~(1 << ex[n]->es_SimpleSprite.num); /* 3.1 forgets that */ MoveSprite(&vp, &ex[n]->es_SimpleSprite, x, y); }
        spr(&ex[n]->es_SimpleSprite, 8); printf("  flags %x", ex[n]->es_flags); state(); }
    for (i = 0; i < 8; i++) FreeSprite(i); state(); WaitTOF(); for (i = 0; i < 6; i++) { FreeSpriteData(ex[i]); ex[i] = NULL; } state();
}
/* which moves of an extended sprite count: number, width, mode, position one by one */
static void grid(void)
{
    static const ULONG ms[] = { 0, HIRES, SUPERHIRES | HIRES, LACE }; static const WORD xs[] = { -10, 0, 20, 100, 200, 300, 340 }, ys[] = { -5, 0, 20, 50, 90, 98, 120 }; int m, w, n, x, y; static UWORD bits[2 * 4 * 20]; struct BitMap b; memset(bits, 0x55, sizeof(bits)); InitBitMap(&b, 2, 64, 20); b.Planes[0] = (PLANEPTR)bits; b.Planes[1] = (PLANEPTR)(bits + 80);
    for (m = 0; m < 4; m++) { int f = ms[m] & HIRES ? (ms[m] & SUPERHIRES) == SUPERHIRES ? 4 : 2 : 1, g = ms[m] & LACE ? 2 : 1; make(ms[m], 0, 0, 129, 44); for (w = 1; w < 5; w <<= 1) { struct TagItem t[2] = { { SPRITEA_Width, w * 16 }, { TAG_DONE } }, u[2] = { { GSTAG_SPRITE_NUM, 0 }, { TAG_DONE } }; struct ExtSprite *e = AllocSpriteDataA(&b, t); printf("mode %lx width %d, height %d of %d\n", ms[m], w, vp.DHeight, e->es_SimpleSprite.height);
        for (n = 0; n < 8; n++) { printf(" %d:", n); for (y = 0; y < 7; y++) { printf(" "); for (x = 0; x < 7; x++) { UWORD *d = e->es_SimpleSprite.posctldata, *s = GfxBase->copinit->sprstrtup; int i; for (i = 0; i < 8; i++) FreeSprite(i); d[0] = d[1] = 0; u[0].ti_Data = n; if (GetExtSpriteA(e, u) != n) { printf("?"); continue; } MoveSprite(&vp, &e->es_SimpleSprite, xs[x] * f, ys[y] * g); printf("%c", d[0] || d[1] ? ((ULONG)s[4 * n + 1] << 16 | s[4 * n + 3]) == (ULONG)d ? '*' : 'h' : '-'); } } printf("\n"); }
        for (n = 0; n < 8; n++) FreeSprite(n); FreeSpriteData(e); } }
}
static void nodes(void)
{
    static const ULONG t[] = { VIEW_EXTRA_TYPE, VIEWPORT_EXTRA_TYPE, SPECIAL_MONITOR_TYPE, MONITOR_SPEC_TYPE }; struct ExtendedNode *n[4], *m; int i, k; static ULONG keys[6]; APTR p[6];
    for (i = 0; i < 4; i++) { static const WORD size[] = { sizeof(struct ViewExtra), sizeof(struct ViewPortExtra), sizeof(struct SpecialMonitor), sizeof(struct MonitorSpec) }; n[i] = GfxNew(t[i]); if (!n[i]) { printf("none\n"); continue; } printf("type %lx: node %x pri %d subsystem %d subtype %d library %d init %d:", t[i], n[i]->xln_Type, n[i]->xln_Pri, n[i]->xln_Subsystem, n[i]->xln_Subtype, n[i]->xln_Library == (LONG)GfxBase, n[i]->xln_Init != NULL); for (k = sizeof(struct ExtendedNode) / 2; k < size[i] / 2; k++) if (((UWORD *)n[i])[k]) printf(" [%d]=%04x", k * 2, k * 2 >= sizeof(struct ExtendedNode) && k * 2 < 1000 ? ((UWORD *)n[i])[k] : 0); printf("\n"); }
    for (i = 0; i < 6; i++) p[i] = (APTR)&keys[i]; printf("lookup nothing %d\n", GfxLookUp(p[0]) != NULL); GfxAssociate(p[0], n[0]); GfxAssociate(p[1], n[1]); for (i = 0; i < 3; i++) { m = GfxLookUp(p[i]); printf("lookup %d: %d\n", i, m == n[0] ? 0 : m == n[1] ? 1 : m ? 9 : -1); }
    GfxAssociate(p[0], n[2]); m = GfxLookUp(p[0]); printf("two at one: %d\n", m == n[0] ? 0 : m == n[2] ? 2 : 9); GfxFree(n[2]); m = GfxLookUp(p[0]); printf("one gone: %d\n", m == n[0] ? 0 : m ? 9 : -1); GfxAssociate(p[3], n[0]); printf("moved: %d %d\n", GfxLookUp(p[0]) != NULL, GfxLookUp(p[3]) == n[0]); GfxFree(n[0]); printf("freed: %d %d\n", GfxLookUp(p[0]) != NULL, GfxLookUp(p[3]) != NULL); GfxFree(n[1]); printf("freed: %d\n", GfxLookUp(p[1]) != NULL); GfxFree(n[3]);
}
/* sprites on the modes of other monitors: sprmap mon ID... */
static void mon(ULONG id)
{
    static const WORD xs[] = { 0, 100, 319, 639 }, ys[] = { -4, 0, 60, 199, 300, 500 }; APTR h = FindDisplayInfo(id); struct DimensionInfo d; struct MonitorInfo mi; struct ViewExtra *ve; struct ViewPortExtra *vx; struct TagItem t[5]; struct SimpleSprite s; int i, k, n;
    if (!h || !GetDisplayInfoData(h, (UBYTE *)&d, sizeof(d), DTAG_DIMS, 0)) { printf("%lx unknown\n", id); return; } GetDisplayInfoData(h, (UBYTE *)&mi, sizeof(mi), DTAG_MNTR, 0);
    InitView(&view); InitVPort(&vp); ve = (struct ViewExtra *)GfxNew(VIEW_EXTRA_TYPE); vx = (struct ViewPortExtra *)GfxNew(VIEWPORT_EXTRA_TYPE); GfxAssociate(&view, (struct ExtendedNode *)ve); view.Modes = EXTEND_VSTRUCT | id & LACE; ve->Monitor = OpenMonitor(NULL, id); view.DxOffset = mi.ViewPosition.x; view.DyOffset = mi.ViewPosition.y; ri.BitMap = bm; vp.RasInfo = &ri; vp.DWidth = d.Nominal.MaxX + 1; vp.DHeight = 200; vp.Modes = id & 0xffff; view.ViewPort = &vp; vp.ColorMap = GetColorMap(32);
#ifdef OURS
    if (ve->Monitor && ve->Monitor->ms_Special) ve->Monitor->ms_Special->do_monitor = (APTR)g_program;
#endif
    t[0].ti_Tag = VTAG_ATTACH_CM_SET; t[0].ti_Data = (ULONG)&vp; t[1].ti_Tag = VTAG_NORMAL_DISP_SET; t[1].ti_Data = (ULONG)h; t[2].ti_Tag = VTAG_VIEWPORTEXTRA_SET; t[2].ti_Data = (ULONG)vx; t[3].ti_Tag = VTAG_END_CM; vx->DisplayClip = d.Nominal; GfxAssociate(&vp, (struct ExtendedNode *)vx); VideoControl(vp.ColorMap, t);
    i = MakeVPort(&view, &vp); printf("%lx: %d x %d at %d,%d make %d merge %ld\n", id, vp.DWidth, vp.DHeight, view.DxOffset, view.DyOffset, i, MrgCop(&view)); LoadView(&view); memset(&s, 0, sizeof(s)); s.height = 10; s.posctldata = data[0]; memset(data[0], 0, 400); n = GetSprite(&s, 2); printf(" sprite %d\n", n);
    for (k = 0; k < 2; k++) for (i = 0; i < 6; i++) { int j; printf(" %s y %d:", k ? "view" : "port", ys[i]); for (j = 0; j < 4; j++) { data[0][0] = data[0][1] = 0; MoveSprite(k ? NULL : &vp, &s, xs[j], ys[i]); printf(" %04x %04x", data[0][0], data[0][1]); } printf("\n"); }
    FreeSprite(2); LoadView(NULL); WaitTOF(); FreeVPortCopLists(&vp); if (view.LOFCprList) FreeCprList(view.LOFCprList); if (view.SHFCprList) FreeCprList(view.SHFCprList); if (ve->Monitor) CloseMonitor(ve->Monitor); GfxFree((struct ExtendedNode *)ve); GfxFree((struct ExtendedNode *)vx); FreeColorMap(vp.ColorMap); InitVPort(&vp);
}
int main(int c, char **v)
{
    ULONG i, a = c > 2 ? atol(v[2]) : 1, b = c > 3 ? atol(v[3]) : a; struct View *was; setvbuf(stdout, NULL, _IOFBF, 16384); GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); if (c < 2) return 20;
#ifdef OURS
    rom = GfxBase; GfxBase = ours = copy(); frames(TRUE);
#endif
    chip = AvailMem(MEMF_CHIP); was = GfxBase->ActiView; for (i = 0; i < 8; i++) data[i] = AllocMem(400, MEMF_CHIP | MEMF_CLEAR); bm = AllocBitMap(1344, 220, 2, BMF_CLEAR | BMF_DISPLAYABLE, NULL);
    if (*v[1] == 'm') for (i = 2; i < c; i++) mon(strtoul(v[i], 0, 16)); else if (*v[1] == 'n') nodes(); else if (*v[1] == 'g') grid(); else for (i = a; i <= b; i++) *v[1] == 's' ? simple(i) : *v[1] == 'e' ? ext(i) : spdata(i);
    LoadView(was); WaitTOF(); WaitTOF(); WaitBlit(); FreeBitMap(bm); for (i = 0; i < 8; i++) FreeMem(data[i], 400); chip -= AvailMem(MEMF_CHIP); if (chip > 0) printf("chip memory kept: %ld\n", chip);
#ifdef OURS
    frames(FALSE);
#endif
    printf("ended\n"); return 0;
}
