/* SPDX-License-Identifier: MPL-2.0 */
/* made-up fonts with random letters, for textmap.c and textcmp.c. seed, rn(), rnd() come from the program */
#include <graphics/text.h>
#define HI 70
struct Face { struct ColorTextFont f; ULONG loc[HI]; WORD space[HI], kern[HI]; UBYTE *data[8]; LONG size; int n; };
/* how: 1 proportional, 2 kerning, 4 wide letters (reach over their cell), 8 from right to left, 16 colour, 32 letters of no width */
/* how & 64: letters on byte boundaries like topaz's, with xsize 8 what Text() has a short way for */
static BOOL face(struct Face *a, int how, int ysize, int xsize, int depth)
{
    int i, p, bits = 0, n = 6 + rn(HI - 8); struct TextFont *f = &a->f.ctf_TF; memset(a, 0, sizeof(*a)); a->n = n;
    for (i = 0; i <= n; i++) { int w = how & 1 ? 1 + rn(xsize * 2) : xsize; if (how & 4) w += rn(xsize); if (how & 32 && !rn(5)) w = 0; if (!(how & 64) && !rn(4)) bits += rn(9); a->loc[i] = (ULONG)bits << 16 | w; bits += w;
        a->space[i] = how & 1 ? (rn(3) ? w : 1 + rn(xsize * 2)) : xsize; a->kern[i] = how & 2 ? rn(7) - 3 : 0; if (how & 8) { a->space[i] = -a->space[i]; if (how & 2) a->kern[i] = rn(7) - 3 - (rn(2) ? w : 0); } }
    f->tf_Message.mn_Node.ln_Name = "made.font"; f->tf_Message.mn_Node.ln_Type = NT_FONT; f->tf_Message.mn_Length = how & 16 ? sizeof(struct ColorTextFont) : sizeof(struct TextFont); f->tf_YSize = ysize; f->tf_XSize = xsize; f->tf_Baseline = rn(ysize); if (rn(3)) f->tf_Baseline = ysize * 3 / 4; if (f->tf_Baseline >= ysize) f->tf_Baseline = ysize - 1; f->tf_BoldSmear = rn(4) ? 1 : rn(4);
    f->tf_Flags = (how & 1 ? FPF_PROPORTIONAL : 0) | (how & 8 ? FPF_REVPATH : 0); f->tf_LoChar = 32 + rn(5); f->tf_HiChar = f->tf_LoChar + n - 1; f->tf_Modulo = (bits + 15 >> 4) * 2 + (rn(3) ? 0 : 2); if (how & 64 && rn(2)) f->tf_Modulo = 192; f->tf_CharLoc = a->loc; f->tf_CharSpace = how & 11 ? a->space : NULL; f->tf_CharKern = how & 11 ? a->kern : NULL;
    a->size = (LONG)f->tf_Modulo * ysize + 4 & ~3; if (!(how & 16)) depth = 1;
    for (p = 0; p < depth; p++) { if (!(a->data[p] = AllocMem(a->size, MEMF_CHIP))) return FALSE; for (i = 0; i < a->size; i++) a->data[p][i] = rnd() >> 3 | (rn(3) ? 0 : rnd()); a->f.ctf_CharData[p] = a->data[p]; }
    f->tf_CharData = a->data[0]; if (how & 16) { f->tf_Style |= FSF_COLORFONT; a->f.ctf_Flags = CT_COLORFONT; a->f.ctf_Depth = depth; a->f.ctf_FgColor = rn(1 << depth); a->f.ctf_Low = 0; a->f.ctf_High = (1 << depth) - 1; a->f.ctf_PlanePick = (1 << depth) - 1; }
    return TRUE;
}
static void noface(struct Face *a) { int p; for (p = 0; p < 8; p++) if (a->data[p]) FreeMem(a->data[p], a->size); }
