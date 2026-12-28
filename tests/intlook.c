/* SPDX-License-Identifier: MPL-2.0 */
/* what the start of intuition.library left behind: run it under two ROMs and compare what it prints */
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/intuitionbase.h>
#include <graphics/gfxbase.h>
#include <devices/input.h>
#include <intuition/classes.h>
#include <stdio.h>
int main(void)
{
    struct GfxBase *g = GfxBase; struct IntuitionBase *b = IntuitionBase; struct Preferences p; struct Screen *s; struct Window *w; struct Library *l = &b->LibNode; int i; struct DrawInfo *d; const UBYTE *c = (UBYTE *)&p;
    printf("DefaultFont %s %d x %d\n", g->DefaultFont->tf_Message.mn_Node.ln_Name, g->DefaultFont->tf_XSize, g->DefaultFont->tf_YSize);
    printf("lib %d.%d flags %x pri %d neg %d\n", l->lib_Version, l->lib_Revision, l->lib_Flags, l->lib_Node.ln_Pri, l->lib_NegSize);
    printf("view modes %x offsets %d %d\n", b->ViewLord.Modes, b->ViewLord.DyOffset, b->ViewLord.DxOffset);
    GetPrefs(&p, sizeof(p)); printf("prefs"); for (i = 0; i < (int)sizeof(p); i++) if (i < 26 || i > 97) printf("%s%02x", i & 3 ? "" : " ", c[i]); printf("\n");
    s = LockPubScreen(NULL); d = GetScreenDrawInfo(s); printf("screen %d %d %dx%d flags %x bar %d wbor %d %d %d %d title '%s' font %s %d depth %d id %lx dri %x\n", s->LeftEdge, s->TopEdge, s->Width, s->Height, s->Flags, s->BarHeight, s->WBorLeft, s->WBorTop, s->WBorRight, s->WBorBottom, s->Title, s->Font->ta_Name, s->Font->ta_YSize, d->dri_Depth, GetVPModeID(&s->ViewPort), d->dri_Flags);
    for (i = 0; i < d->dri_NumPens; i++) printf("pen%d=%d ", i, d->dri_Pens[i]); printf("\n"); for (i = 0; i < 20; i++) if (i < 4 || i > 16) printf("%lx ", GetRGB4(s->ViewPort.ColorMap, i)); printf("\n");
    for (w = s->FirstWindow; w; w = w->NextWindow) { struct Gadget *q; printf("window '%s' %d %d %dx%d flags %lx idcmp %lx min %dx%d max %ux%u\n", w->Title ? (char *)w->Title : "-", w->LeftEdge, w->TopEdge, w->Width, w->Height, w->Flags, w->IDCMPFlags, w->MinWidth, w->MinHeight, w->MaxWidth, w->MaxHeight); for (q = w->FirstGadget; q; q = q->NextGadget) { printf("  gadget %d,%d %dx%d flags %x act %x type %x", q->LeftEdge, q->TopEdge, q->Width, q->Height, q->Flags, q->Activation, q->GadgetType); if ((q->GadgetType & 7) == 5 && q->MutualExclude) { struct IClass *k = OCLASS(q); while (k) { printf(" %s", k->cl_ID ? (char *)k->cl_ID : "own"); k = k->cl_Super; } } if (q->GadgetRender) printf(" image depth %d flags %x", ((struct Image *)q->GadgetRender)->Depth, ((struct Image *)q->GadgetRender)->NextImage != 0); printf("\n"); } }
    FreeScreenDrawInfo(s, d); UnlockPubScreen(NULL, s);
    { struct MsgPort *q = CreateMsgPort(); struct IOStdReq *r = (void *)CreateIORequest(q, sizeof(*r)); struct Node *n; Forbid(); n = FindName(&SysBase->DeviceList, "input.device"); Permit(); printf("input.device open count %d\n", ((struct Library *)n)->lib_OpenCnt); DeleteIORequest(r); DeleteMsgPort(q); }
    if (l->lib_Revision == 100) { UBYTE *q = (UBYTE *)b; printf("settings"); for (i = 170; i < 620; i++) printf("%s%02x", i & 31 ? i & 3 ? "" : " " : "\n  ", q[i]); printf("\n"); }
    printf("chip free %lu fast free %lu\n", AvailMem(MEMF_CHIP), AvailMem(MEMF_FAST));
    { struct Node *n; struct TextAttr a = { (STRPTR)"topaz.font", 8, 0, 0 }; int k; struct TextFont *f; for (n = g->TextFonts.lh_Head; n->ln_Succ; n = n->ln_Succ) { f = (struct TextFont *)n; printf("font %s %d flags %x style %x open %d\n", n->ln_Name, f->tf_YSize, f->tf_Flags, f->tf_Style, f->tf_Accessors); } for (k = 0; k < 4; k++) { a.ta_YSize = 8 + (k >> 1); a.ta_Flags = k & 1; f = OpenFont(&a); printf("topaz %d flags %d: %d\n", a.ta_YSize, a.ta_Flags, f ? f->tf_YSize : 0); if (f) CloseFont(f); } } return 0;
}
