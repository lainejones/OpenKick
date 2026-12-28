/* SPDX-License-Identifier: MPL-2.0 */
/* graphics.library: the font in the ROM in its two sizes, and what the start does besides g_start */
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/text.h>
#include "graphics.h"
BOOL g_start(struct GfxBase *GfxBase, BOOL run); void g_AddFont(register struct TextFont *f R(a1), register struct GfxBase *GfxBase R(a6)); ULONG g_ExtendFont(register struct TextFont *f R(a0), register const struct TagItem *t R(a1), register struct GfxBase *GfxBase R(a6));
extern const UWORD g_topaz8[], g_topaz8mod, g_topaz9[], g_topaz9mod; extern const ULONG g_topaz8loc[], g_topaz9loc[];
/* the pictures stay in the ROM, the head is in RAM: programs count in it */
static struct TextFont *font(struct GfxBase *GfxBase, UWORD high, UWORD wide, const UWORD *data, UWORD mod, const ULONG *loc, BYTE pri)
{
    static const struct TagItem square[] = { { TA_DeviceDPI, 100 << 16 | 50 }, { TAG_DONE } }; struct TextFont *f = AllocVec(sizeof(*f), MEMF_PUBLIC | MEMF_CLEAR); if (!f) return NULL;
    f->tf_Message.mn_Node.ln_Name = "topaz.font"; f->tf_Message.mn_Node.ln_Pri = pri; f->tf_YSize = high; f->tf_XSize = wide; f->tf_Style = wide > 8 ? FSF_EXTENDED : 0; f->tf_Flags = FPF_ROMFONT | FPF_DESIGNED | (wide > 8 ? FPF_TALLDOT : 0); f->tf_Baseline = 6; f->tf_BoldSmear = 1; f->tf_LoChar = 32; f->tf_HiChar = 255;
    f->tf_CharData = (APTR)data; f->tf_Modulo = mod; f->tf_CharLoc = (APTR)loc; g_AddFont(f, GfxBase); if (!g_ExtendFont(f, wide > 8 ? square : NULL, GfxBase)) return NULL; ((struct TextFontExtension *)f->tf_Extension)->tfe_Flags0 |= wide > 8 ? 1 : 3; return f;
}
/* 0: it does not work */
struct GfxBase *g_init2(register struct GfxBase *GfxBase R(a6))
{
    struct TextFont *f; GfxBase->LibNode.lib_Revision = 100; if (!g_start(GfxBase, TRUE)) return NULL;
    if (!(f = font(GfxBase, 8, 8, g_topaz8, g_topaz8mod, g_topaz8loc, 10)) || !font(GfxBase, 9, 10, g_topaz9, g_topaz9mod, g_topaz9loc, 0)) return NULL; GfxBase->DefaultFont = f; return GfxBase;
}
