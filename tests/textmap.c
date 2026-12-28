/* SPDX-License-Identifier: MPL-2.0 */
/* textmap: 3.1's text and font calls against simple models. To find out; textcmp compares. textmap fields | extent N | draw N */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct GfxBase *GfxBase; static ULONG seed = 1; static ULONG rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 16 & 0x7fff; } static LONG rn(LONG n) { return n < 1 ? 0 : (LONG)(rnd() * (ULONG)n >> 15); }
#include "fonts.h"
static struct Face A; static struct RastPort rp; static struct BitMap bm; static UBYTE *mem; enum { W = 640, H = 80, ROW = W / 8 };
static UBYTE str[64]; static int len;
static void chars(int most) { int i; len = 1 + rn(most); for (i = 0; i < len; i++) str[i] = rn(12) ? A.f.ctf_TF.tf_LoChar + rn(A.n) : rnd(); }
/* the model */
struct Ext { int w, x0, x1; };
static void ext(struct TextFont *f) { struct TextFontExtension *x = (void *)f->tf_Extension; struct TagItem *t; if (!x) { printf(" none"); return; } printf(" at %lx word %x flags %x %x back %d port %lx", (ULONG)x, x->tfe_MatchWord, x->tfe_Flags0, x->tfe_Flags1, x->tfe_BackPtr == f, (ULONG)x->tfe_OrigReplyPort); for (t = x->tfe_Tags; t && t->ti_Tag; t++) printf(" [%lx %lx]", t->ti_Tag, t->ti_Data); }
/* extensions, the list of fonts, who counts what */
static void lists(void)
{
    static struct Face B[6]; static struct TagItem dpi[] = { { TA_DeviceDPI, 0x4b0032 }, { TAG_DONE } }, other[] = { { TAG_USER + 77, 5 }, { TA_DeviceDPI, 0x640064 }, { TAG_DONE } }; int i; struct Node *n; ULONG m; struct TextAttr ta; struct TTextAttr tt;
    for (n = GfxBase->TextFonts.lh_Head; n->ln_Succ; n = n->ln_Succ) { struct TextFont *f = (void *)n; printf("list: %s %d style %x flags %x type %d pri %d len %d acc %d xsize %d base %d smear %d chars %d-%d kern %d space %d", n->ln_Name, f->tf_YSize, f->tf_Style, f->tf_Flags, n->ln_Type, n->ln_Pri, f->tf_Message.mn_Length, f->tf_Accessors, f->tf_XSize, f->tf_Baseline, f->tf_BoldSmear, f->tf_LoChar, f->tf_HiChar, f->tf_CharKern != 0, f->tf_CharSpace != 0); ext(f); printf("\n"); }
    for (i = 0; i < 6; i++) { struct TextFont *f = &B[i].f.ctf_TF; seed = i + 9; face(&B[i], i & 1 ? 3 : 0, 8 + i, 8, 1); if (i == 3) f->tf_Extension = (APTR)0x12345678; if (i == 4) f->tf_XSize = 3; m = AvailMem(0); printf("ExtendFont %d:", i); { ULONG q = ExtendFont(f, i == 1 ? dpi : i == 2 ? other : NULL); printf(" %ld mem %ld", q, m - AvailMem(0)); } ext(f); m = AvailMem(0); { ULONG q = ExtendFont(f, i == 0 ? dpi : NULL); printf(" again %ld mem %ld", q, m - AvailMem(0)); } ext(f); printf("\n"); }
    for (i = 0; i < 4; i++) { struct TextFont *f = &B[i].f.ctf_TF, *g; if (i == 2) StripFont(f); f->tf_Accessors = 7; f->tf_Message.mn_Node.ln_Type = 0; f->tf_Flags |= 0x80; m = AvailMem(0); AddFont(f); printf("AddFont %d: acc %d type %d pri %d flags %x style %x head %d tail %d mem %ld", i, f->tf_Accessors, f->tf_Message.mn_Node.ln_Type, f->tf_Message.mn_Node.ln_Pri, f->tf_Flags, f->tf_Style, GfxBase->TextFonts.lh_Head == (APTR)f, GfxBase->TextFonts.lh_TailPred == (APTR)f, m - AvailMem(0)); ext(f); printf("\n"); ta.ta_Name = "made.font"; ta.ta_YSize = 8 + i; ta.ta_Style = 0; ta.ta_Flags = 0; g = OpenFont(&ta); printf("  open: %d acc %d", g == f, g ? g->tf_Accessors : -1); CloseFont(f); printf(" close %d", f->tf_Accessors); CloseFont(f); printf(" again %d", f->tf_Accessors); if (i & 1) g = OpenFont(&ta); m = AvailMem(0); RemFont(f); printf(" removed: flags %x acc %d type %d succ %lx mem %ld", f->tf_Flags, f->tf_Accessors, f->tf_Message.mn_Node.ln_Type, (ULONG)f->tf_Message.mn_Node.ln_Succ, m - AvailMem(0)); ext(f); if (i & 1) { m = AvailMem(0); CloseFont(f); printf(" closed: flags %x acc %d mem %ld", f->tf_Flags, f->tf_Accessors, m - AvailMem(0)); ext(f); } RemFont(f); printf(" twice: %x\n", f->tf_Flags); }
    memset(&tt, 0, sizeof(tt)); { struct RastPort q; InitRastPort(&q); memset(&ta, 0x55, sizeof(ta)); SetSoftStyle(&q, 3, 3); q.TxHeight = 77; q.TxFlags = 3; AskFont(&q, &ta); printf("AskFont: %s %d style %x flags %x\n", ta.ta_Name, ta.ta_YSize, ta.ta_Style, ta.ta_Flags); }
}
/* what one difference costs */
static void weigh(void)
{
    static struct TagItem d1[] = { { TA_DeviceDPI, 0x640064 }, { TAG_DONE } }, d2[] = { { TA_DeviceDPI, 0x640032 }, { TAG_DONE } }, d3[] = { { TA_DeviceDPI, 0x320064 }, { TAG_DONE } }; int i, j; struct TTextAttr a, b;
#define SET(x, y, s, f) x.tta_Name = "topaz.font"; x.tta_YSize = y; x.tta_Style = s; x.tta_Flags = f; x.tta_Tags = NULL
    printf("same %d, other name %d\n", ({ SET(a, 8, 0, 0); SET(b, 8, 0, 0); WeighTAMatch((void *)&a, (void *)&b, NULL); }), ({ b.tta_Name = "x.font"; WeighTAMatch((void *)&a, (void *)&b, NULL); }));
    printf("size wanted 20, there 1..40:"); for (i = 1; i <= 40; i++) { SET(a, 20, 0, 0); SET(b, i, 0, 0); printf(" %d", WeighTAMatch((void *)&a, (void *)&b, NULL)); } printf("\n"); printf("size wanted 8, there 8+2^n:"); for (i = 1; i < 16384; i *= 2) { SET(a, 8, 0, 0); SET(b, 8 + i, 0, 0); printf(" %d", WeighTAMatch((void *)&a, (void *)&b, NULL)); } printf("\n");
    for (j = 0; j < 2; j++) { printf(j ? "style wanted, not there:" : "style there, not wanted:"); for (i = 0; i < 8; i++) { SET(a, 8, j ? 1 << i : 0, 0); SET(b, 8, j ? 0 : 1 << i, 0); if (i == 7) a.tta_Tags = b.tta_Tags = NULL; printf(" %d", WeighTAMatch((void *)&a, (void *)&b, NULL)); } printf("\n"); }
    for (j = 0; j < 2; j++) { printf(j ? "flag wanted, not there:" : "flag there, not wanted:"); for (i = 0; i < 8; i++) { SET(a, 8, 0, j ? 1 << i : 0); SET(b, 8, 0, j ? 0 : 1 << i); printf(" %d", WeighTAMatch((void *)&a, (void *)&b, NULL)); } printf("\n"); }
    printf("all styles there: %d, all wanted: %d, all flags there %d, wanted %d\n", ({ SET(a, 8, 0, 0); SET(b, 8, 0x7f, 0); WeighTAMatch((void *)&a, (void *)&b, NULL); }), ({ SET(a, 8, 0x7f, 0); SET(b, 8, 0, 0); WeighTAMatch((void *)&a, (void *)&b, NULL); }), ({ SET(a, 8, 0, 0); SET(b, 8, 0, 0x7f); WeighTAMatch((void *)&a, (void *)&b, NULL); }), ({ SET(a, 8, 0, 0x7f); SET(b, 8, 0, 0); WeighTAMatch((void *)&a, (void *)&b, NULL); }));
    { struct TagItem *q[] = { NULL, d1, d2, d3 }; for (i = 0; i < 4; i++) { printf("dpi wanted %d:", i); for (j = 0; j < 4; j++) { SET(a, 8, FSF_TAGGED, 0); SET(b, 8, 0, 0); a.tta_Tags = q[i]; printf(" %d", WeighTAMatch((void *)&a, (void *)&b, q[j])); } printf("  tall there: "); for (j = 0; j < 4; j++) { SET(a, 8, FSF_TAGGED, 0); SET(b, 8, 0, FPF_TALLDOT); a.tta_Tags = q[i]; printf(" %d", WeighTAMatch((void *)&a, (void *)&b, q[j])); } printf("\n"); } }
}
/* DPI, removing, which font OpenFont takes */
static void more(void)
{
    static const UWORD q[][2] = { {100,100},{100,50},{50,100},{50,50},{75,50},{100,90},{100,99},{10,100},{100,10},{1,1000},{200,100},{75,75},{100,0},{0,100},{0,0} }; int i, j; struct TTextAttr a, b; static struct Face F, G, K; struct TextFont *f = &F.f.ctf_TF, *g; struct MsgPort *mp = CreateMsgPort(); struct TextAttr ta; static struct TagItem t1[2], t2[2]; t1[0].ti_Tag = t2[0].ti_Tag = TA_DeviceDPI;
    for (i = 0; i < 15; i++) { printf("dpi %d,%d:", q[i][0], q[i][1]); for (j = 0; j < 15; j++) { SET(a, 8, FSF_TAGGED, 0); SET(b, 8, 0, 0); a.tta_Tags = t1; t1[0].ti_Data = (ULONG)q[i][0] << 16 | q[i][1]; t2[0].ti_Data = (ULONG)q[j][0] << 16 | q[j][1]; printf(" %d", 32767 - WeighTAMatch((void *)&a, (void *)&b, t2)); } printf("\n"); }
    for (i = 0; i < 6; i++) { seed = i + 3; face(&F, 1, 8, 8, 1); f->tf_Extension = mp; if (i & 1) ExtendFont(f, NULL); AddFont(f); ta.ta_Name = i > 3 ? "MADE.font" : "made.font"; ta.ta_YSize = 8; ta.ta_Style = ta.ta_Flags = 0; g = OpenFont(&ta); printf("case %d opened %d acc %d", i, g == f, f->tf_Accessors); if (i & 2) CloseFont(f); RemFont(f); printf(" removed: flags %x acc %d type %d port %d msg %d", f->tf_Flags, f->tf_Accessors, f->tf_Message.mn_Node.ln_Type, f->tf_Extension == mp, GetMsg(mp) != 0); ext(f->tf_Extension == mp ? &K.f.ctf_TF : f); if (!(i & 2)) { CloseFont(f); printf(" closed: acc %d type %d port %d msg %d", f->tf_Accessors, f->tf_Message.mn_Node.ln_Type, f->tf_Extension == mp, GetMsg(mp) != 0); } printf("\n"); }
    { struct TextFont *t = GfxBase->DefaultFont; UWORD acc = t->tf_Accessors; RemFont(t); printf("RemFont topaz 8: flags %x still in the list %d acc %d->%d\n", t->tf_Flags, GfxBase->TextFonts.lh_Head == (APTR)t || GfxBase->TextFonts.lh_TailPred == (APTR)t, acc, t->tf_Accessors); }
    seed = 77; face(&F, 0, 8, 8, 1); face(&G, 0, 12, 8, 1); G.f.ctf_TF.tf_Style = FSF_BOLD; AddFont(f); AddFont(&G.f.ctf_TF); for (i = 5; i < 16; i++) { ta.ta_Name = "made.font"; ta.ta_YSize = i; ta.ta_Style = 0; ta.ta_Flags = 0; g = OpenFont(&ta); printf(" %d:%d", i, g ? g->tf_YSize : 0); ta.ta_Style = FSF_BOLD; g = OpenFont(&ta); printf("/%d", g ? g->tf_YSize : 0); ta.ta_Style = 0; ta.ta_Flags = FPF_DESIGNED; g = OpenFont(&ta); printf("/%d", g ? g->tf_YSize : 0); G.f.ctf_TF.tf_Flags |= 0x40; F.f.ctf_TF.tf_Flags |= 0x40; g = OpenFont(&ta); printf("/%d", g ? g->tf_YSize : 0); G.f.ctf_TF.tf_Flags &= ~0x40; F.f.ctf_TF.tf_Flags &= ~0x40; } printf("\n"); f->tf_Accessors = G.f.ctf_TF.tf_Accessors = 0; RemFont(f); RemFont(&G.f.ctf_TF);
    for (i = 0; i < 4; i++) { static const char *n[] = { "topaz.font", "TOPAZ.font", "fonts:topaz.font", "topaz" }; ta.ta_Name = (STRPTR)n[i]; ta.ta_YSize = 8; ta.ta_Style = ta.ta_Flags = 0; g = OpenFont(&ta); printf("OpenFont %s: %d; ", n[i], g ? g->tf_YSize : 0); if (g) CloseFont(g); } printf("\n"); ta.ta_Name = "topaz.font"; ta.ta_YSize = 9; g = OpenFont(&ta); printf("topaz 9 flags %x, ", g->tf_Flags); ta.ta_YSize = 30; g = OpenFont(&ta); printf("30: %d ", g ? g->tf_YSize : 0); ta.ta_YSize = 300; g = OpenFont(&ta); printf("300: %d ", g ? g->tf_YSize : 0); printf("\n");
}
/* colour fonts: what becomes of each pixel. The letter's columns have the colours 0 to 3, the rows of the picture 0 to 15 */
#define P(X, Y) ({ int q, v = 0; for (q = 0; q < 4; q++) v |= !!(b4.Planes[q][(Y) * 8 + ((X) >> 3)] & 128 >> ((X) & 7)) << q; v; })
static void colour(void)
{
    static struct BitMap b4; static UBYTE *m4; int t, x, y, p; struct TextFont *f = &A.f.ctf_TF; m4 = AllocMem(8 * 16 * 4, MEMF_CHIP); InitBitMap(&b4, 4, 64, 16); for (p = 0; p < 4; p++) b4.Planes[p] = m4 + p * 128; seed = 3; face(&A, 16, 16, 8, 2); for (y = 0; y < 16; y++) for (p = 0; p < 2; p++) { memset(A.data[p] + y * f->tf_Modulo, p ? 0x33 : 0x55, f->tf_Modulo); } for (t = 0; t <= A.n; t++) A.loc[t] = 8; f->tf_Baseline = 6; for (y = 0; y < 16; y++) if (y == 7) for (p = 0; p < 2; p++) for (t = 0; t < f->tf_Modulo; t++) A.data[p][y * f->tf_Modulo + t] = p ? 0x03 : 0x41; A.f.ctf_FgColor = 1;
    for (t = -10; t < 40; t++) { static const UBYTE modes[] = { 0, 1, 2, 4, 5, 6 }; UBYTE c = 40; int mode = t < 6 ? modes[t] : t & 1, fl = 1, pick = 3, onoff = 0, dep = 2, low = 0, high = 3, fg = 1, pen = 9, bg = 6, flat, style = 0; if (t < 0) mode = t & 7; if (t < -8) style = 1, mode = t & 1; if (t == -8) f->tf_Baseline = 8, t = -8;
        switch (t >> 1) { case 3: fl = 0; break; case 4: fl = 0x1001; break; case 5: fl = 2; break; case 6: fl = 4; break; case 7: pick = 1; break; case 8: pick = 2; break; case 9: pick = 5; break; case 10: pick = 12; break; case 11: onoff = 8; break; case 12: onoff = 15; break; case 13: fg = 2; fl = 0x1001; break; case 14: fg = 0; fl = 0x1001; break; case 15: fg = 3; low = 1; high = 2; break; case 16: dep = 1; break; case 17: fg = 0xff; break; case 18: style = 2; break; case 19: pick = 15; break; }
        A.f.ctf_Flags = fl; A.f.ctf_PlanePick = pick; A.f.ctf_PlaneOnOff = onoff; A.f.ctf_Depth = dep; A.f.ctf_Low = low; A.f.ctf_High = high; A.f.ctf_FgColor = fg; for (p = 0; p < 4; p++) for (y = 0; y < 16; y++) memset(b4.Planes[p] + y * 8, y >> p & 1 ? 255 : 0, 8); InitRastPort(&rp); rp.BitMap = &b4; SetFont(&rp, f); SetSoftStyle(&rp, style, 7); SetABPenDrMd(&rp, pen, bg, mode); Move(&rp, 8, f->tf_Baseline); Text(&rp, &c, 1); WaitBlit();
        if (style == 1) { int z; for (z = 0; z < 3; z++) { printf("underlined, mode %d, row %d (old %d) letters 0123:", mode, f->tf_Baseline + z, f->tf_Baseline + z); for (x = 6; x < 18; x++) printf(" %x", P(x, f->tf_Baseline + z)); printf("\n"); } StripFont(f); continue; }
        printf("mode %d flags %4x pick %2d onoff %2d depth %d low %d high %d fgcolor %2x style %d:", mode, fl, pick, onoff, dep, low, high, fg, style);
        for (x = 0; x < 4; x++) { flat = 1; for (y = 1; y < 16; y++) if (P(8 + x, y) != P(8 + x, 0)) flat = 0; if (flat) printf(" %d=%d", x, P(8 + x, 0)); else { int keep = 1, k1 = 1, k; for (y = 0; y < 16; y++) { if (P(8 + x, y) != y) keep = 0; } if (keep) { printf(" %d=old", x); continue; } k = P(8 + x, 0); for (y = 0; y < 16; y++) if (P(8 + x, y) != (y ^ k)) k1 = 0; if (k1) printf(" %d=old^%d", x, k); else { printf(" %d=(", x); for (y = 0; y < 16; y++) printf("%x", P(8 + x, y)); printf(")"); } } } printf("\n"); StripFont(f); }
}
/* every colour of a letter, in pictures and fonts with different numbers of planes: over 0 and over all ones */
static void deep(void)
{
    static struct BitMap b4; static UBYTE *m4; int t, x, y, p, d, np, o, wrong = 0, total = 0; m4 = AllocMem(8 * 16 * 4, MEMF_CHIP);
    for (d = 1; d < 5; d++) { struct TextFont *f = &A.f.ctf_TF; seed = 3; face(&A, 16, 8, 16, d); f->tf_Baseline = 6; A.f.ctf_Depth = d; for (t = 0; t <= A.n; t++) A.loc[t] = 16; for (p = 0; p < d; p++) for (y = 0; y < f->tf_YSize * f->tf_Modulo; y++) { static const UBYTE pat[4][2] = { { 0x55, 0x55 }, { 0x33, 0x33 }, { 0x0f, 0x0f }, { 0, 0xff } }; A.data[p][y] = pat[p][y & 1]; }
        for (np = 1; np < 5; np++) for (t = 0; t < 12; t++) { static const UBYTE modes[] = { 0, 4, 1 }; int mode = modes[t % 3], fl = t / 3 != 1, fg = t / 3 == 2 ? 6 : 1, pen = t / 3 == 3 ? 6 : 9; if (t % 3 == 2 && t / 3 != 2) continue; A.f.ctf_Flags = fl; A.f.ctf_Low = 0; A.f.ctf_High = 15; A.f.ctf_FgColor = fg; printf("font %d picture %d mode %d map %d fgcolor %d pen %d:", d, np, mode, fl, fg, pen);
            for (o = 0; o < 2; o++) { InitBitMap(&b4, np, 64, 16); for (p = 0; p < 4; p++) b4.Planes[p] = m4 + p * 128; memset(m4, o ? 255 : 0, 512); InitRastPort(&rp); rp.BitMap = &b4; SetFont(&rp, f); SetABPenDrMd(&rp, pen, 0, mode); { UBYTE ch = 40; Move(&rp, 16, f->tf_Baseline); Text(&rp, &ch, 1); } WaitBlit(); printf(o ? " over f " : " over 0 "); for (x = 0; x < 16; x++) { int q, v = 0; for (q = 0; q < np; q++) v |= !!(b4.Planes[q][8 + 2 + (x >> 3)] & 128 >> (x & 7)) << q; printf("%x", v); } }
            printf("\n"); }
        for (np = 1; np < 5; np++) for (t = 0; t < 512; t++) { int fg = t & 15, pen = t >> 4 & 15, mode = t >> 8 ? 4 : 0, map = !((fg & (1 << np) - 1) >> d), see = map && d > np ? d : np, bad = 0; UBYTE ch = 40; static char want[17], got[17]; A.f.ctf_Flags = 1; A.f.ctf_Low = 0; A.f.ctf_High = 15; A.f.ctf_FgColor = fg; InitBitMap(&b4, np, 64, 16); for (p = 0; p < 4; p++) b4.Planes[p] = m4 + p * 128; memset(m4, 255, 512); InitRastPort(&rp); rp.BitMap = &b4; SetFont(&rp, f); SetABPenDrMd(&rp, pen, 0, mode); Move(&rp, 16, f->tf_Baseline); Text(&rp, &ch, 1); WaitBlit();
            for (x = 0; x < 16; x++) { int q, v = 0, l = x & (1 << d) - 1, w = map && l == (fg & (1 << (d > np ? d : np)) - 1) ? pen : l; if (mode) w = ~w; w &= (1 << see) - 1; if (!w) w = 15; for (q = 0; q < np; q++) v |= !!(b4.Planes[q][8 + 2 + (x >> 3)] & 128 >> (x & 7)) << q; want[x] = "0123456789abcdef"[w & (1 << np) - 1]; got[x] = "0123456789abcdef"[v]; if (want[x] != got[x]) bad = 1; }
            total++; if (bad) { wrong++; if (wrong < 150) printf("BAD font %d picture %d mode %d fgcolor %d pen %d: got %s want %s\n", d, np, mode, fg, pen, got, want); } }
        StripFont(f); noface(&A); }
    printf("%d of %d do not fit\n", wrong, total);
}
/* TextFit: the smallest value of each limit with which one letter still fits, as a distance from the letter's own extent */
static void limits(void)
{
    static const char *names[] = { "MinX", "MaxX", "MinY", "MaxY", "Width", "Height", "box w", "box h" }; int t, i, k, dir; for (t = 0; t < 40; t++) { struct TextFont *f = &A.f.ctf_TF; struct TextExtent te, con, got; UBYTE ch; int how = t & 2 ? 6 | t & 1 : t & 1, style = t >> 2 & 7; seed = t * 37 + 5; face(&A, how, 5 + rn(10), 4 + rn(12), 1); InitRastPort(&rp); SetFont(&rp, f); SetSoftStyle(&rp, style, 7); ch = f->tf_LoChar + rn(A.n); TextExtent(&rp, &ch, 1, &te);
        for (dir = 1; dir > -2; dir -= 2) { printf("how %d %dx%d base %d smear %d style %d dir %d: own w %d h %d x %d..%d y %d..%d:", how, f->tf_XSize, f->tf_YSize, f->tf_Baseline, f->tf_BoldSmear, style, dir, (WORD)te.te_Width, te.te_Height, te.te_Extent.MinX, te.te_Extent.MaxX, te.te_Extent.MinY, te.te_Extent.MaxY);
            for (i = 0; i < 8; i++) { ULONG q = 0; int bw, bh; for (k = -12; k < 13; k++) { con.te_Width = 900; con.te_Height = 900; con.te_Extent.MinX = con.te_Extent.MinY = -900; con.te_Extent.MaxX = con.te_Extent.MaxY = 900; bw = bh = 900; switch (i) { case 0: con.te_Extent.MinX = te.te_Extent.MinX - k; break; case 1: con.te_Extent.MaxX = te.te_Extent.MaxX + k; break; case 2: con.te_Extent.MinY = te.te_Extent.MinY - k; break; case 3: con.te_Extent.MaxY = te.te_Extent.MaxY + k; break; case 4: con.te_Width = te.te_Width + k; break; case 5: con.te_Height = te.te_Height + k; break; case 6: bw = te.te_Extent.MaxX - te.te_Extent.MinX + 1 + k; break; case 7: bh = te.te_Height + k; break; } q = TextFit(&rp, &ch, 1, &got, &con, dir, bw, bh); if (q) break; }
                if (k) { if (k == -12) printf(" %s any", names[i]); else if (k == 13) printf(" %s never", names[i]); else printf(" %s %+d", names[i], k); } }
            printf("\n"); }
        StripFont(f); noface(&A); }
}
/* ClearEOL: modes, pens and masks */
static void wipes(void)
{
    static struct BitMap b4; static UBYTE *m4; int m, p, d, f, g, mk, o, y; m4 = AllocMem(4 * 1024, MEMF_CHIP); seed = 3; face(&A, 0, 8, 8, 1);
    for (d = 1; d < 3; d++) for (m = 0; m < 8; m++) for (mk = 0; mk < 2; mk++) { printf("planes %d mode %d mask %s:", d, m, mk ? "fe" : "ff"); for (f = 0; f < 1 << d; f++) for (g = 0; g < 1 << d; g++) { printf(" f%d b%d ", f, g); for (o = 0; o < 1 << d; o++) { InitBitMap(&b4, d, 64, 64); for (p = 0; p < d; p++) { b4.Planes[p] = m4 + p * 512; memset(b4.Planes[p], o >> p & 1 ? 255 : 0, 512); } InitRastPort(&rp); rp.BitMap = &b4; SetFont(&rp, &A.f.ctf_TF); SetABPenDrMd(&rp, f, g, m); rp.Mask = mk ? 0xfe : 0xff; Move(&rp, 16, 16); ClearEOL(&rp); WaitBlit(); y = 16; { int v = 0; for (p = 0; p < d; p++) v |= (b4.Planes[p][y * 8 + 4] >> 3 & 1) << p; printf("%d", v); } } } printf("\n"); }
}
/* the box TextFit needs backwards, with the numbers of the letters: text order, the last letter is taken first */
static void boxes(void)
{
    int t, i, n; for (t = 0; t < 70; t++) { struct TextFont *f = &A.f.ctf_TF; struct TextExtent te; UBYTE ch[4]; int how = (t % 7) < 2 ? 1 : (t % 7) < 6 ? 7 : 3; seed = t * 41 + 7; face(&A, how, 8, 4 + rn(8), 1); InitRastPort(&rp); SetFont(&rp, f); rp.TxSpacing = t > 60 ? 2 : 0; for (i = 0; i < 3; i++) ch[i] = f->tf_LoChar + rn(A.n); printf("%d:", how); for (i = 0; i < 3; i++) { int k = ch[i] - f->tf_LoChar; printf(" [k%d g%ld s%d]", how & 2 ? A.kern[k] : 0, A.loc[k] & 0xffff, ((WORD *)f->tf_CharSpace)[k] + rp.TxSpacing); }
        for (n = 1; n < 4; n++) { int need[2], d; for (d = 0; d < 2; d++) for (need[d] = 1; need[d] < 200; need[d]++) if (TextFit(&rp, d ? ch + 2 : ch + 3 - n, n, &te, NULL, d ? -1 : 1, need[d], 99) == n) break; printf("  last %d: w %d x %d..%d box %d back %d", n, (WORD)te.te_Width, te.te_Extent.MinX, te.te_Extent.MaxX, need[0], need[1]); if (need[1] != need[0]) printf("*"); } printf("\n"); StripFont(f); noface(&A); }
}
/* bold colour letters, inverse: every pair of neighbours */
static void pairs(void)
{
    static const char seq[] = "0010203112132233"; static struct BitMap b4; static UBYTE *m4; int t, x, y, p, d = 2, np, o; struct TextFont *f = &A.f.ctf_TF; m4 = AllocMem(8 * 16 * 4, MEMF_CHIP); seed = 3; face(&A, 16, 8, 16, d); f->tf_Baseline = 6; A.f.ctf_Depth = d; for (t = 0; t <= A.n; t++) A.loc[t] = 16;
    for (p = 0; p < d; p++) for (y = 0; y < f->tf_YSize * f->tf_Modulo; y++) { UBYTE v = 0; for (x = 0; x < 8; x++) v |= (seq[(y & 1) * 8 + x] - '0' >> p & 1) << (7 - x); A.data[p][y] = v; }
    printf("colours %s smear %d\n", seq, f->tf_BoldSmear);
    for (np = 1; np < 4; np++) for (t = 0; t < 32; t++) { UBYTE ch = 40; int fg = t & 3, pen = t >> 2 & 3, mode = t >> 4 ? 0 : 4; A.f.ctf_Flags = 1; A.f.ctf_Low = 0; A.f.ctf_High = 3; A.f.ctf_FgColor = fg; printf("picture %d mode %d fg %d pen %d", np, mode, fg, pen);
        for (o = 0; o < 4; o++) { InitBitMap(&b4, np, 64, 16); for (p = 0; p < 4; p++) b4.Planes[p] = m4 + p * 128; memset(m4, o & 1 ? 255 : 0, 512); InitRastPort(&rp); rp.BitMap = &b4; SetFont(&rp, f); SetSoftStyle(&rp, o < 2 ? 0 : 2, 7); SetABPenDrMd(&rp, pen, 0, mode); Move(&rp, 16, f->tf_Baseline); Text(&rp, &ch, 1); WaitBlit(); printf(o == 2 ? "   bold " : " "); for (x = 0; x < 16; x++) { int q, v = 0; for (q = 0; q < np; q++) v |= !!(b4.Planes[q][8 + 2 + (x >> 3)] & 128 >> (x & 7)) << q; printf("%x", v); } }
        printf("\n"); }
}
/* TextFit backwards: letter after letter */
static struct Ext model(int, int);
static void back(void)
{
    int t, i, n; for (t = 0; t < 14; t++) { struct TextFont *f = &A.f.ctf_TF; struct TextExtent te; static UBYTE all[64]; int how = t < 9 ? 6 | t & 1 : 9 + 2 * (t & 1); seed = t * 91 + 2; face(&A, how, 8, 8, 1); InitRastPort(&rp); SetFont(&rp, f); for (i = 0; i < 6; i++) all[i] = f->tf_LoChar + rn(A.n); printf("how %d:", how); for (i = 0; i < 6; i++) { int k = all[i] - f->tf_LoChar; printf(" [k%d w%ld s%d]", A.kern[k], A.loc[k] & 0xffff, ((WORD *)f->tf_CharSpace)[k]); } printf("\n");
        for (n = 1; n < 7; n++) { ULONG q = TextFit(&rp, all + 5, n, &te, NULL, -1, 32767, 32767); struct Ext e; printf("  last %d: %ld w %d %d..%d", n, q, (WORD)te.te_Width, te.te_Extent.MinX, te.te_Extent.MaxX); memcpy(str, all + 6 - n, n); len = n; e = model(0, 0); printf("  extent of them w %d %d..%d", e.w, e.x0, e.x1); q = TextFit(&rp, all, n, &te, NULL, 1, 32767, 32767); memcpy(str, all, n); e = model(0, 0); printf("   first %d: %ld w %d %d..%d / %d %d..%d\n", n, q, (WORD)te.te_Width, te.te_Extent.MinX, te.te_Extent.MaxX, e.w, e.x0, e.x1); }
        StripFont(f); noface(&A); }
}
static struct Ext model(int style, int sp)
{
    struct TextFont *f = &A.f.ctf_TF; struct Ext e = { 0, 0, -1 }; int i; 
    for (i = 0; i < len; i++) { int c = str[i], k = c < f->tf_LoChar || c > f->tf_HiChar ? A.n : c - f->tf_LoChar, w = A.loc[k] & 0xffff, s = f->tf_CharSpace ? ((WORD *)f->tf_CharSpace)[k] : f->tf_XSize, r = f->tf_CharKern ? A.kern[k] : 0; int a = e.w + r, z = a + w - 1; if (a < e.x0) e.x0 = a; if (z > e.x1) e.x1 = z; if (e.w < e.x0) e.x0 = e.w; if (e.w - 1 > e.x1) e.x1 = e.w - 1; e.w += r + s + sp; }
    if (e.x0 > 0) e.x0 = 0; if (e.w - 1 > e.x1) e.x1 = e.w - 1; if (e.w < e.x0) e.x0 = e.w; if (style & FSF_BOLD) e.x1 += f->tf_BoldSmear; if (style & FSF_ITALIC) e.x1 += f->tf_Baseline >> 1, e.x0 -= f->tf_YSize - f->tf_Baseline + 1 >> 1; return e;
}
static void fields(void)
{
    int i, how; for (how = 0; how < 32; how += 1) { struct TextFont *f = &A.f.ctf_TF; struct TextFontExtension *x; ULONG m; int st; seed = how + 5; if (how & 4 && how & 8) continue; face(&A, how, 9, 7, 2); f->tf_Style |= how & 3; if (how & 4) f->tf_CharSpace = NULL; InitRastPort(&rp); rp.TxFlags = 0x5a; rp.TxSpacing = 3; rp.AlgoStyle = 7; m = AvailMem(0); SetFont(&rp, f);
        printf("how %2d style %02x flags %02x: AlgoStyle %x TxFlags %x TxHeight %d TxWidth %d TxBaseline %d TxSpacing %d ask %lx", how, f->tf_Style, f->tf_Flags, rp.AlgoStyle, rp.TxFlags, rp.TxHeight, rp.TxWidth, rp.TxBaseline, rp.TxSpacing, AskSoftStyle(&rp)); printf(" set all %lx %x", SetSoftStyle(&rp, 255, 255), rp.AlgoStyle); printf(" flags %x", rp.TxFlags); printf(" set 0,2: %lx %x flags %x", SetSoftStyle(&rp, 0, 2), rp.AlgoStyle, rp.TxFlags); st = f->tf_Style; printf(" mem %ld style %x space %d kern %d", m - AvailMem(0), st, f->tf_CharSpace == (APTR)A.space ? 1 : f->tf_CharSpace ? 2 : 0, f->tf_CharKern == (APTR)A.kern ? 1 : f->tf_CharKern ? 2 : 0);
        x = (struct TextFontExtension *)f->tf_Extension; if (x) printf(" ext %x %x %x back %d port %lx tags %lx S %d K %d", x->tfe_MatchWord, x->tfe_Flags0, x->tfe_Flags1, x->tfe_BackPtr == f, (ULONG)x->tfe_OrigReplyPort, (ULONG)x->tfe_Tags, x->tfe_OFontPatchS != 0, x->tfe_OFontPatchK != 0); printf("\n"); StripFont(f); printf("   stripped: ext %lx mem %ld space %d\n", (ULONG)f->tf_Extension, m - AvailMem(0), f->tf_CharSpace == (APTR)A.space ? 1 : f->tf_CharSpace ? 2 : 0); noface(&A); }
    (void)i;
}
static void rest(void)
{
    int t, i; for (t = 0; t < 12; t++) { struct TextFont *f = &A.f.ctf_TF; struct TextFontExtension *x; int how = t & 1 ? 4 : t & 2 ? 6 : 5; seed = t * 77 + 3; face(&A, how, 6, 8, 1); if (t & 4) f->tf_CharSpace = NULL; if (t & 8) f->tf_CharKern = NULL; printf("how %d n %d space %d kern %d:", how, A.n, f->tf_CharSpace != 0, f->tf_CharKern != 0); InitRastPort(&rp); SetFont(&rp, f); x = (void *)f->tf_Extension; for (i = A.n - 2; i <= A.n; i++) { UBYTE c = f->tf_LoChar + i; printf(" %d(%ld,%d,%d)", TextLength(&rp, &c, 1), A.loc[i] & 0xffff, A.space[i], A.kern[i]); } if (f->tf_CharSpace) printf(" space %d %d %d", ((WORD *)f->tf_CharSpace)[A.n - 2], ((WORD *)f->tf_CharSpace)[A.n - 1], ((WORD *)f->tf_CharSpace)[A.n]); if (f->tf_CharKern) printf(" kern %d %d %d", ((WORD *)f->tf_CharKern)[A.n - 2], ((WORD *)f->tf_CharKern)[A.n - 1], ((WORD *)f->tf_CharKern)[A.n]); printf(" word %x at %lx S %lx K %lx\n", x->tfe_MatchWord, (ULONG)x, (ULONG)x->tfe_OFontPatchS, (ULONG)x->tfe_OFontPatchK); StripFont(f); noface(&A); }
}
static void extent(int n)
{
    int t, shown = 0; static int bad[64], all[64]; for (t = 0; t < n; t++) { int how, st, sp; struct TextExtent te; struct Ext e; WORD l; seed = t * 7919 + 1; for (l = 0; l < 4; l++) rnd(); how = rn(2) + 2 * rn(2) + 4 * rn(2) + (rn(6) ? 0 : 8) + (rn(4) ? 0 : 32); if (!face(&A, how, 4 + rn(12), 4 + rn(12), 1)) break; st = rn(2) ? 0 : rn(8); sp = rn(3) ? 0 : rn(5); InitRastPort(&rp); SetFont(&rp, &A.f.ctf_TF); SetSoftStyle(&rp, st, 7); rp.TxSpacing = sp; chars(12);
        l = TextLength(&rp, str, len); TextExtent(&rp, str, len, &te); e = model(st, sp); { int c = (st & 6) >> 1 | (sp ? 4 : 0) | (how & 8 ? 8 : 0) | (how & 5 ? 16 : 0) | (how & 32); BOOL b = l != e.w || te.te_Extent.MinX != e.x0 || te.te_Extent.MaxX != e.x1 || (WORD)te.te_Width != e.w; all[c]++; bad[c] += b;
        if (b && shown++ < 14) { int i; printf("%d how %d style %d sp %d xsize %d base %d/%d smear %d: len %d width %d ext %d..%d y %d..%d h %d; model %d %d..%d:", t, how, st, sp, A.f.ctf_TF.tf_XSize, A.f.ctf_TF.tf_Baseline, A.f.ctf_TF.tf_YSize, A.f.ctf_TF.tf_BoldSmear, l, (WORD)te.te_Width, te.te_Extent.MinX, te.te_Extent.MaxX, te.te_Extent.MinY, te.te_Extent.MaxY, te.te_Height, e.w, e.x0, e.x1); for (i = 0; i < len; i++) { int k = str[i] - A.f.ctf_TF.tf_LoChar; if (k < 0 || k >= A.n) k = A.n; printf(" [k%d w%ld s%d]", A.f.ctf_TF.tf_CharKern ? A.kern[k] : 0, A.loc[k] & 0xffff, A.f.ctf_TF.tf_CharSpace ? A.space[k] : A.f.ctf_TF.tf_XSize); } printf("\n"); } }
        StripFont(&A.f.ctf_TF); noface(&A); }
    for (t = 0; t < 64; t++) if (all[t]) printf("%s%s%s%s%s%s: %d of %d not as the model\n", t & 1 ? "bold " : "", t & 2 ? "italic " : "", t & 4 ? "spacing " : "", t & 8 ? "reverse " : "", t & 16 ? "uneven " : "", t & 32 ? "empty " : "", bad[t], all[t]);
}
/* one plane, JAM1: a picture of the letters, against the model */
static UBYTE want[40][W]; static void put(int x, int y) { if (x >= 0 && x < W && y >= 0 && y < 40) want[y][x] = 1; }
static BOOL under; static void draw(int n)
{
    int t, shown = 0; static int bad[64], all[64]; for (t = 0; t < n; t++) { int how, st, sp, i, x, y, cx = 200, X; struct TextFont *f = &A.f.ctf_TF; struct Ext e; int c; BOOL b = FALSE; seed = t * 7919 + 1; for (i = 0; i < 4; i++) rnd(); how = rn(2) + 2 * rn(2) + 4 * rn(2) + (rn(6) ? 0 : 8) + (rn(4) ? 0 : 32); if (!face(&A, how, 4 + rn(12), 4 + rn(12), 1)) break; st = rn(3) ? 1 << rn(3) : rn(8); if (!rn(3)) st = 0; sp = rn(3) ? 0 : rn(5); InitRastPort(&rp); rp.BitMap = &bm; SetFont(&rp, f); SetSoftStyle(&rp, st, 7); rp.TxSpacing = sp; chars(8); e = model(st, sp);
        SetRast(&rp, 0); SetABPenDrMd(&rp, 1, 0, JAM1); Move(&rp, cx, 20 + f->tf_Baseline); Text(&rp, str, len); WaitBlit(); memset(want, 0, sizeof(want)); X = cx;
        for (i = 0; i < len; i++) { int ch = str[i], k = ch < f->tf_LoChar || ch > f->tf_HiChar ? A.n : ch - f->tf_LoChar, w = A.loc[k] & 0xffff, o = A.loc[k] >> 16, r = f->tf_CharKern ? A.kern[k] : 0; for (y = 0; y < f->tf_YSize; y++) for (x = 0; x < w; x++) if (A.data[0][y * f->tf_Modulo + (o + x >> 3)] & 128 >> (o + x & 7)) { int q = st & 4 ? (f->tf_Baseline - y) >> 1 : 0; put(X + r + x + q, y); if (st & 2) put(X + r + x + q + f->tf_BoldSmear, y); } X += r + (f->tf_CharSpace ? ((WORD *)f->tf_CharSpace)[k] : f->tf_XSize) + sp; }
        if (under && st & 1) { int q = f->tf_Baseline + 1 < f->tf_YSize ? f->tf_Baseline + 1 : f->tf_Baseline; printf("%d style %d base %d/%d sp %d how %d width %d ext %d..%d\n", t, st, f->tf_Baseline, f->tf_YSize, sp, how, X - cx, e.x0, e.x1); for (y = q - 1; y <= q + 1; y++) { for (x = cx - 14; x < cx + 95; x++) putchar(want[y][x] ? '#' : '.'); printf(" letters %d\n", y - f->tf_Baseline); for (x = cx - 14; x < cx + 95; x++) putchar(mem[(y + 20) * ROW + (x >> 3)] & 128 >> (x & 7) ? '#' : '.'); printf(" 3.1\n"); } StripFont(f); noface(&A); if (++shown > 9) return; continue; }
        if (st & 1 && f->tf_Baseline + 1 < f->tf_YSize) { static UBYTE g[W]; UBYTE *q = want[f->tf_Baseline + 1]; memcpy(g, q, W); for (x = cx + e.x0; x <= cx + e.x1; x++) if (x > 0 && x < W - 1 && !g[x - 1] && !g[x] && !g[x + 1]) q[x] = 1; }
        for (y = 0; y < 40 && !b; y++) for (x = 0; x < W; x++) if (!!(mem[(y + 20) * ROW + (x >> 3)] & 128 >> (x & 7)) != want[y][x]) { b = TRUE; break; } if (rp.cp_x != X) b = TRUE;
        c = st | (sp ? 8 : 0) | (how & 8 ? 16 : 0) | (how & 5 ? 32 : 0); all[c]++; bad[c] += b;
        if (b && shown++ < 7) { printf("%d how %d style %d sp %d base %d/%d smear %d cp %d, model %d\n", t, how, st, sp, f->tf_Baseline, f->tf_YSize, f->tf_BoldSmear, rp.cp_x, X); for (y = 0; y < f->tf_YSize + 1; y++) { for (x = cx - 12; x < cx + 100; x++) { int g = !!(mem[(y + 20) * ROW + (x >> 3)] & 128 >> (x & 7)), h = want[y][x]; putchar(g && h ? '#' : g ? 'R' : h ? 'm' : '.'); } printf("\n"); } }
        StripFont(f); noface(&A); }
    for (t = 0; t < 64; t++) if (all[t]) printf("%s%s%s%s%s%s: %d of %d not as the model\n", t & 1 ? "underlined " : "", t & 2 ? "bold " : "", t & 4 ? "italic " : "", t & 8 ? "spacing " : "", t & 16 ? "reverse " : "", t & 32 ? "uneven " : "", bad[t], all[t]);
}
void __chkabort(void) { }
int main(int c, char **v)
{
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); mem = AllocMem(ROW * H, MEMF_CHIP | MEMF_CLEAR); InitBitMap(&bm, 1, W, H); bm.Planes[0] = mem;
    if (c > 1) { int n = c > 2 ? atoi(v[2]) : 100; if (v[1][0] == 'f') fields(); if (v[1][0] == 'e') extent(n); if (v[1][0] == 'r') rest(); if (v[1][0] == 'l') lists(); if (v[1][0] == 'w') weigh(); if (v[1][0] == 'm') more(); if (v[1][0] == 'b') back(); if (v[1][0] == 'p') deep(); if (v[1][0] == 'n') pairs(); if (v[1][0] == 's') limits(); if (v[1][0] == 'q') boxes(); if (v[1][0] == 'z') wipes(); if (v[1][0] == 'c') colour(); if (v[1][0] == 'd') draw(n); if (v[1][0] == 'u') under = TRUE, draw(n); }
    WaitBlit(); FreeMem(mem, ROW * H); printf("ended\n"); return 0;
}
