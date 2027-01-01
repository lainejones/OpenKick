/* SPDX-License-Identifier: MPL-2.0 */
/* textcmp rnd FROM TO [KIND]   text and fonts: 3.1's and ours, the same random calls in two equal worlds
 *                              KIND: 0 Text 1 Text far 2 TextExtent 3 TextFit 4 FontExtent 5 ClearEOL 6 ClearScreen 7 colour Text; 10 and more: only fonts with equal widths, and spacing; 20 letters of 8 pixels on byte boundaries; 21 equal widths of 1 to 17, no style
 * textcmp fonts                the list of fonts
 * textcmp speed plain|layer    the time of both */
#include "gfxworld.h"
#include "fonts.h"
static BOOL touched(void);
static const char *names[] = { "Text", "Text far", "TextExtent", "TextFit", "FontExtent", "ClearEOL", "ClearScreen", "colour Text" };
static struct Face A[2]; static int only = -1, shown; static UBYTE str[256]; static int len;
static void chars(const struct Face *a, int most) { int i; len = rn(20) ? 1 + rn(most) : 0; for (i = 0; i < 256; i++) str[i] = rn(12) ? a->f.ctf_TF.tf_LoChar + rn(a->n) : rnd(); }
static void picture(void)
{
    int x, y, n = 0, x0 = LW, k; for (k = 0; k < 2; k++) image(k, new_[k]); for (y = 0; y < LH; y++) for (x = 0; x < x0; x++) if (new_[0][y][x] != new_[1][y][x]) x0 = x; x0 = x0 > 20 ? x0 - 20 : 0; printf("from column %d\n", x0); for (y = 0; y < LH && n < 14; y++) { for (x = 0; x < LW && new_[0][y][x] == new_[1][y][x]; x++) ; if (x == LW) continue; n++; printf("%3d ", y); for (x = x0; x < LW && x < x0 + 110; x++) { int a = new_[0][y][x], b = new_[1][y][x]; putchar(a == 255 ? ' ' : a == b ? a == old[y][x] ? '.' : '#' : a == old[y][x] ? 'o' : b == old[y][x] ? 'r' : 'X'); } printf("\n"); }
}
static int told; static void test(int t)
{
    static const int kinds[] = { 0, 0, LAYERSIMPLE, LAYERSMART, LAYERSUPER }; int i, j, k; seed = t * 7919 + 3; for (j = 0; j < 5; j++) rnd(); kind = kinds[t % 5]; if (!world()) { gone(); return; }
    for (j = 0; j < 14; j++) {
        static const UBYTE modes[] = { 1, 0, 1, 2, 3, 4, 5, 6, 7 }; BOOL eq = only == 21, plain = eq || only == 20 || only < 0 && !rn(4); int op = plain ? rn(2) : only >= 10 ? only - 10 : only >= 0 ? only : rn(8), how = eq ? 32 * !rn(3) : plain ? 64 : only >= 10 ? 32 * rn(2) : rn(2) * (1 + rn(3)) + 4 * !rn(3) + 8 * !rn(6) + 32 * !rn(6) + (op == 7 ? 16 : 0), ys = plain ? (rn(2) ? 8 : 1 + rn(14)) : 4 + rn(14), xs = eq ? 1 + rn(17) : plain ? 8 : 4 + rn(14), dep = 1 + rn(4), f = rnd(), g = rnd(), m = modes[rn(9)], mk = rn(3) ? 255 : rnd(), st = plain || rn(2) ? 0 : rn(8), sp = plain ? 0 : only >= 10 ? rn(6) - 4 : rn(4) ? 0 : rn(5) - (rn(3) ? 0 : 2), cx, cy, bw = rn(200), bh = rn(24), dir = 1, fl = 0, co = rn(3); struct TextExtent te[2], con; LONG r[2]; ULONG s0 = seed; BOOL diff;
        for (k = 0; k < 2; k++) { seed = s0; if (!face(&A[k], how, ys, xs, dep)) { printf("no memory\n"); return; } fl = rn(2); if (how & 16) { A[k].f.ctf_Flags ^= fl; if (rn(4) == 0) A[k].f.ctf_FgColor = 255; } }
        chars(&A[0], 14); if (op == 1) { cx = rn(3) ? rn(LW * 3) - LW : rn(30000) - 15000; cy = rn(3) ? rn(LH * 3) - LH : rn(3000) - 1500; if (!kind) cx = rn(LW + 40) - 40, cy = rn(LH), op = 0; } else { cx = rn(LW); cy = A[0].f.ctf_TF.tf_Baseline + rn(LH - ys); }
        if (rn(9) == 0) { bw = 0x7fff; bh = 0x7fff; } con.te_Extent.MinX = -rn(12); con.te_Extent.MaxX = rn(200); con.te_Extent.MinY = -rn(30); con.te_Extent.MaxY = rn(20); con.te_Width = rn(200); con.te_Height = rn(30); if (!rn(3) && !(how & 8)) dir = -1; if (op == 6 && kind == LAYERSUPER) op = 5; if ((op == 5 || op == 6) && S[0].bm.pad && (!kind || S[0].bm.Depth == 1)) op = 2;        /* 3.1: past the end of an interleaved picture without a layer; with one plane it does nothing at all; */ /* nonsense backwards with letters from right to left, and in super bitmap layers a corner of the wrong size */
        if (told > 1) printf("font %d %dx%d n %d base %d at", how, xs, ys, A[0].n, A[0].f.ctf_TF.tf_Baseline);
        for (k = 0; k < 2; k++) { struct RastPort *rp = &S[k].rp; if (told > 1) printf(" set %d", k); SIDE(k); SetFont(rp, &A[k].f.ctf_TF); SetSoftStyle(rp, st, 7); rp->TxSpacing = sp; { struct TextFontExtension *x = (void *)A[k].f.ctf_TF.tf_Extension; if (!k && x->tfe_OFontPatchS) for (i = 0; i < 256; i++) if (str[i] < A[0].f.ctf_TF.tf_LoChar || str[i] > A[0].f.ctf_TF.tf_HiChar) str[i] = A[0].f.ctf_TF.tf_LoChar; }                /* 3.1's table is one too short: garbage for the letter that stands for unknown ones */
            if (told > 1) printf(" pens"); SIDE(0); SetABPenDrMd(rp, f, g, m); rp->Mask = mk; Move(rp, cx, cy); rp->Flags &= ~AREAOUTLINE; rp->AreaPtrn = NULL; }
        if (!kind && (op == 0 || op == 7)) for (;;) { SIDE(0); TextExtent(&S[0].rp, str + 64, len, &te[0]); if (cx + te[0].te_Extent.MinX < 0) cx = -te[0].te_Extent.MinX; if (cx + te[0].te_Extent.MaxX >= W) cx = W - 1 - te[0].te_Extent.MaxX; if (cx + te[0].te_Extent.MinX >= 0) { S[0].rp.cp_x = S[1].rp.cp_x = cx; break; } len--; }        /* 3.1 goes on in the next row */
        image(0, old); memset(te, 0x33, sizeof(te));
        if (told) printf("%d/%d %s kind %d font %d %dx%d style %d sp %d at %d,%d len %d mask %x mode %d\n", t, j, names[op], kind, how, xs, ys, st, sp, cx, cy, len, mk & 255, m);
        for (k = 0; k < 2; k++) { struct RastPort *rp = &S[k].rp; if (told > 1) printf("go %d inter %d %dx%d ", k, S[0].bm.pad != 0, W, H); SIDE(k); r[k] = 0; switch (op) { case 0: case 1: case 7: Text(rp, str + 64, len); break; case 2: r[k] = TextLength(rp, str + 64, len); TextExtent(rp, str + 64, len, &te[k]); break; case 3: r[k] = TextFit(rp, str + 64, len, &te[k], co ? &con : NULL, dir, bw, bh); break; case 4: FontExtent(rp->Font, &te[k]); break; case 5: ClearEOL(rp); break; case 6: ClearScreen(rp); break; } WaitBlit(); }
        if (told > 1) printf("compare "); looks++; quiet = TRUE; { APTR a = S[1].rp.Font; S[1].rp.Font = S[0].rp.Font; diff = compare() | touched() | (r[0] != r[1]) | !!memcmp(&te[0], &te[1], sizeof(te[0]));
        if (diff) { bad++; shown++; quiet = FALSE; printf("DIFFERS %d/%d %s kind %d mode %d pens %x %x mask %x font %d %dx%d base %d smear %d style %d sp %d at %d,%d len %d size %dx%dx%d results %ld %ld", t, j, names[op], kind, m, f & 255, g & 255, mk & 255, how, xs, ys, A[0].f.ctf_TF.tf_Baseline, A[0].f.ctf_TF.tf_BoldSmear, st, sp, cx, cy, len, LW, LH, D, r[0], r[1]);
            if (op > 1 && op < 5) { if (op == 3) printf(" dir %d box %d %d with %d: w %d h %d %d..%d %d..%d", dir, bw, bh, co, con.te_Width, con.te_Height, con.te_Extent.MinX, con.te_Extent.MaxX, con.te_Extent.MinY, con.te_Extent.MaxY); for (k = 0; k < 2; k++) printf(" %s w %d h %d x %d..%d y %d..%d", k ? "ours" : " rom", (WORD)te[k].te_Width, te[k].te_Height, te[k].te_Extent.MinX, te[k].te_Extent.MaxX, te[k].te_Extent.MinY, te[k].te_Extent.MaxY); } if (op == 7) printf(" depth %d fg %d map %d", dep, A[0].f.ctf_FgColor, A[0].f.ctf_Flags); printf("\n"); compare(); if (op != 2 && op != 3 && op != 4 && shown < 5) picture(); } S[1].rp.Font = a; }
        for (k = 0; k < 2; k++) { if (told > 1) printf("strip %d ", k); SIDE(k); StripFont(&A[k].f.ctf_TF); noface(&A[k]); memset(&S[k].rp.Font, 0, 4); } if (diff) break; (void)i;
    }
    gone();
}
static void fonts(void)
{
    int k, i, t; static UBYTE log[2][4000]; static struct MsgPort *mp[2];
    for (k = 0; k < 2; k++) { int o = 0; static struct Face B[6]; struct TextFont *open[40]; mp[k] = CreateMsgPort(); SIDE(k); seed = 4711; for (i = 0; i < 6; i++) { struct TextFont *f = &B[i].f.ctf_TF; static struct TagItem q[2] = { { TA_DeviceDPI, 0x640032 }, { TAG_DONE } }; face(&B[i], rn(8), 6 + rn(9), 5 + rn(8), 1); f->tf_Extension = mp[k]; f->tf_Style = rn(3) ? 0 : rn(8); f->tf_Flags |= rn(2) << 6; f->tf_Message.mn_Node.ln_Pri = rn(3) - 1; if (i & 1) ExtendFont(f, i & 2 ? q : NULL); AddFont(f); if (k) printf("%d style %x flags %x pri %d tagged %d\n", f->tf_YSize, f->tf_Style, f->tf_Flags, f->tf_Message.mn_Node.ln_Pri, i & 1 && i & 2); }
        for (t = 0; t < 400; t++) { struct TTextAttr a; struct TextFont *f; static struct TagItem q[2] = { { TA_DeviceDPI, 0 }, { TAG_DONE } }; a.tta_Name = rn(9) ? "made.font" : "topaz.font"; a.tta_YSize = 3 + rn(16); a.tta_Style = rn(3) ? 0 : rn(8); a.tta_Flags = (rn(4) ? 0 : 0x40) | (rn(9) ? 0 : 4); q[0].ti_Data = (ULONG)(20 + rn(200)) << 16 | 20 + rn(200); a.tta_Tags = q; if (rn(2)) a.tta_Style |= FSF_TAGGED; f = OpenFont((APTR)&a); log[k][o++] = f ? f->tf_YSize : 0; if (k && log[0][o - 1] != log[1][o - 1]) printf("%s %d style %x flags %x dpi %lx: rom %d ours %d\n", a.tta_Name, a.tta_YSize, a.tta_Style, a.tta_Flags, q[0].ti_Data, log[0][o - 1], log[1][o - 1]); log[k][o++] = f ? f->tf_Style | (f->tf_Flags & 0x40) : 0; if (k && log[0][o - 1] != log[1][o - 1]) printf("%s %d style %x flags %x dpi %lx: rom %d style %d ours %d\n", a.tta_Name, a.tta_YSize, a.tta_Style, a.tta_Flags, q[0].ti_Data, log[0][o - 2], log[0][o - 1], log[1][o - 1]); if (f) CloseFont(f); }
        for (i = 0; i < 6; i++) { struct TextAttr a = { "made.font", 5 + i, 0, 0 }; open[i] = OpenFont(&a); log[k][o++] = open[i] ? open[i]->tf_YSize : 0; }
        for (i = 0; i < 6; i++) { struct TextFont *f = &B[i].f.ctf_TF; RemFont(f); log[k][o++] = f->tf_Flags; log[k][o++] = f->tf_Accessors; log[k][o++] = f->tf_Message.mn_Node.ln_Type; log[k][o++] = GetMsg(mp[k]) == (APTR)f; log[k][o++] = f->tf_Extension == mp[k]; }
        for (i = 0; i < 6; i++) if (open[i]) { CloseFont(open[i]); log[k][o++] = GetMsg(mp[k]) != 0; log[k][o++] = open[i]->tf_Extension == mp[k]; } log[k][o++] = 77;
        for (i = 0; i < 6; i++) noface(&B[i]); len = o; }
    for (i = 0, t = 0; i < len; i++) if (log[0][i] != log[1][i] && t++ < 20) printf("answer %d: rom %d ours %d\n", i, log[0][i], log[1][i]); printf("fonts: %d answers, %d differ\n", len, t);
}
/* the copy of the library has a copied list header: here ours works on the real list, one side after the other */
static ULONG now(void) { struct DateStamp d; DateStamp(&d); return d.ds_Minute * 3000 + d.ds_Tick; }
static void speed(int n)
{
    int k, i; seed = 5; bigworld = TRUE; kind = n ? LAYERSMART : 0; if (!world()) return; seed = 9; face(&A[0], 3, 12, 9, 1); seed = 9; face(&A[1], 3, 12, 9, 1); memset(str, 'e', 256); for (i = 0; i < 256; i++) str[i] = 40 + i % 50;
    if (n == 2) { struct RastPort *rp = &S[1].rp; struct TextAttr ta = { "topaz.font", 8, 0, 0 }; SIDE(1); SetFont(rp, OpenFont(&ta)); SetABPenDrMd(rp, 1, 0, JAM1); for (;;) { Move(rp, 3, 12); Text(rp, str, 1); } }
    for (k = 0; k < 2; k++) { ULONG t; struct RastPort *rp = &S[k].rp; struct TextFont *tz; struct TextAttr ta = { "topaz.font", 8, 0, 0 }; SIDE(k); tz = OpenFont(&ta); printf("%s %s %dx%dx%d:", n ? "layer" : "plain", k ? "ours" : "rom ", LW, LH, D);
#define T(name, count, what) t = now(); for (i = 0; i < count; i++) { what; } WaitBlit(); printf(" %s %ld", name, now() - t)
#define TEXTS(mode, s, c) SetDrMd(rp, mode); T(s " one", 4000, Move(rp, 3 + (i & 15), 12); Text(rp, str, 1)); T("line", 1500, Move(rp, 3, 12); Text(rp, str, c)); T("line at 8", 1500, Move(rp, 8, 12); Text(rp, str, c))
        SetABPenDrMd(rp, 1, 0, JAM1); SetFont(rp, tz); TEXTS(JAM1, "topaz jam1", 18); TEXTS(JAM2, "jam2", 18); rp->Mask = 1; TEXTS(JAM2, "1 plane", 18); rp->Mask = 255; SetSoftStyle(rp, FSF_BOLD, 7); T("bold", 1000, Move(rp, 3, 12); Text(rp, str, 18)); SetSoftStyle(rp, FSF_ITALIC, 7); T("italic", 1000, Move(rp, 3, 12); Text(rp, str, 18)); SetSoftStyle(rp, FSF_UNDERLINED, 7); T("underlined", 1000, Move(rp, 3, 12); Text(rp, str, 18));
        T("TextLength", 4000, TextLength(rp, str, 40)); T("TextExtent", 2000, struct TextExtent e; TextExtent(rp, str, 40, &e)); T("TextFit", 1000, struct TextExtent e; TextFit(rp, str, 40, &e, NULL, 1, 200, 20)); T("OpenFont", 4000, CloseFont(OpenFont(&ta))); SetFont(rp, &A[k].f.ctf_TF); T("prop line", 1000, Move(rp, 3, 12); Text(rp, str, 14)); T("length", 4000, TextLength(rp, str, 40)); T("extent", 2000, struct TextExtent e; TextExtent(rp, str, 40, &e)); T("ClearEOL", 2000, Move(rp, 9, 12); ClearEOL(rp)); printf("\n"); SetFont(rp, tz); StripFont(&A[k].f.ctf_TF); CloseFont(tz); }
    gone(); noface(&A[0]); noface(&A[1]);
}
void __chkabort(void) { }
/* the room where Text() puts the letters together (nreserved[3]), with a zone behind it that nobody may touch */
#define ZONE 3000
static ULONG *letters;
static void guard(void) { WORD i; if (!(letters = AllocMem(4 + 82 * 12 + ZONE * 4, MEMF_CHIP | MEMF_CLEAR))) return; letters[0] = 0x4f4b7478; for (i = 0; i < ZONE; i++) letters[247 + i] = 0x12345678; ours->nreserved[3] = (ULONG)letters; }
static BOOL touched(void) { WORD i; BOOL bad = FALSE; if (letters) for (i = 0; i < ZONE; i++) if (letters[247 + i] != 0x12345678) { letters[247 + i] = 0x12345678; bad = TRUE; } if (bad) printf("DIFFERS: written behind the letters' room\n"); return bad; }
int main(int c, char **v)
{
    int i; setvbuf(stdout, NULL, _IOLBF, 0); rom = GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39); LayersBase = OpenLibrary("layers.library", 39); dirty = c > 1 && !strcmp(v[1], "rnd"); ours = copy(); guard();
    for (i = 0; i < 2; i++) { S[i].mem = AllocMem(SIZE, MEMF_CHIP); S[i].smem = AllocMem(SIZE, MEMF_CHIP); S[i].supmem = AllocMem(SIZE, MEMF_CHIP); S[i].mask = AllocMem(SIZE, MEMF_CHIP); S[i].pat = AllocMem(256, MEMF_CHIP); if (!S[i].pat || !S[i].mask) { printf("no memory\nended\n"); return 20; } }
    if (c > 3 && !strcmp(v[1], "rnd")) { ULONG m = 0, t0 = now(); if (c > 4) only = atoi(v[4]); told = c > 5 ? atoi(v[5]) : 0; if (told > 1) setvbuf(stdout, NULL, _IONBF, 0); for (i = atoi(v[2]); i < atoi(v[3]) && shown < 9 && now() - t0 < 1500; i++) { test(i); if (i == atoi(v[2]) + 5) m = AvailMem(0); } if (m && AvailMem(0) + 200 < m) printf("%ld bytes less\n", m - AvailMem(0)); printf("%ld differences, %ld looks\n", bad, looks); }
    if (c > 1 && !strcmp(v[1], "fonts")) fonts(); if (c > 1 && !strcmp(v[1], "speed")) speed(c > 2 ? v[2][0] == 'l' ? 1 : v[2][0] == 'e' ? 2 : 0 : 0);
    SIDE(0); WaitBlit(); for (i = 0; i < 2; i++) { FreeMem(S[i].mem, SIZE); FreeMem(S[i].smem, SIZE); FreeMem(S[i].supmem, SIZE); FreeMem(S[i].mask, SIZE); FreeMem(S[i].pat, 256); }
    printf("ended\n"); return 0;
}
